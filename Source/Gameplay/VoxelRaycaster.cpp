/**
 * @file VoxelRaycaster.cpp
 * @brief Реализация intent-driven подсветки с MeshRenderer
 */

#include "VoxelRaycaster.h"
#include "ChunkManager.h"
#include "Gameplay/BlockInteractor.h"
#include "ChunkMeshBuilder.h"    // Для ChunkVertex, buildChunkMesh, createMesh
#include "VoronoiMeshBuilder.h"  // voronoi::buildBlockFace — прицел по реальной грани
#include "renderer/backend/ProgramManager.h"
#include "renderer/backend/ProgramState.h"

USING_NS_AX;

namespace VoxelRay
{
// Оптимизация двойного getBlockAtWorldPos — кэшируем ID в лямбде
std::optional<VoxelHit> castWorld(const ax::Vec3& origin,
                                         const ax::Vec3& dir,
                                         float maxDistance,
                                         const ChunkManager* mgr)
{
    if (!mgr)
        return std::nullopt;

    BlockId lastSolidId = BLOCK_AIR;  // Кэш ID твердого блока
    auto result         = castRay(origin, dir, maxDistance, [mgr, &lastSolidId](int x, int y, int z) -> bool {
        BlockId id = mgr->getBlockAtWorldPos(
            ax::Vec3{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, static_cast<float>(z) + 0.5f});
        // Игнорируем воду: луч проходит сквозь неё до твердого блока
        if (id != BLOCK_AIR && id != BLOCK_WATER)
        {
            lastSolidId = id;
            return true;
        }
        return false;
    });

    if (result.has_value())
    {
        result->blockId = lastSolidId;  // Используем кэш вместо повторного запроса
    }
    return result;
}
}  // namespace VoxelRay


// ============================================================================
//  Фабрика / Инициализация
// ============================================================================

VoxelRaycasterNode* VoxelRaycasterNode::create(ax::Camera* camera, ChunkManager* mgr, float maxDist)
{
    auto* ret = new (std::nothrow) VoxelRaycasterNode();
    if (ret && ret->init(camera, mgr, maxDist))
    {
        ret->autorelease();
        return ret;
    }
    AX_SAFE_DELETE(ret);
    return nullptr;
}

bool VoxelRaycasterNode::init(ax::Camera* camera, ChunkManager* mgr, float maxDist)
{
    if (!Node::init())
        return false;
    if (!camera || !mgr)
        return false;

    _camera  = camera;
    _mgr     = mgr;
    _maxDist = maxDist;

    _visuals = std::make_unique<VoxelTargetVisuals>();
    if (!_visuals->init(this, mgr))
        return false;
    scheduleUpdateWithPriority(1);

    return true;
}

void VoxelRaycasterNode::setInteractionMode(BlockInteractionMode mode)
{
    if (_mode == mode)
        return;
    _mode = mode;

    if (_mode != BlockInteractionMode::PlaceIntent)
        _visuals->hidePlacePreview();

}

// ============================================================================
//  update — главный цикл с ветвлением по режиму
// ============================================================================

void VoxelRaycasterNode::update(float dt)
{
    if (!_camera || !_mgr)
        return;

    // Часы анимации прицела: тот же dt, что накапливает GameScene для террейна,
    // поэтому дрожание желе/покачивание травы у подсветки синхронно с гранью.
    _visuals->tick(dt);

    Vec3 eye;
    _camera->getNodeToWorldTransform().getTranslation(&eye);
    Vec3 forward = cameraForward(_camera);

    _lastHit = VoxelRay::castWorld(eye, forward, _maxDist, _mgr);

    if (!_lastHit.has_value() || _lastHit->normal == ax::Vec3::ZERO)
    {
        _visuals->hideAll();
        if (_onMiss)
            _onMiss();
        // Сбрасываем кэш при промахе
        _visuals->invalidateHighlight();
        _visuals->updateParticles(dt);  // Фрагменты живут независимо от хита
        return;
    }

    const VoxelHit& hit = *_lastHit;

    // Highlight грани — всегда при хите
    _visuals->updateFaceHighlight(hit);
    // Обновляем частицы каждый кадр
    _visuals->updateParticles(dt);

    // Остальной фидбек — по режиму
    switch (_mode)
    {
    case BlockInteractionMode::Look:
        _visuals->hidePlacePreview();
        break;

    case BlockInteractionMode::PlaceIntent:
        _visuals->updatePlacePreview(hit);
        break;

    case BlockInteractionMode::BreakHold:
        _visuals->hidePlacePreview();
        // Спавн пыли при удержании
        _visuals->updateDust(dt, hit);
        break;
    }

    if (_onHit)
        _onHit(hit);
}

