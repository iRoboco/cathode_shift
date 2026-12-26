/**
 * @file ChunkManager.h
 * @brief Менеджер чанков для воксельного мира в стиле Minecraft
 *
 * Отвечает за жизненный цикл чанков: генерацию, загрузку, визуализацию и выгрузку.
 * Использует многопоточную архитектуру для асинхронной генерации воксельных данных
 * и потокобезопасную передачу результатов в главный поток для отрисовки.
 *
 * @par Принцип работы:
 * - Игрок перемещается по миру → вычисляются координаты чанков в радиусе видимости
 * - Новые чанки ставятся в очередь генерации (очередь ChunkJobScheduler)
 * - Фоновые воркеры извлекают задачи, генерируют данные через _onGenerate коллбек
 * - Готовые чанки передаются в _readyChunks и визуализируются в главном потоке
 * - Чанки за пределами радиуса выгрузки помечаются и удаляются с освобождением ресурсов
 *
 * @par Потокобезопасность:
 * - очередь ChunkJobScheduler: защищён мьютексом, используется condition_variable для ожидания задач
 * - _readyChunks: защищён _readyMtx, запись из воркеров, чтение из главного потока
 * - _store.entries(): доступ только из главного потока (игровой цикл)
 * - ChunkStreamer: учёт ожидающих чанков доступен только из главного потока
 *
 * @note Для паузы/возобновления используйте pause()/resume() — они сохраняют состояние мира.
 *       shutdown() вызывается только в деструкторе для полной очистки ресурсов.
 */

#pragma once
#include "axmol.h"
#include "WorldSettings.h"
#include "VoxelData.h"
#include "ChunkWorkRevision.h"
#include "WorldEdits.h"
#include "ChunkStore.h"
#include "ChunkStreamer.h"
#include "ChunkJobScheduler.h"
#include "ChunkVisuals.h"
#include <functional>
#include <mutex>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstdint>
#include <utility>

// ============================================================================
/** @name Константы визуализации
 *  @{ */
// ============================================================================

/// @brief Уникальный тег для идентификации водных нодов в коллбеках визуализации
static constexpr int WATER_NODE_TAG = 0x574154;  // ASCII 'WAT'

/// @} // конец группы "Константы визуализации"




// ============================================================================
/** @name Менеджер чанков — основной класс
 *  @{ */
// ============================================================================

/**
 * @brief Центральный компонент управления воксельным миром
 *
 * Координирует асинхронную генерацию, кэширование и визуализацию чанков.
 * Реализует паттерн Producer-Consumer: главный поток ставит задачи генерации,
 * фоновые воркеры выполняют тяжёлые вычисления, результаты возвращаются
 * через потокобезопасные очереди для отрисовки в главном потоке.
 *
 * @par Ключевые механизмы:
 * - **Face Culling**: не генерирует грани между сплошными блоками (экономия >90% вершин)
 * - **Cross-chunk culling**: учитывает соседей для устранения щелей на границах чанков
 * - **Dirty-флаг**: перестраивает меш чанка при загрузке соседей для корректного culling
 * - **Пауза/возобновление**: сохраняет состояние мира при сворачивании приложения
 * - **Ограничение очереди**: предотвращает утечки памяти при быстром перемещении игрока
 *
 * @threadsafe Частично: публичный API вызывается из главного потока,
 *           внутренняя синхронизация защищает доступ к общим данным.
 */
class ChunkManager
{
public:
    // ========================================================================
    /** @name Конфигурация
     *  @{ */
    // ========================================================================

    /// @brief Множитель начала тумана (доля от renderDistance)
    static constexpr float FOG_START_FACTOR = 0.55f;
    /// @brief Множитель полного тумана (доля от renderDistance)
    static constexpr float FOG_END_FACTOR = 1.0f;

    /// @brief Настройки мира, стриминга и отображения при инициализации.
    using Config = WorldSettings;

