#include "ChunkManager.h"
#include "ChunkStreaming.h"
#include "ChunkMeshPipeline.h"
#include "ChunkVisuals.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <iterator>
#include <climits>
#include <stdexcept>

// =========================================================================
//  Конструктор / деструктор
// =========================================================================
ChunkManager::ChunkManager() = default;
ChunkManager::~ChunkManager()
{
    shutdown();
}

// =========================================================================
//  init
// =========================================================================
void ChunkManager::init(const Config& cfg)
{
    if (!isValidConfig(cfg))
        throw std::invalid_argument("Invalid ChunkManager configuration");
    ++_worldEpoch;
    _cfg = cfg;
    // Инициализация флагов pause/resume
    _paused      = false;
    _initialized = true;

    _scheduler.queue().maxSize = static_cast<size_t>(_cfg.streaming.maxQueueSize);

    _visuals.initialize(_cfg.render);

    // Вынос запуска воркеров в отдельный метод
    startWorkers();
}

// =========================================================================
//  startWorkers — выделенная логика запуска воркеров.
//  Используется и в init(), и в resume(). Избегает дублирования кода.
// =========================================================================
void ChunkManager::startWorkers()
{
    _scheduler.start(_cfg.streaming.workerThreadCount, [this] { workerLoop(); });
}

// =========================================================================
//  shutdown — только для полного уничтожения (деструктор)
// =========================================================================
void ChunkManager::shutdown()
{
    if (!_initialized)
        return;
    _initialized = false;

    // Останавливаем воркеры
    _scheduler.stop(ChunkJobScheduler::TaskQueue::StopMode::Cancel);
    _scheduler.queue().clearAndReset();

    // Очищаем очереди
    {
        std::lock_guard<std::mutex> lk(_readyMtx);
        _readyChunks.clear();
    }
    {
        std::lock_guard<std::mutex> lk(_meshDoneMtx);
        _meshDone.clear();
    }
    _meshInFlight = 0;
    _streamer.clear();

    // Удаляем все визуальные ноды из сцены
    for (auto& [key, entry] : _store.entries())
    {
        clearChunkVisuals(key, entry);
    }
    _store.clear();  // Полное закрытие мира освобождает журнал правок

    _visuals.release();

    // Сброс флагов после полного уничтожения
    _paused = false;
}

// =========================================================================
//  pause — вызывается из onExit при сворачивании приложения.
//  Останавливает генерацию, но сохраняет ВСЕ данные чанков в памяти.
//  Визуальные ноды остаются в сцене (они просто не обновляются).
// =========================================================================
void ChunkManager::pause()
{
    if (_paused || !_initialized)
        return;
    _paused = true;

    // Шаг 1: Останавливаем приём новых задач в очередь генерации.
    // Воркеры завершат текущие и ожидающие задачи, затем выйдут из pop().
    _scheduler.stop(ChunkJobScheduler::TaskQueue::StopMode::Drain);

    // Шаг 3: Обрабатываем чанки, которые воркеры успели сгенерировать
    // до остановки. Без этого при resume они будут «потеряны» в _readyChunks.
    // processReadyChunks() не создаёт новые задачи — просто визуализирует
    // уже готовые данные. Это быстро (создание меша + добавление в сцену).
    // Явная передача флага force=true для обработки оставшихся чанков
    processReadyChunks(true);

    // Шаг 3б: Применяем меши, которые воркеры успели собрать (force: без лимита per-frame).
    // signalStop() не обрывает очередь — воркеры выбирают её до конца, поэтому к этому
    // моменту все поставленные задачи сборки уже в _meshDone.
    processMeshResults(true);
    // Страховка: задачи, так и не дошедшие до результата, сбрасываем — чанк пересоберётся после resume.
    for (auto& [k, e] : _store.entries())
    {
        if (e.meshJob)
        {
            cancelMeshJob(e);
            e.dirty = true;
        }
    }
    _meshInFlight = 0;

    // Шаг 4: Очищаем очередь генерации (при resume заполним заново).
    // НЕ очищаем _store.entries() — это ядро данных.
    // Используем clearAndReset вместо прямого доступа к полям. Сбрасываем флаг для будущего resume
    _scheduler.queue().clearAndReset();
    _streamer.clearPending();

    AXLOGI("ChunkManager: paused, {} chunks preserved", _store.entries().size());
}

