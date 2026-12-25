#pragma once

#include "WorldEdits.h"
#include "ChunkWorkRevision.h"
#include <memory>
#include <unordered_map>

namespace ax { class Node; }
/// @brief Статус жизненного цикла чанка в менеджере
enum class ChunkStatus
{
    None,            ///< Чанк не инициализирован / удалён
    QueuedForGen,    ///< Ожидает генерации в очереди воркеров
    Active,          ///< Сгенерирован и отображается в сцене
    QueuedForUnload  ///< Помечен на выгрузку, ожидает обработки
};

/// @brief Задача фоновой сборки меша (определена в ChunkManager.cpp; снимок данных + результат)
struct MeshJob;

/**
 * @brief Запись о состоянии чанка в хеш-таблице _chunks
 *
 * Объединяет метаданные жизненного цикла, визуальное представление
 * и воксельные данные в единой структуре для эффективного доступа.
 */
struct ChunkEntry
{
    ChunkStatus status   = ChunkStatus::None;  ///< Текущий статус в жизненном цикле
    ax::Node* visualNode = nullptr;            ///< Указатель на отрисовываемый нод (если активен)
    ax::Node* waterNode  = nullptr;            ///< Визуальный нод поверхности воды (прозрачный меш)

    /// @brief Хранение данных чанка до выгрузки для:
    /// - Потокобезопасного запроса блоков (VoxelCollisionResolver)
    /// - Кросс-чанкового face culling при генерации соседей
    std::shared_ptr<ChunkData> chunkData;
    bool meshVersionPublished = false;  ///< Версия передана воркерам и больше не изменяется.

    /// @brief Отделяет данные перед записью, если версия передавалась фоновой задаче.
    /// Вызывается только в главном потоке. Снимки предоставляют лишь const-доступ.
    ChunkData& writableData()
    {
        if (meshVersionPublished)
        {
            chunkData = std::make_shared<ChunkData>(*chunkData);
            meshVersionPublished = false;
        }
        return *chunkData;
    }

    /// @brief Флаг необходимости перестроения меша
    ///< Устанавливается при загрузке соседей: грани на стыке могут стать невидимыми
    bool dirty = false;

    // Уникальные номера состояния и запроса не переиспользуются при повторной загрузке.
    uint64_t revision = 0;
    uint64_t generationRequest = 0;

    /// @brief Задача сборки меша «в полёте» (nullptr — нет). Доступ только из главного потока.
    /// Пока задача жива, новые для этого чанка не ставятся; dirty, выставленный за это время,
    /// переживёт применение результата и вызовет следующую пересборку.
    std::shared_ptr<MeshJob> meshJob;
};


/// @brief Неизменяемые версии данных для фоновой сборки меша.
struct ChunkMeshSnapshot
{
    ChunkWorkStamp stamp{};
    std::shared_ptr<const ChunkData> self, nbX0, nbX1, nbZ0, nbZ1;
};

// Хранилище главного потока. Ноды и задачи освобождаются менеджером
// до удаления записи. Журнал сохраняется при выгрузке отдельных чанков.
class ChunkStore
{
public:
    using Entries = std::unordered_map<ChunkKey, ChunkEntry, ChunkKey::Hash>;
    Entries& entries() noexcept { return _entries; }
    const Entries& entries() const noexcept { return _entries; }
    const ChunkEntry* findActive(const ChunkKey& key) const noexcept;
    void markNeighborsDirty(const ChunkKey& key);
    void markBoundaryNeighborsDirty(const ChunkKey& key, int x, int y, int z);
    /// @brief Ревизии центра и активных соседей в порядке X-, X+, Z-, Z+.
    ChunkWorkStamp meshStamp(const ChunkKey& key, const ChunkEntry& entry, uint64_t epoch) const;
    /// @brief Разделяет версии данных в главном потоке. Снимок переживает выгрузку и правки чанков.
    ChunkMeshSnapshot snapshotMesh(const ChunkKey& key, ChunkEntry& entry, uint64_t epoch);
    void clear();
    void applyEdits(ChunkData& data) const;
    void recordEdit(const ChunkKey& key, int x, int y, int z, BlockId before, BlockId after);
    std::vector<WorldEditRecord> snapshotEdits() const;
    bool restoreEdits(const std::vector<WorldEditRecord>& records);
private:
    Entries _entries;
    WorldEdits _edits;
};