    /// @brief Проверяет диапазоны бюджетов до запуска воркеров.
    static bool isValidConfig(const Config& cfg) noexcept { return isValidWorldSettings(cfg); }

    /// @} // конец группы "Конфигурация"

    // ========================================================================
    /** @name Типы коллбеков (межпоточные границы)
     *  @{ */
    // ========================================================================

    /**
     * @brief Коллбек генерации данных чанка
     * @threadsafe Вызывается в ФОНОВОМ потоке воркера
     * @param chunk Ссылка на объект ChunkData для заполнения воксельными данными
     * @note Не должен обращаться к графическому API или сцене — только вычисления
     */
    using GenerateCallback = std::function<void(ChunkData&)>;

    /**
     * @brief Коллбек визуализации готового чанка
     * @threadsafe Вызывается в ГЛАВНОМ потоке (игровой цикл)
     * @param node Указатель на созданный ax::Node с мешем чанка
     * @param key Ключ чанка для идентификации
     * @note Здесь безопасно добавлять нод в сцену, настраивать материалы, анимации
     */
    using VisualizeCallback = std::function<void(ax::Node*, const ChunkKey&)>;

    /**
     * @brief Коллбек выгрузки чанка
     * @threadsafe Вызывается в ГЛАВНОМ потоке (игровой цикл)
     * @param node Указатель на визуальный нод для удаления из сцены
     * @param key Ключ чанка для идентификации
     * @note Ответственность за очистку ресурсов (removeFromParent, delete) лежит на коллбеке
     */
    using UnloadCallback = std::function<void(ax::Node*, const ChunkKey&)>;

    /**
     * @brief Коллбек создания/уничтожения водного нода
     * @threadsafe Вызывается в ГЛАВНОМ потоке (игровой цикл)
     * @param node Указатель на водный нод (MeshRenderer)
     * @note Позволяет сцене отслеживать водные ноды для анимации uniform'ов
     */
    using WaterNodeCallback = std::function<void(ax::Node*)>;

    /// @} // конец группы "Типы коллбеков"

    // ========================================================================
    /** @name Конструкторы и управление жизненным циклом
     *  @{ */
    // ========================================================================

    ChunkManager();   ///< Конструктор по умолчанию
    ~ChunkManager();  ///< Деструктор: гарантирует вызов shutdown() для очистки

    /// @name Правило пяти: объект не копируемый (владеет потоками и ресурсами)
    /// @{
    ChunkManager(const ChunkManager&)            = delete;  ///< Запрет копирования
    ChunkManager& operator=(const ChunkManager&) = delete;  ///< Запрет присваивания
    /// @}

    /**
     * @brief Инициализация менеджера с заданной конфигурацией
     * @param cfg Параметры работы: радиус видимости, потоки, лимиты
     * @note Вызывать один раз после создания объекта, до первого update()
     * @pre Не должен вызываться повторно без предварительного shutdown()
     */
    void init(const Config& cfg);

    /**
     * @brief Полная остановка и очистка ресурсов (только для деструктора)
     *
     * @par Механизм:
     * 1. Отменяет ожидающие задачи; воркеры завершают текущие задачи и выходят
     * 2. Ожидает join() всех потоков генерации
     * 3. Очищает все очереди и хеш-таблицы чанков
     * 4. Вызывает _onUnload для всех активных визуальных нод
     * 5. Сбрасывает текстуры и внутренние флаги
     *
     * @warning Не использовать для временной паузы! Только при уничтожении объекта.
     *          Для pause/resume используйте соответствующие методы.
     */
    void shutdown();

    /// @brief Снимок правок для сохранения. Вызывается в главном потоке.
    std::vector<WorldEditRecord> getWorldEdits() const { return _store.snapshotEdits(); }
    /// @brief Восстанавливает журнал до начала загрузки чанков.
    bool restoreWorldEdits(const std::vector<WorldEditRecord>& records)
    {
        return _store.entries().empty() && _store.restoreEdits(records);
    }