// =========================================================================
//  resume — вызывается из onEnter при разворачивании приложения.
//  Перезапускает воркеры и инициирует обновление чанков вокруг игрока.
// =========================================================================
void ChunkManager::resume()
{
    if (!_paused || !_initialized)
        return;
    _paused = false;

    // Шаг 1: Перезапускаем воркеры.
    // очередь уже очищена от stop-флага.
    startWorkers();

    // Шаг 2: Сбрасываем _lastPlayerChunk чтобы при следующем update()
    // произошла полная переоценка — какие чанки нужны, какие нет.
    // За время сворачивания игрок мог «переместиться» (например,
    // при восстановлении из сохранения) или чанки могли устареть.
    _lastPlayerChunk = ChunkKey{INT32_MIN, INT32_MIN, INT32_MIN};

    // Шаг 3: Проверяем, не потеряна ли текстура (context loss на мобильных).
    // На Desktop/GL контекст может быть пересоздан при сворачивании —
    // текстура станет невалидной. Пересоздаём из кэша.
    if (_visuals.restoreIfNeeded(_cfg.render))
    {
        AXLOGW("ChunkManager: texture reloaded after context loss, marking all chunks dirty");
        for (auto& [key, entry] : _store.entries())
        {
            if (entry.status == ChunkStatus::Active && entry.visualNode)
                entry.dirty = true;
        }
    }

    AXLOGI("ChunkManager: resumed, {} chunks alive, workers restarted", _store.entries().size());
}

// =========================================================================
//  workerLoop
// =========================================================================
void ChunkManager::workerLoop()
{
    ChunkJobScheduler::TaskQueue::Item item;
    while (_scheduler.queue().pop(item))
    {
        // --- Сборка меша (общая очередь и те же воркеры, что у генерации) ---
        if (item.mesh)
        {
            chunkmesh::runMeshJob(*item.mesh);
            {
                std::lock_guard<std::mutex> lk(_meshDoneMtx);
                _meshDone.push_back(std::move(item.mesh));
            }
            continue;
        }

        // --- Генерация чанка ---
        const ChunkKey key = item.key;
        auto chunk         = std::make_unique<ChunkData>(key);
        if (_onGenerate)
        {
            _onGenerate(*chunk);
        }
        // Коллбек _onGenerate всегда установлен из GameScene::init(),
        // где создаётся свой thread_local PerlinNoise.
        {
            std::lock_guard<std::mutex> lk(_readyMtx);
            _readyChunks.push_back({std::move(chunk), item.generation});
        }
    }
}

// =========================================================================
//  update — главный игровой цикл менеджера чанков
// =========================================================================
void ChunkManager::update(const ax::Vec3& playerWorldPos)
{
    // Пропускаем обновление, если менеджер на паузе.
    // Это предотвращает лишние вычисления при сворачивании приложения.
    if (_paused)
        return;

    _playerWorldPos = playerWorldPos;

    ChunkKey playerChunk = worldToChunk(playerWorldPos);

    // Пересобираем кандидатов КАЖДЫЙ кадр, а не только при смене чанка.
    // Чанки, отброшенные из-за переполнения очереди в предыдущем кадре,
    // получат второй шанс и корректно добавятся по мере освобождения слотов.
    collectChunksToLoad(playerChunk);

    if (playerChunk != _lastPlayerChunk)
    {
        _lastPlayerChunk = playerChunk;
        // Выгрузка запускается только при реальном перемещении игрока,
        // так как это тяжёлая операция с итерацией по всей карте _store.entries().
        collectChunksToUnload(playerChunk);
    }

    processReadyChunks();
    processMeshResults();
    processDirtyChunks();
    processUnloadQueue();

    // Обновляем туман на всех чанках
    updateChunkFog();
}