namespace
{
BlockTarget blockTarget(const VoxelHit& h)
{
    return {h.bx, h.by, h.bz, static_cast<int>(h.normal.x), static_cast<int>(h.normal.y),
            static_cast<int>(h.normal.z), h.blockId};
}

bool writeBlock(ChunkManager* mgr, int x, int y, int z, BlockId id)
{
    return mgr->setBlockAtWorldPos(ax::Vec3{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f,
                                         static_cast<float>(z) + 0.5f}, id);
}
}

bool VoxelRaycasterNode::breakBlock()
{
    if (!_lastHit || !_mgr)
        return false;
    const VoxelHit& h = *_lastHit;
    const bool ok = BlockInteractor::breakBlock(blockTarget(h), [this](int x, int y, int z, BlockId id) {
        return writeBlock(_mgr, x, y, z, id);
    });
    if (ok)
    {
        _visuals->invalidateHighlight();
        // Для частиц достаточно сохранённого hit с типом удалённого блока.
        _visuals->spawnBreakFragments(h);
        AXLOG("[VoxelRaycaster] breakBlock at (%d, %d, %d) id=%u — OK", h.bx, h.by, h.bz,
              static_cast<unsigned>(h.blockId));
    }
    return ok;
}

bool VoxelRaycasterNode::placeBlock(BlockId id)
{
    if (!_lastHit || !_mgr)
        return false;
    const VoxelHit& h = *_lastHit;
    BlockBounds bounds{};
    const BlockBounds* player = nullptr;
    if (_playerCapsule)
    {
        const auto& p = _playerCapsule->bottomPos;
        const float r = _playerCapsule->radius;
        bounds = {p.x - r, p.y, p.z - r, p.x + r, p.y + _playerCapsule->height, p.z + r};
        player = &bounds;
    }
    const bool ok = BlockInteractor::placeBlock(blockTarget(h), id, player, [this](int x, int y, int z, BlockId value) {
        return writeBlock(_mgr, x, y, z, value);
    });
    if (ok)
        _visuals->invalidateHighlight();
    if (ok)
        AXLOG("[VoxelRaycaster] placeBlock id=%u at adjacent (%d, %d, %d) — OK", static_cast<unsigned>(id),
              h.adjX(), h.adjY(), h.adjZ());
    return ok;
}

// ============================================================================
//  Утилиты
// ============================================================================

// Унификация вычисления forward-вектора с учетом pitch как в FPC
Vec3 VoxelRaycasterNode::cameraForward(const ax::Camera* cam)
{
    if (!cam)
        return Vec3(0, 0, -1);
    float yaw   = AX_DEGREES_TO_RADIANS(cam->getRotation3D().y);
    float pitch = AX_DEGREES_TO_RADIANS(cam->getRotation3D().x);
    Vec3 fwd(-std::sinf(yaw), std::sinf(pitch), -std::cosf(yaw));
    fwd.x *= std::cosf(pitch);
    fwd.z *= std::cosf(pitch);
    fwd.normalize();
    return fwd;
}

VoxelRaycasterNode::~VoxelRaycasterNode() = default;