    /**
     * @brief Временная остановка генерации с сохранением состояния мира
     *
     * @par Механизм:
     * 1. Устанавливает флаг _paused = true → update() становится no-op
     * 2. Сигнализирует воркерам остановиться после завершения текущей задачи
     * 3. Ожидает завершения всех потоков (blocking, но безопасно при сворачивании)
     * 4. Обрабатывает чанки в _readyChunks чтобы не потерять готовые данные
     * 5. Очищает очередь генерации и сбрасывает флаг stop для будущего resume()
     *
     * @note Все данные чанков (_store.entries()) сохраняются в памяти.
     *       Визуальные ноды остаются в сцене, но не обновляются.
     * @see resume() для возобновления работы
     */
    void pause();

    /**
     * @brief Возобновление работы после pause()
     *
     * @par Механизм:
     * 1. Сбрасывает флаг _paused = false → update() снова обрабатывает мир
     * 2. Перезапускает воркеры через startWorkers() с сохранённой конфигурацией
     * 3. Сбрасывает _lastPlayerChunk для принудительного пересчёта видимых чанков
     * 4. Проверяет валидность текстуры (защита от context loss на мобильных)
     * 5. Помечает активные чанки как dirty если текстура была пересоздана
     *
     * @note Если вызван без предварительного pause() или после shutdown() — no-op.
     * @see pause() для временной остановки
     */
    void resume();

    /// @brief Проверка: находится ли менеджер в состоянии паузы
    bool isPaused() const { return _paused; }

    /**
     * @brief Принудительный сброс кэша позиции игрока для немедленного обновления чанков
     *
     * Вызывается после init() чтобы чанки начали грузиться сразу,
     * а не после первого движения игрока (нажатия клавиши).
     * Сбрасывает _lastPlayerChunk в специальное значение, которое гарантированно
     * не совпадёт с реальными координатами, forcing collectChunksToLoad() на первом update().
     *
     * @note Безопасно вызывать только после init() и до первого update()
     */
    void forceUpdate() { _lastPlayerChunk = ChunkKey{INT32_MIN, INT32_MIN, INT32_MIN}; }

    /**
     * @brief Текущее состояние режима «antialiased pixel art».
     */
    bool isPixelArtAA() const { return _cfg.render.pixelArtAA; }

    /**
     * @brief Включён ли биом-зависимый (воронои/желе) террейн.
     * @note Используется рейкастером: при true прицел строится по реальной
     *       ячейке Вороного (voronoi::buildBlockFace), при false — по сетке.
     */
    ax::Texture2D* getTerrainAtlas() const { return _visuals.atlas(); }

    bool isVoronoiTerrain() const { return _cfg.world.voronoiTerrain; }

    /**
     * @brief Конфиг биомов (сид мира, curvature/softness — чистые функции позиции).
     * @note Нужен рейкастеру для точного воспроизведения геометрии видимой грани.
     *       Потокобезопасно: конфиг неизменен после init().
     */
    const biome::BiomeConfig& getBiomeConfig() const { return _cfg.world.biomes; }

    /**
     * @brief Включает/выключает кастомный шейдер террейна (pixel-art AA) на лету.
     *
     * Меняет фильтрацию атласа (LINEAR_MIPMAP_LINEAR ⇄ режим из textureFilter) сразу
     * для всех нодов и помечает активные чанки dirty — processDirtyChunks() пересоберёт
     * их визуальные ноды через buildChunkVisualNode(), добавив/убрав кастомную программу.
     * Перестройка размазана по кадрам (maxDirtyRebuildsPerFrame), без фриза.
     *
     * @note Только главный поток (трогает _store.entries() и GL-состояние текстуры).
     */
    void setPixelArtAA(bool enabled);

    /**
     * @brief Текущее состояние пикселизации тайлов (uniform u_tilePx в шейдерах).
     */
    bool isTilePixelate() const { return _cfg.render.pixelateTiles; }