// =========================================================================
//  getBlockAtWorldPos
// =========================================================================
BlockId ChunkManager::getBlockAtWorldPos(const ax::Vec3& worldPos) const
{
    ChunkKey key = worldToChunk(worldPos);
    auto it      = _store.entries().find(key);
    if (it == _store.entries().end() || it->second.status != ChunkStatus::Active)
        return BLOCK_AIR;
    if (!it->second.chunkData)
        return BLOCK_AIR;
    int lx = static_cast<int>(std::floor(worldPos.x)) - (key.x * CHUNK_SIZE_X);
    int ly = static_cast<int>(std::floor(worldPos.y)) - (key.y * CHUNK_SIZE_Y);
    int lz = static_cast<int>(std::floor(worldPos.z)) - (key.z * CHUNK_SIZE_Z);
    if (lx >= 0 && lx < CHUNK_SIZE_X && ly >= 0 && ly < CHUNK_SIZE_Y && lz >= 0 && lz < CHUNK_SIZE_Z)
    {
        return it->second.chunkData->getBlock(lx, ly, lz);
    }
    return BLOCK_AIR;
}

// =========================================================================
//  collectChunksToLoad — сбор и приоритизация чанков для генерации
// =========================================================================
void ChunkManager::collectChunksToLoad(const ChunkKey& playerChunk)
{
    // Не загружаем новые чанки, если на паузе
    if (_paused)
        return;

    const auto candidates = _streamer.loadCandidates(_store, playerChunk, _cfg.streaming.renderDistance);

    for (const auto& [dist, key] : candidates)
    {
        // Сначала проверяем вместимость очереди.
        // Метод push() теперь возвращает bool, что позволяет безопасно откатить транзакцию.
        const ChunkGenerationStamp generation{_worldEpoch, ++_workSerial};
        if (!_scheduler.queue().push(key, dist, generation))
        {
            // Очередь переполнена → прерываем цикл текущего кадра.
            // Ближайшие чанки уже добавлены в приоритетную очередь первыми,
            // дальние автоматически подождут следующего update().
            break;
        }

        // push() вернул true → слот зарезервирован. Теперь безопасно модифицируем состояние.
        // try_emplace возвращает pair<iterator, bool>, где bool = true если запись новая.
        auto [it, inserted] = _store.entries().try_emplace(key);
        auto& entry         = it->second;
        entry.generationRequest = generation.request;
        entry.status        = ChunkStatus::QueuedForGen;
        entry.visualNode    = nullptr;
        entry.chunkData.reset();
        entry.dirty = false;
        // Регистрируем чанк как "ожидающий генерации", чтобы не дублировать задачи
        _streamer.beginGeneration(key);
    }
}

// =========================================================================
//  collectChunksToUnload
// =========================================================================
void ChunkManager::collectChunksToUnload(const ChunkKey& playerChunk)
{
    // Не выгружаем чанки, если на паузе
    if (_paused)
        return;

    for (auto it = _store.entries().begin(); it != _store.entries().end();)
    {
        const auto& key = it->first;
        auto& entry     = it->second;
        if (entry.status == ChunkStatus::None)
        {
            it = _store.entries().erase(it);
            continue;
        }
        if (entry.status == ChunkStatus::QueuedForUnload)
        {
            ++it;
            continue;
        }
        if (chunk_streaming::shouldUnload(key, playerChunk, _cfg.streaming.renderDistance, _cfg.streaming.unloadMargin))
        {
            entry.status = ChunkStatus::QueuedForUnload;
            _store.markNeighborsDirty(key);
            cancelMeshJob(entry);  // воркеру незачем собирать меш выгружаемого чанка
            _streamer.enqueueUnload(key);
            ++it;
        }
        else
            ++it;
    }
}

// Активные соседи нужны для отсечения граней на стыках земли и воды.
const ChunkData* ChunkManager::activeNeighbor(const ChunkKey& key, int dx, int dz) const
{
    const auto* entry = _store.findActive(ChunkKey{key.x + dx, key.y, key.z + dz});
    return entry ? entry->chunkData.get() : nullptr;
}

