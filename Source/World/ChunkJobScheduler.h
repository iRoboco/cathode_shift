#pragma once

#include "ChunkWorkRevision.h"
#include "VoxelData.h"
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

struct MeshJob;

// Очередь генерации и мешинга вместе с пулом потоков.
// Обработчик передаётся владельцем мира и вызывается в рабочем потоке.
class ChunkJobScheduler
{
public:
    struct TaskQueue
    {
        /// @brief Политика завершения очереди.
        enum class StopMode { Drain, Cancel };
        /**
         * @brief Элемент очереди с явным приоритетом
         * @note priority_queue по умолчанию вытаскивает МАКСИМАЛЬНЫЙ элемент.
         *       Для нас меньшее расстояние = высший приоритет, поэтому оператор < инвертирован.
         */
        struct Item
        {
            ChunkKey key;
            int priority;                  ///< Меньше = раньше (расстояние до игрока, удвоенное; см. push/pushMesh)
            std::shared_ptr<MeshJob> mesh; ///< != nullptr → задача сборки меша, иначе — генерация чанка

            ChunkGenerationStamp generation{};  ///< Метка запроса генерации

            // Инвертированное сравнение для превращения max-heap в min-heap:
            // если this.priority > other.priority, то this считается "меньшим",
            // и other (ближний чанк) поднимается на вершину кучи.
            bool operator<(const Item& other) const noexcept { return priority > other.priority; }
        };

        std::mutex mtx;
        std::condition_variable cv;
        std::priority_queue<Item> queue;  ///< Приоритетная очередь задач (генерация + сборка мешей)
        bool stop      = false;           ///< Флаг корректного завершения воркеров
        size_t maxSize = 128;             ///< Лимит ГЕНЕРАЦИИ для защиты от переполнения памяти
        size_t genCount = 0;              ///< Сколько задач генерации сейчас в очереди (под mtx)

        /**
         * @brief Добавить задачу генерации (потокобезопасно)
         * @param k Ключ чанка
         * @param priority Расстояние до игрока (используется для сортировки)
         * @return true если задача добавлена, false если очередь генерации переполнена
         * @note Приоритет удваивается, чтобы между соседними расстояниями поместились задачи сборки мешей.
         */
        bool push(const ChunkKey& k, int priority, ChunkGenerationStamp generation = {})
        {
            std::lock_guard<std::mutex> lk(mtx);
            if (stop || genCount >= maxSize)
                return false;  ///< Очередь генерации полна → сигнализируем вызывающему коду
            queue.push({k, priority * 2, nullptr, generation});
            ++genCount;
            cv.notify_one();  ///< Пробуждаем один ожидающий воркер
            return true;
        }

        /**
         * @brief Добавить задачу сборки меша. Лимит maxSize не применяется (лимит — в ChunkManager).
         * @note Приоритет 2·dist − 1: при равной дальности сборка идёт РАНЬШЕ генерации — готовая
         *       геометрия рядом с игроком важнее нового чанка на том же расстоянии.
         */
        bool pushMesh(std::shared_ptr<MeshJob> job, const ChunkKey& k, int priority)
        {
            std::lock_guard<std::mutex> lk(mtx);
            if (stop || !job)
                return false;
            queue.push({k, priority * 2 - 1, std::move(job)});
            cv.notify_one();
            return true;
        }

        /**
         * @brief Извлечь задачу с наивысшим приоритетом (блокирующее ожидание)
         * @param out Выходной параметр
         * @return false если остановка запрошена и очередь пуста, иначе true
         */
        bool pop(Item& out)
        {
            std::unique_lock<std::mutex> lk(mtx);
            // Блокировка до появления задачи или сигнала остановки
            cv.wait(lk, [&] { return stop || !queue.empty(); });
            if (stop && queue.empty())
                return false;  ///< Воркеры завершают цикл
            out = queue.top();  ///< Берём ближайшую задачу (копия: shared_ptr дёшев)
            queue.pop();        ///< Удаляем из кучи
            if (!out.mesh)
                --genCount;
            return true;
        }

        /// @brief Остановить приём задач и разбудить воркеры.
        /// @note Drain обрабатывает очередь до конца. Cancel удаляет ожидающие задачи,
        ///       уже извлечённые задачи завершаются обычным образом.
        void signalStop(StopMode mode)
        {
            {
                std::lock_guard<std::mutex> lk(mtx);
                stop = true;
                if (mode == StopMode::Cancel)
                {
                    while (!queue.empty())
                        queue.pop();
                    genCount = 0;
                }
            }
            cv.notify_all();  ///< Пробуждаем ВСЕ воркеры для проверки флага stop
        }

        /**
         * @brief Полная очистка очереди и сброс флага остановки
         * @note Критично для корректной работы resume() после pause()
         */
        void clearAndReset()
        {
            std::lock_guard<std::mutex> lk(mtx);
            while (!queue.empty())
                queue.pop();
            genCount = 0;
            stop     = false;  ///< Сбрасываем, чтобы при resume pop() снова ждал задачи
        }
    };


    ~ChunkJobScheduler();
    void start(int count, std::function<void()> workerLoop);
    void stop(TaskQueue::StopMode mode);
    /// @brief Ставит готовый снимок меша в очередь. Вызывающий учитывает лимит задач в полёте.
    bool submitMesh(const std::shared_ptr<MeshJob>& job, const ChunkKey& key, int priority);
    /// @brief Отменяет задачу и сбрасывает ссылку владельца. Результат может прийти позже.
    static void cancelMesh(std::shared_ptr<MeshJob>& job);
    TaskQueue& queue() noexcept { return _queue; }

private:
    TaskQueue _queue;
    std::vector<std::thread> _workers;
};