    /**
     * @brief «Разрешение» тайла при пикселизации (ячеек на сторону тайла).
     */
    float getTilePixelRes() const { return _cfg.render.tilePixelRes; }

    /**
     * @brief Включает/выключает пикселизацию тайлов на лету.
     *
     * В отличие от setPixelArtAA, здесь НЕ нужен ребилд мешей и смена фильтрации:
     * пикселизация — квантование UV во фрагментном шейдере, управляется uniform'ом,
     * который сцены тикают каждый кадр (GameScene::update / MainMenuScene::update).
     * Поэтому переключение мгновенное и бесплатное.
     */
    void setTilePixelate(bool enabled) { _cfg.render.pixelateTiles = enabled; }

    /**
     * @brief Задаёт «разрешение» тайла при пикселизации, зажимая в [4, 128].
     */
    void setTilePixelRes(float px) { _cfg.render.tilePixelRes = std::clamp(px, 4.0f, 128.0f); }

    /// @} // конец группы "Конструкторы и управление жизненным циклом"

    // ========================================================================
    /** @name Основной игровой цикл
     *  @{ */
    // ========================================================================

    /**
     * @brief Обновление состояния мира за кадр
     *
     * @par Алгоритм работы:
     * 1. Если _paused → немедленный возврат (без вычислений)
     * 2. Вычисляет координаты чанка игрока через worldToChunk()
     * 3. Если игрок перешёл в новый чанк:
     *    - collectChunksToLoad(): ставит в очередь новые чанки в радиусе renderDistance
     *    - collectChunksToUnload(): помечает далёкие чанки на выгрузку
     * 4. processReadyChunks(): визуализирует готовые чанки из _readyChunks (лимит per-frame)
     * 5. processDirtyChunks(): перестраивает меши чанков при загрузке соседей (лимит per-frame)
     * 6. processUnloadQueue(): удаляет чанки за пределами unloadMargin (лимит per-frame)
     *
     * @param playerWorldPos Текущая позиция игрока в мировых координатах
     * @note Вызывать каждый кадр из update() сцены. Все лимиты предотвращают просадки FPS.
     */
    void update(const ax::Vec3& playerWorldPos);

    /// @} // конец группы "Основной игровой цикл"

    // ========================================================================
    /** @name Установка коллбеков
     *  @{ */
    // ========================================================================

    /// @brief Установка коллбека генерации (выполняется в фоновом потоке)
    void setOnGenerate(GenerateCallback cb) { _onGenerate = std::move(cb); }

    /// @brief Установка коллбека визуализации (выполняется в главном потоке)
    void setOnVisualize(VisualizeCallback cb) { _onVisualize = std::move(cb); }

    /// @brief Установка коллбека выгрузки (выполняется в главном потоке)
    void setOnUnload(UnloadCallback cb) { _onUnload = std::move(cb); }

    /// @brief Установка коллбека создания водного нода (выполняется в главном потоке)
    void setOnWaterNodeCreated(WaterNodeCallback cb) { _onWaterNodeCreated = std::move(cb); }

    /// @brief Установка коллбека уничтожения водного нода (выполняется в главном потоке)
    void setOnWaterNodeDestroyed(WaterNodeCallback cb) { _onWaterNodeDestroyed = std::move(cb); }

    /// @} // конец группы "Установка коллбеков"

    // ========================================================================
    /** @name Публичный API доступа к чанкам
     *  @{ */
    // ========================================================================

    /**
     * @brief Получение визуального нода чанка по ключу
     * @param key Ключ искомого чанка
     * @return Указатель на ax::Node если чанк активен, nullptr иначе
     * @note Используется внешними системами для привязки эффектов, маркеров и т.п.
     */
    ax::Node* getChunkNode(const ChunkKey& key) const;

    /// @brief Проверка: активен ли чанк (сгенерирован и отображается)
    bool isChunkActive(const ChunkKey& key) const;