// Соседи, попадающие в радиус видимости, должны быть сгенерированы до сборки меша:
// тогда меш строится один раз и сразу без торцевых «стенок» на границах чанка
// (иначе пришлось бы пересобирать его на приход каждого соседа — это и видно
// как «стенки» и артефакты стыков в первые секунды после старта).
// Сосед вне радиуса видимости не появится никогда — его сторону считаем воздухом:
// торец мира полностью скрыт туманом (fogOpacity == 0 уже на границе радиуса).
bool ChunkManager::neighboursReadyForMesh(const ChunkKey& key) const
{
    for (const auto& neighborKey : chunk_streaming::horizontalNeighbors(key))
    {
        if (chunk_streaming::distance(neighborKey, _lastPlayerChunk) > _cfg.streaming.renderDistance)
            continue;
        const auto* neighbor = _store.findActive(neighborKey);
        if (!neighbor || !neighbor->chunkData)
            return false;
    }
    return true;
}

ax::Node* ChunkManager::buildChunkVisualNode(const ChunkKey& key, ChunkData& data)
{
    return chunkvisual::createTerrainNode(key, data, activeNeighbor(key, -1, 0), activeNeighbor(key, 1, 0),
                                         activeNeighbor(key, 0, -1), activeNeighbor(key, 0, 1), _cfg, _visuals.atlas());
}

ax::Node* ChunkManager::buildWaterVisualNode(const ChunkKey& key, ChunkData& data)
{
    return _visuals.createWater(key, data, activeNeighbor(key, -1, 0), activeNeighbor(key, 1, 0),
                                       activeNeighbor(key, 0, -1), activeNeighbor(key, 0, 1),
                                       static_cast<float>(_cfg.streaming.renderDistance * CHUNK_SIZE_X),
                                       FOG_START_FACTOR, FOG_END_FACTOR, WATER_NODE_TAG,
                                       _cfg.world.seaLevel);
}

// =========================================================================
//  cancelMeshJob / scheduleMeshJob / processMeshResults — фоновая сборка мешей
// =========================================================================
void ChunkManager::cancelMeshJob(ChunkEntry& entry)
{
    ChunkJobScheduler::cancelMesh(entry.meshJob);
}

bool ChunkManager::scheduleMeshJob(const ChunkKey& key, ChunkEntry& entry)
{
    if (_paused || !_cfg.streaming.asyncMeshing || !entry.chunkData)
        return false;
    if (entry.meshJob)
        return false;  // уже собирается; dirty (если выставят) сработает после применения результата
    if (_meshInFlight >= _cfg.streaming.maxMeshJobsInFlight)
        return false;

    auto job     = std::make_shared<MeshJob>();
    job->key     = key;
    job->voronoi = _cfg.world.voronoiTerrain;
    job->biomes  = _cfg.world.biomes;

    auto snapshot = _store.snapshotMesh(key, entry, _worldEpoch);
    job->stamp = snapshot.stamp;
    job->self = std::move(snapshot.self);
    job->nbX0 = std::move(snapshot.nbX0);
    job->nbX1 = std::move(snapshot.nbX1);
    job->nbZ0 = std::move(snapshot.nbZ0);
    job->nbZ1 = std::move(snapshot.nbZ1);

    if (!_scheduler.submitMesh(job, key, chunk_streaming::distance(key, worldToChunk(_playerWorldPos))))
        return false;  // Очередь остановлена, запись остаётся dirty для повторной попытки.

    entry.meshJob = std::move(job);
    entry.dirty   = false;  // Любая правка после снимка снова выставит флаг.
    ++_meshInFlight;
    return true;
}

