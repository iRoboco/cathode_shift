#pragma once

#include "VoxelData.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

struct MeshJob;
struct RenderSettings;
struct WorldSettings;
namespace ax { class Node; class Texture2D; class Mesh; class MeshMaterial; }

namespace chunkvisual
{
/// @brief Загружает атлас из кэша или создаёт процедурный. При инициализации доступен белый резервный атлас.
ax::Texture2D* loadTerrainAtlas(const RenderSettings& settings, bool allowFallback);
/// @brief Настраивает общий атлас в главном потоке.
void applyTextureFilter(ax::Texture2D* atlas, const RenderSettings& settings);
/// @brief Прозрачность террейна по горизонтальному расстоянию до центра чанка.
inline uint8_t fogOpacity(float dx, float dz, float maxDist, float startFactor, float endFactor)
{
    const float fogStart = maxDist * startFactor;
    const float fogRange = maxDist * endFactor - fogStart;
    if (fogRange <= 0.0f)
        return 255;
    const float dist = std::sqrt(dx * dx + dz * dz);
    return static_cast<uint8_t>((1.0f - std::clamp((dist - fogStart) / fogRange, 0.0f, 1.0f)) * 255.0f);
}
/// @brief Строит террейн в главном потоке для синхронного пути.
ax::Node* createTerrainNode(const ChunkKey& key, const ChunkData& data,
                           const ChunkData* neighborX0, const ChunkData* neighborX1,
                           const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                           const WorldSettings& settings, ax::Texture2D* atlas);
/// @brief Создаёт узел террейна в главном потоке. Узел принадлежит сцене после визуализации.
ax::Node* finishChunkNode(const ChunkKey& key, ax::Mesh* mesh, ax::Texture2D* atlas, bool voronoiTerrain, bool pixelArtAA);
/// @brief Создаёт узел из готового CPU-меша в главном потоке.
ax::Node* createJobNode(const MeshJob& job, ax::Texture2D* atlas, bool voronoiTerrain, bool pixelArtAA);
/// @brief Создаёт водный узел в главном потоке. material удерживается владельцем
/// и освобождается им при завершении или смене атласа.
ax::Node* createWaterNode(const ChunkKey& key, const ChunkData& data,
                          const ChunkData* neighborX0, const ChunkData* neighborX1,
                          const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                          ax::Texture2D* atlas, ax::MeshMaterial*& material,
                          float maxDist, float fogStartFactor, float fogEndFactor, int tag, int seaLevel);

/// @brief Ресурсы визуализации чанков. Все операции выполняются в главном потоке.
/// Атлас принадлежит кэшу Axmol, водный материал удерживается этим объектом.
class ChunkRenderCache
{
public:
    ChunkRenderCache() = default;
    ChunkRenderCache(const ChunkRenderCache&) = delete;
    ChunkRenderCache& operator=(const ChunkRenderCache&) = delete;

    void initialize(const RenderSettings& settings);
    /// @brief При потере контекста заменяет атлас и сбрасывает водный материал.
    /// Возвращает true, если атлас восстановлен и ноды нужно перестроить.
    bool restoreIfNeeded(const RenderSettings& settings);
    void release();
    void applySettings(const RenderSettings& settings);
    ax::Texture2D* atlas() const noexcept { return _atlas; }
    ax::Node* createWater(const ChunkKey& key, const ChunkData& data,
                          const ChunkData* neighborX0, const ChunkData* neighborX1,
                          const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                          float maxDist, float fogStartFactor, float fogEndFactor, int tag, int seaLevel);

private:
    ax::Texture2D* _atlas = nullptr;
    ax::MeshMaterial* _waterMaterial = nullptr;
};
}