    /**
     * @brief Готова ли видимая область целиком — можно показывать мир игроку.
     *
     * Возвращает true, когда всё видимое вокруг точки уже собрано: все чанки в радиусе
     * видимости (кроме последнего кольца, полностью скрытого туманом) сгенерированы,
     * их соседи на месте, а меши построены и применены к сцене.
     * До этого момента мир лучше не показывать: у чанка без соседей меш содержал бы
     * торцевые «стенки» на границе, а сами чанки появлялись бы по одному.
     *
     * @param playerWorldPos Точка наблюдения (центр стриминга) в мировых координатах
     * @note Только главный поток.
     */
    bool isViewReady(const ax::Vec3& playerWorldPos) const;

    /**
     * @brief Получение типа блока по мировым координатам
     *
     * @par Механизм:
     * 1. Вычисляет ключ чанка через worldToChunk(worldPos)
     * 2. Ищет чанк в _store.entries(), проверяет статус Active и наличие chunkData
     * 3. Конвертирует мировые координаты в локальные внутри чанка
     * 4. Возвращает BlockId через getBlock() или BLOCK_AIR при ошибке
     *
     * @param worldPos Мировые координаты точки запроса
     * @return BlockId типа блока или BLOCK_AIR если чанк не загружен / координаты вне границ
     * @note Использует chunkData из ChunkEntry для потокобезопасного доступа
     *       без race conditions с генерацией/выгрузкой.
     */
    BlockId getBlockAtWorldPos(const ax::Vec3& worldPos) const;

    /**
     * @brief Биом в мировой точке: веса типов, curvature, softness (чистая функция конфига).
     * @note Для генератора мира (тип биома → блоки/высоты), HUD и отладки. Потокобезопасно.
     */
    biome::BiomeSample sampleBiome(const ax::Vec3& worldPos) const
    {
        return biome::sample(_cfg.world.biomes, worldPos.x, worldPos.z);
    }

    /**
     * @brief Конвертация координат чанка в мировые координаты (нижний угол)
     * @param key Ключ чанка
     * @return ax::Vec3 мировых координат точки (x*CHUNK_SIZE_X, y*CHUNK_SIZE_Y, z*CHUNK_SIZE_Z)
     * @note Используется для позиционирования визуального нода чанка в сцене
     */
    static ax::Vec3 chunkToWorld(const ChunkKey& key) noexcept
    {
        const auto pos = voxel::chunkToWorld(key);
        return {pos.x, pos.y, pos.z};
    }

    /**
     * @brief Конвертация мировых координат в ключ чанка
     * @param pos Мировые координаты точки
     * @return ChunkKey чанка, содержащего данную точку
     * @note Использует std::floor для корректной работы с отрицательными координатами
     */
    static ChunkKey worldToChunk(const ax::Vec3& pos) noexcept
    {
        return voxel::worldToChunk({pos.x, pos.y, pos.z});
    }

    /**
     * @brief Установка типа блока по мировым координатам
     * @param worldPos Мировые координаты (центр блока: floor + 0.5)
     * @param id Новый тип блока (BLOCK_AIR = удалить)
     * @return true если блок изменён, false если чанк не загружен
     */
    bool setBlockAtWorldPos(const ax::Vec3& worldPos, BlockId id);

    /// @} // конец группы "Публичный API доступа к чанкам"

    /// @} // конец основной группы "Менеджер чанков"

private:
    // Координация главного потока и фоновых результатов.
    void startWorkers();
    void workerLoop();
    void collectChunksToLoad(const ChunkKey& playerChunk);
    void collectChunksToUnload(const ChunkKey& playerChunk);
    void processReadyChunks(bool force = false);
    void processMeshResults(bool force = false);
    void processDirtyChunks();
    void processUnloadQueue();

    // Снимки и задачи живут в ChunkStore и ChunkJobScheduler.
    bool scheduleMeshJob(const ChunkKey& key, ChunkEntry& entry);
    static void cancelMeshJob(ChunkEntry& entry);