void ChunkManager::processMeshResults(bool force)
{
    if (_paused && !force)
        return;

    std::vector<std::shared_ptr<MeshJob>> done;
    {
        std::lock_guard<std::mutex> lk(_meshDoneMtx);
        if (_meshDone.empty())
            return;
        done.swap(_meshDone);
    }

    // Воркеры завершаются в произвольном порядке — ближние к игроку применяем первыми.
    const ChunkKey pc = worldToChunk(_playerWorldPos);
    std::sort(done.begin(), done.end(), [&](const auto& a, const auto& b) {
        return chunk_streaming::distance(a->key, pc) < chunk_streaming::distance(b->key, pc);
    });

    int applied = 0;
    for (size_t i = 0; i < done.size(); ++i)
    {
        if (!force && applied >= _cfg.streaming.maxMeshAppliesPerFrame)
        {
            // Остаток вернётся в очередь результатов; слот «в полёте» остаётся занятым до применения.
            std::lock_guard<std::mutex> lk(_meshDoneMtx);
            _meshDone.insert(_meshDone.end(), std::make_move_iterator(done.begin() + static_cast<long>(i)),
                             std::make_move_iterator(done.end()));
            break;
        }

        const std::shared_ptr<MeshJob>& job = done[i];
        --_meshInFlight;

        auto it = _store.entries().find(job->key);
        if (it == _store.entries().end() || it->second.meshJob != job)
            continue;  // чанк выгружен / задача отменена / чанк пересоздан
        ChunkEntry& e = it->second;
        e.meshJob.reset();
        if (job->cancelled.load(std::memory_order_relaxed) || e.status != ChunkStatus::Active || !e.chunkData)
            continue;

        if (!job->stamp.matches(_store.meshStamp(job->key, e, _worldEpoch)))
        {
            e.dirty = true;  // Снимок устарел, сохраняем старый узел до новой сборки
            continue;
        }

        const ChunkKey& key = job->key;

        // GPU-ресурсы создаются только в главном потоке.
        if (job->truncated)
            AXLOGW("ChunkManager: voronoi mesh truncated (chunk {},{},{})", key.x, key.y, key.z);
        ax::Node* node = chunkvisual::createJobNode(*job, _visuals.atlas(), _cfg.world.voronoiTerrain, _cfg.render.pixelArtAA);

        // Старый меш виден до готовности нового.
        clearChunkVisuals(key, e);
        e.visualNode = node;
        e.waterNode = buildWaterVisualNode(key, *e.chunkData);
        notifyChunkVisuals(key, e);

        ++applied;
    }
}

void ChunkManager::clearChunkVisuals(const ChunkKey& key, ChunkEntry& entry)
{
    if (entry.visualNode && _onUnload)
        _onUnload(entry.visualNode, key);
    entry.visualNode = nullptr;
    if (entry.waterNode && _onWaterNodeDestroyed)
        _onWaterNodeDestroyed(entry.waterNode);
    if (entry.waterNode && _onUnload)
        _onUnload(entry.waterNode, key);
    entry.waterNode = nullptr;
}

void ChunkManager::notifyChunkVisuals(const ChunkKey& key, const ChunkEntry& entry, bool notifyEmptyTerrain)
{
    if (_onVisualize && (entry.visualNode || notifyEmptyTerrain))
        _onVisualize(entry.visualNode, key);
    if (entry.waterNode && _onVisualize)
        _onVisualize(entry.waterNode, key);
    if (entry.waterNode && _onWaterNodeCreated)
        _onWaterNodeCreated(entry.waterNode);
}

