/**
 * @file VoxelRaycaster.h
 * @brief Воксельный рейкастер с intent-driven подсветкой (паттерн A+C)
 *
 * Архитектура:
 * - VoxelRaycasterNode: только физика луча + рендер фидбека по режиму
 * - FirstPlayerController: управление режимами, тайминги, игровая логика
 *
 * Режимы (BlockInteractionMode):
 *   Look        → только highlight грани
 *   PlaceIntent → highlight + preview (fade-in при зажатом RMB)
 *   BreakHold   → highlight + прогресс разрушения (LMB hold)
 */

#pragma once
#include "axmol.h"
#include "ChunkManager.h"
#include "Core/VoxelRaycast.h"
#include "Gameplay/VoxelHit.h"
#include "Gameplay/VoxelTargetVisuals.h"
#include <memory>

namespace ax::backend
{
class ProgramState;
}

#include <optional>
#include <functional>
#include <cstdint>
#include <cmath>
#include <limits>
#include <VoxelCollisionResolver.h>

// ============================================================================
//  VoxelHit
// ============================================================================

// ============================================================================
//  namespace VoxelRay — stateless DDA
// ============================================================================

namespace VoxelRay
{

template <typename IsSolidFn>
std::optional<VoxelHit> castRay(const ax::Vec3& origin, const ax::Vec3& dir, float maxDistance, IsSolidFn&& isSolid)
{
    auto hit = voxel::castRay({origin.x, origin.y, origin.z}, {dir.x, dir.y, dir.z}, maxDistance, isSolid);
    if (!hit)
        return std::nullopt;
    return VoxelHit{hit->x, hit->y, hit->z,
                    {hit->position.x, hit->position.y, hit->position.z},
                    {hit->normal.x, hit->normal.y, hit->normal.z}, hit->t, BLOCK_AIR};
}
// Оптимизация двойного getBlockAtWorldPos — кэшируем ID в лямбде
inline std::optional<VoxelHit> castWorld(const ax::Vec3& origin,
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

template <typename IsSolidFn>
uint8_t exposedFaceMask(int bx, int by, int bz, IsSolidFn&& isSolidNeighbor)
{
    uint8_t mask = 0;
    if (!isSolidNeighbor(bx + 1, by, bz))
        mask |= (1u << 0);
    if (!isSolidNeighbor(bx - 1, by, bz))
        mask |= (1u << 1);
    if (!isSolidNeighbor(bx, by + 1, bz))
        mask |= (1u << 2);
    if (!isSolidNeighbor(bx, by - 1, bz))
        mask |= (1u << 3);
    if (!isSolidNeighbor(bx, by, bz + 1))
        mask |= (1u << 4);
    if (!isSolidNeighbor(bx, by, bz - 1))
        mask |= (1u << 5);
    return mask;
}

}  // namespace VoxelRay

// ============================================================================
//  BlockInteractionMode — игровые режимы взаимодействия
// ============================================================================

enum class BlockInteractionMode
{
    Look,         ///< Пассивный осмотр: только highlight грани
    PlaceIntent,  ///< Намерение поставить: highlight + preview (RMB hold)
    BreakHold,    ///< Разрушение: highlight + прогресс-бар (LMB hold)
};

// ============================================================================
//  VoxelRaycasterNode — рендер фидбека по режиму
// ============================================================================

class VoxelRaycasterNode : public ax::Node
{
public:
    using HitCallback  = std::function<void(const VoxelHit&)>;
    using MissCallback = std::function<void()>;

    static VoxelRaycasterNode* create(ax::Camera* camera, ChunkManager* mgr, float maxDist = 8.0f);

    bool init(ax::Camera* camera, ChunkManager* mgr, float maxDist);

    void setMaxDistance(float d) noexcept { _maxDist = d; }
    float getMaxDistance() const noexcept { return _maxDist; }

    // === Управление режимом извне (GameScene) ===
    void setInteractionMode(BlockInteractionMode mode);
    BlockInteractionMode getInteractionMode() const noexcept { return _mode; }

    // === Прогресс разрушения [0..1] ===
    void setBreakProgress(float t) noexcept { if (_visuals) _visuals->setBreakProgress(t); }

    // === Цвета подсветки ===
    void setFaceHighlightColor(const ax::Color4F& c) noexcept { if (_visuals) _visuals->setFaceColor(c); }
    void setPlacePreviewColor(const ax::Color4F& c) noexcept { if (_visuals) _visuals->setPreviewColor(c); }
    void setBreakProgressColor(const ax::Color4F& c) noexcept { if (_visuals) _visuals->setBreakColor(c); }

    // Управление видимостью превью блока
    void setPlacePreviewVisible(bool visible) noexcept { if (_visuals) _visuals->setPreviewVisible(visible); }
    bool isPlacePreviewVisible() const noexcept { return !_visuals || _visuals->isPreviewVisible(); }

    // Установка капсулы игрока для проверки коллизий
    void setPlayerCapsule(const PlayerCapsule* capsule) { _playerCapsule = capsule; }

    // === Коллбеки ===
    void setOnHit(HitCallback cb) { _onHit = std::move(cb); }
    void setOnMiss(MissCallback cb) { _onMiss = std::move(cb); }

    // === Состояние ===
    const std::optional<VoxelHit>& getLastHit() const noexcept { return _lastHit; }
    bool hasHit() const noexcept { return _lastHit.has_value(); }

    // === Действия (вызываются GameScene по таймингу) ===
    bool breakBlock();
    bool placeBlock(BlockId id);

    void update(float dt) override;

private:
    static ax::Vec3 cameraForward(const ax::Camera* cam);
    ~VoxelRaycasterNode() override;

    ax::Camera* _camera = nullptr;
    ChunkManager* _mgr = nullptr;
    float _maxDist = 8.0f;
    std::optional<VoxelHit> _lastHit;
    BlockInteractionMode _mode = BlockInteractionMode::Look;
    const PlayerCapsule* _playerCapsule = nullptr;
    std::unique_ptr<VoxelTargetVisuals> _visuals;
    HitCallback _onHit;
    MissCallback _onMiss;
};