    // Ноды принадлежат сцене после уведомления через коллбеки.
    void clearChunkVisuals(const ChunkKey& key, ChunkEntry& entry);
    void notifyChunkVisuals(const ChunkKey& key, const ChunkEntry& entry, bool notifyEmptyTerrain = false);
    /// @brief Все соседи по X/Z, попадающие в радиус видимости, уже сгенерированы.
    /// Соседи вне радиуса не появятся никогда — их сторону считаем воздухом (торец мира скрыт туманом).
    bool neighboursReadyForMesh(const ChunkKey& key) const;
    const ChunkData* activeNeighbor(const ChunkKey& key, int dx, int dz) const;
    ax::Node* buildChunkVisualNode(const ChunkKey& key, ChunkData& data);
    ax::Node* buildWaterVisualNode(const ChunkKey& key, ChunkData& data);
    void updateChunkFog();

    uint64_t _worldEpoch = 0;  ///< Меняется при инициализации мира
    uint64_t _workSerial = 0;  ///< Общий счётчик запросов и ревизий главного потока
    ChunkStore _store;  ///< Данные чанков и журнал правок
    Config _cfg{};  ///< Активная конфигурация менеджера

    ChunkJobScheduler _scheduler;



    std::mutex _readyMtx;  ///< Мьютекс для синхронизации _readyChunks

    /// @brief Очередь готовых чанков от воркеров к главному потоку
    ///< Запись: воркеры под _readyMtx, чтение: главный поток под _readyMtx
    struct ReadyChunk
    {
        std::unique_ptr<ChunkData> data;
        ChunkGenerationStamp stamp;
    };
    std::vector<ReadyChunk> _readyChunks;

    ChunkStreamer _streamer;  ///< Запросы генерации и очередь выгрузки


    std::mutex _meshDoneMtx;  ///< Защищает _meshDone
    /// @brief Завершённые воркерами задачи сборки (запись: воркеры, чтение: главный поток)
    std::vector<std::shared_ptr<MeshJob>> _meshDone;
    int _meshInFlight = 0;  ///< Задач сборки в полёте (только главный поток): +1 при постановке, −1 при разборе результата


    /// @} // конец группы "Конфигурация и состояние"

    // ========================================================================
    /** @name Члены данных: коллбеки и кэш
     *  @{ */
    // ========================================================================

    GenerateCallback _onGenerate;    ///< Коллбек генерации (выполняется в воркере)
    VisualizeCallback _onVisualize;  ///< Коллбек визуализации (главный поток)
    UnloadCallback _onUnload;        ///< Коллбек выгрузки (главный поток)
    WaterNodeCallback _onWaterNodeCreated;   ///< Коллбек создания водного нода (главный поток)
    WaterNodeCallback _onWaterNodeDestroyed; ///< Коллбек уничтожения водного нода (главный поток)

    ChunkKey _lastPlayerChunk{0, 0, 0};  ///< Кэшированный чанк игрока для детектирования перемещения
    ax::Vec3 _playerWorldPos{0, 0, 0};   ///< Мировая позиция игрока (для тумана)

    chunkvisual::ChunkRenderCache _visuals;  ///< Атлас и общий материал воды

    /// @} // конец группы "Коллбеки и кэш"

    // ========================================================================
    /** @name Члены данных: управление состоянием паузы
     *  @{ */
    // ========================================================================

    /// @brief Флаг паузы: отличает "приложение свёрнуто" от "сцена уничтожена"
    ///< _paused = false + shutdown() → финальная остановка, потоки уничтожены
    ///< _paused = true + pause() → временная остановка, данные сохранены для resume()
    bool _paused = false;

    /// @brief Флаг инициализации для безопасного resume() после shutdown()
    ///< Гарантирует что resume() знает, был ли успешно вызван init() ранее
    bool _initialized = false;

    /// @} // конец группы "Управление состоянием паузы"
};

/// @} // конец основной группы "Менеджер чанков"