// =========================================================================
//  processReadyChunks
// =========================================================================
void ChunkManager::processReadyChunks(bool force)
{
    // Явная проверка флага паузы с учетом параметра force
    if (_paused && !force)
        return;

    std::vector<ReadyChunk> ready;
    {
        std::lock_guard<std::mutex> lk(_readyMtx);
        if (_readyChunks.empty())
            return;
        ready.swap(_readyChunks);
    }

    // Воркеры работают параллельно и завершают задачи в случайном порядке
    // (зависит от нагрузки CPU, сложности террейна, кэш-локальности).
    // Без сортировки чанки появлялись бы хаотично, игнорируя приоритет очереди.
    // Сортируем готовые чанки по расстоянию до текущей позиции игрока.
    std::sort(ready.begin(), ready.end(), [this](const auto& a, const auto& b) {
        return chunk_streaming::distance(a.data->getKey(), _lastPlayerChunk) < chunk_streaming::distance(b.data->getKey(), _lastPlayerChunk);
    });

    int processed = 0;
    for (size_t i = 0; i < ready.size(); ++i)
    {
        if (processed >= _cfg.streaming.maxGenerationsPerFrame)
        {
            std::lock_guard<std::mutex> lk(_readyMtx);
            // Возвращаем непроцессированные чанки обратно в очередь для следующего кадра
            _readyChunks.insert(_readyChunks.end(), std::make_move_iterator(ready.begin() + static_cast<std::ptrdiff_t>(i)),
                                std::make_move_iterator(ready.end()));
            break;
        }

        auto& result = ready[i];
        const ChunkKey key = result.data->getKey();
        auto it = _store.entries().find(key);
        if (it == _store.entries().end() || it->second.status != ChunkStatus::QueuedForGen ||
            !result.stamp.matches({_worldEpoch, it->second.generationRequest}))
            continue;  // Старый результат не должен затронуть новый запрос того же ключа

        // Применяем актуальные правки в главном потоке до публикации чанка.
        _store.applyEdits(*result.data);
        it->second.chunkData = std::move(result.data);
        it->second.meshVersionPublished = false;  // Новая версия ещё не передана воркерам.
        it->second.revision = ++_workSerial;

        // Используем isAllAir() для пропуска пустых чанков
        if (it->second.chunkData->isAllAir())
        {
            it->second.status     = ChunkStatus::Active;
            it->second.visualNode = nullptr;
            it->second.dirty      = false;
            _streamer.finishGeneration(key);
            ++processed;
            _store.markNeighborsDirty(key);
            continue;
        }
        if (_cfg.streaming.asyncMeshing)
        {
            // Меш соберёт воркер: чанк Active сразу (блоки доступны коллизиям), нода появится позже.
            cancelMeshJob(it->second);  // на случай задачи от прежнего «воплощения» чанка
            it->second.status     = ChunkStatus::Active;
            it->second.visualNode = nullptr;
            it->second.waterNode  = nullptr;
            _streamer.finishGeneration(key);
            // Меш ставит processDirtyChunks(), причём только когда соседи уже сгенерированы:
            // без них в меше появились бы торцевые «стенки» на границах чанка, которые
            // потом пришлось бы снимать пересборкой (видимые артефакты стыков).
            it->second.dirty = true;
            _store.markNeighborsDirty(key);
            ++processed;
            continue;
        }
        // Синхронный путь: данные доступны сразу, а меш строится по готовым соседям
        // в processDirtyChunks() — иначе на старте видны стенки недогруженных границ.
        it->second.status = ChunkStatus::Active;
        _streamer.finishGeneration(key);
        it->second.dirty = true;
        _store.markNeighborsDirty(key);
        ++processed;
    }
}

// =========================================================================
//  processDirtyChunks
// =========================================================================
void ChunkManager::processDirtyChunks()
{
    // Не обрабатываем dirty-чанки, если на паузе
    if (_paused)
        return;

    // Меш строится один раз и только по «осевшим» соседям по X/Z: у чанка без соседа
    // меш получил бы торцевые «стенки» на границе (их видно на старте/в превью), а затем
    // пересобирался бы на приход каждого соседа по отдельности. Сосед вне радиуса
    // видимости не появится никогда — его сторону считаем воздухом: торец мира
    // полностью скрыт туманом (fogOpacity == 0 уже на границе радиуса видимости).

    if (_cfg.streaming.asyncMeshing)
    {
        // Кандидаты: dirty, без задачи в полёте, соседи «осели». Ставим ближайшие к игроку.
        const ChunkKey pc = worldToChunk(_playerWorldPos);
        std::vector<std::pair<int, ChunkKey>> cands;
        for (auto& [key, entry] : _store.entries())
        {
            if (!entry.dirty || entry.status != ChunkStatus::Active || !entry.chunkData || entry.meshJob ||
                !neighboursReadyForMesh(key))
                continue;
            if (entry.chunkData->isAllAir())
            {
                // Пустой чанк: геометрии нет — снимаем старые ноды, если были, и гасим флаг.
                clearChunkVisuals(key, entry);
                entry.dirty     = false;
                continue;
            }
            cands.emplace_back(chunk_streaming::distance(key, pc), key);
        }
        std::sort(cands.begin(), cands.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        int scheduled = 0;
        for (const auto& [dist, key] : cands)
        {
            if (scheduled >= _cfg.streaming.maxDirtyRebuildsPerFrame)
                break;
            auto it = _store.entries().find(key);
            if (it == _store.entries().end() || !scheduleMeshJob(key, it->second))
                break;  // лимит в полёте/пауза — повторим в следующем кадре
            ++scheduled;
        }
        return;
    }

    std::vector<ChunkKey> dirtyKeys;
    for (auto& [key, entry] : _store.entries())
    {
        if (entry.dirty && entry.status == ChunkStatus::Active && entry.chunkData && neighboursReadyForMesh(key))
        {
            dirtyKeys.push_back(key);
            if (static_cast<int>(dirtyKeys.size()) >= _cfg.streaming.maxDirtyRebuildsPerFrame)
                break;
        }
    }
    for (const auto& key : dirtyKeys)
    {
        auto it = _store.entries().find(key);
        if (it == _store.entries().end() || !it->second.dirty || it->second.status != ChunkStatus::Active ||
            !it->second.chunkData)
        {
            continue;
        }
        auto& entry = it->second;
        clearChunkVisuals(key, entry);
        entry.visualNode = buildChunkVisualNode(key, *entry.chunkData);
        entry.waterNode = buildWaterVisualNode(key, *entry.chunkData);
        entry.dirty = false;
        notifyChunkVisuals(key, entry, true);
    }
}

// =========================================================================
//  processUnloadQueue
// =========================================================================
void ChunkManager::processUnloadQueue()
{
    // Не выгружаем чанки, если на паузе
    if (_paused)
        return;

    int processed = 0;
    auto it       = _streamer.unloadQueue().begin();
    while (it != _streamer.unloadQueue().end() && processed < _cfg.streaming.maxUnloadsPerFrame)
    {
        const ChunkKey& key = *it;
        auto mapIt          = _store.entries().find(key);
        if (mapIt != _store.entries().end() && mapIt->second.status == ChunkStatus::QueuedForUnload)
        {
            clearChunkVisuals(key, mapIt->second);
            cancelMeshJob(mapIt->second);
            _store.entries().erase(mapIt);
            _streamer.finishGeneration(key);
            it = _streamer.unloadQueue().erase(it);
            ++processed;
        }
        else
        {
            ++it;
        }
    }
}

// =========================================================================
//  updateChunkFog — обновление тумана на чанках по дистанции до игрока
// =========================================================================
void ChunkManager::updateChunkFog()
{
    float maxDist = static_cast<float>(_cfg.streaming.renderDistance * CHUNK_SIZE_X);
    if (maxDist * FOG_END_FACTOR - maxDist * FOG_START_FACTOR <= 0.0f)
        return;

    float px = _playerWorldPos.x;
    float pz = _playerWorldPos.z;

    for (auto& [key, entry] : _store.entries())
    {
        if (entry.status != ChunkStatus::Active)
            continue;

        // Центр чанка в мировых координатах
        ax::Vec3 center = chunkToWorld(key);
        center.x += CHUNK_SIZE_X * 0.5f;
        center.z += CHUNK_SIZE_Z * 0.5f;

        float dx = center.x - px;
        float dz = center.z - pz;
        const uint8_t opacity = chunkvisual::fogOpacity(dx, dz, maxDist, FOG_START_FACTOR, FOG_END_FACTOR);

        if (entry.visualNode)
            entry.visualNode->setOpacity(opacity);
        // Вода не трогаем — у неё кастомный шейдер с per-pixel туманом
    }
}

// =========================================================================
//  Геттеры
// =========================================================================
ax::Node* ChunkManager::getChunkNode(const ChunkKey& key) const
{
    auto it = _store.entries().find(key);
    if (it != _store.entries().end() && it->second.status == ChunkStatus::Active)
        return it->second.visualNode;
    return nullptr;
}
bool ChunkManager::isChunkActive(const ChunkKey& key) const
{
    auto it = _store.entries().find(key);
    return it != _store.entries().end() && it->second.status == ChunkStatus::Active;
}

bool ChunkManager::isViewReady(const ax::Vec3& playerWorldPos) const
{
    if (!_initialized || _paused)
        return false;

    const ChunkKey center = worldToChunk(playerWorldPos);
    // Последнее кольцо радиуса видимости полностью скрыто туманом (fogOpacity == 0 уже на
    // границе радиуса), поэтому его готовности ждать не нужно: всё, что видно, уже собрано.
    const int radius      = std::max(1, _cfg.streaming.renderDistance - 1);
    bool ready            = true;

    chunk_streaming::forEachVisible(center, radius, [&](const ChunkKey& key, int) {
        if (!ready)
            return;
        auto it = _store.entries().find(key);
        if (it == _store.entries().end())
        {
            ready = false;
            return;
        }
        const ChunkEntry& entry = it->second;
        if (entry.status != ChunkStatus::Active || !entry.chunkData || entry.dirty || entry.meshJob)
        {
            ready = false;
            return;
        }
        // Чанк без геометрии допустим только если он целиком воздух (иначе меш ещё не применён).
        if (!entry.visualNode && !entry.waterNode && !entry.chunkData->isAllAir())
            ready = false;
    });
    return ready;
}

// =========================================================================
//  setPixelArtAA — переключение кастомного шейдера террейна на лету
// =========================================================================
void ChunkManager::setPixelArtAA(bool enabled)
{
    if (_cfg.render.pixelArtAA == enabled)
        return;
    _cfg.render.pixelArtAA = enabled;

    // 1) Сэмплер атласа: LINEAR_MIPMAP_LINEAR для AA-шейдера, иначе режим из конфига.
    //    Действует немедленно для всех нодов (текстура общая).
    _visuals.applySettings(_cfg.render);

    // 2) Помечаем активные чанки dirty — ноды пересоберутся в processDirtyChunks()
    //    уже с актуальным _cfg.render.pixelArtAA (с программой или на чистом UNLIT).
    for (auto& [key, entry] : _store.entries())
    {
        if (entry.status == ChunkStatus::Active && entry.visualNode)
            entry.dirty = true;
    }
    AXLOGI("ChunkManager: pixelArtAA = %d (chunks marked for rebuild)", enabled ? 1 : 0);
}

// =========================================================================
//  Фильтрация текстур
// =========================================================================
// =========================================================================
//  Установка типа блока по мировым координатам
// =========================================================================

bool ChunkManager::setBlockAtWorldPos(const ax::Vec3& worldPos, BlockId id)
{
    ChunkKey key = worldToChunk(worldPos);
    auto it      = _store.entries().find(key);
    if (it == _store.entries().end())
        return false;

    ChunkEntry& entry = it->second;
    if (entry.status != ChunkStatus::Active || !entry.chunkData)
        return false;

    ax::Vec3 base = chunkToWorld(key);
    int lx        = static_cast<int>(std::floor(worldPos.x)) - static_cast<int>(base.x);
    int ly        = static_cast<int>(std::floor(worldPos.y)) - static_cast<int>(base.y);
    int lz        = static_cast<int>(std::floor(worldPos.z)) - static_cast<int>(base.z);

    if (lx < 0 || lx >= CHUNK_SIZE_X)
        return false;
    if (ly < 0 || ly >= CHUNK_SIZE_Y)
        return false;
    if (lz < 0 || lz >= CHUNK_SIZE_Z)
        return false;

    const BlockId previous = entry.chunkData->getBlock(lx, ly, lz);
    if (previous == id)
        return true;
    _store.recordEdit(key, lx, ly, lz, previous, id);
    entry.writableData().setBlock(lx, ly, lz, id);
    entry.revision = ++_workSerial;
    entry.dirty = true;

    _store.markBoundaryNeighborsDirty(key, lx, ly, lz);

    return true;
}
