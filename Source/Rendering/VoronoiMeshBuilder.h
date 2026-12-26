#pragma once

#include "VoxelData.h"
#include "Biome.h"
#include "axmol.h"  // ax::IndexArray и типы рендера
#include <functional>
#include <vector>

namespace voronoi
{
/// Вершина: позиция, UV атласа, нормаль грани (flat shading), параметры желе
/// (jm — маска дрожания k = softness·surf, jl — нагрузка 0..1; уходят в a_texCoord1
/// шейдера), а также материальные данные для «элегантного» фрагментника:
/// ao — вершинное ambient occlusion угла, tile — индекс тайла атласа,
/// sway — вес покачивания травы ветром (все трое едут в a_texCoord2).
struct Vertex
{
    float x, y, z;
    float u, v;
    float nx, ny, nz;
    float jm, jl;
    float ao, tile, sway;
};

/// Число float на вершину в интерливинге.
constexpr int kVertexStride = 13;
using WorldBlockAccessor = std::function<BlockId(int gx, int gy, int gz)>;

/// @brief Строит меш чанка с учётом соседей. Индексы должны иметь формат U_INT.
bool buildChunkMesh(const ChunkKey& key, const biome::BiomeConfig& biomes, const ChunkData& data,
                    const ChunkData* neighborX0, const ChunkData* neighborX1,
                    const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                    std::vector<Vertex>& vertices, ax::IndexArray& indices, bool allowCubePath = true);

/// @brief Строит видимую грань блока для подсветки.
bool buildBlockFace(const biome::BiomeConfig& biomes, const WorldBlockAccessor& blockAtWorld,
                    int bx, int by, int bz, int dirX, int dirY, int dirZ, float pushOut, float insetScale,
                    std::vector<Vertex>& outVerts, ax::IndexArray& outIndices);

/// @brief Строит сеточную (ортогональную) грань блока для простой заливки-подсветки:
/// 4 вершины + 2 треугольника, сдвинутые вдоль нормали на pushOut (без z-fight).
bool buildCubeFace(int bx, int by, int bz, int nx, int ny, int nz, float pushOut,
                   std::vector<Vertex>& outVerts, ax::IndexArray& outIndices);

/// @brief Упаковывает вершины для передачи в главный поток.
void packVertices(const std::vector<Vertex>& vertices, std::vector<float>& out);

/// @brief Создание графических объектов Axmol в главном потоке.
const std::vector<ax::MeshVertexAttrib>& vertexAttribs();
ax::Mesh* createMeshFromInterleaved(const std::vector<float>& verts, const ax::IndexArray& indices, ax::Texture2D* texture);
ax::Mesh* createMesh(const std::vector<Vertex>& vertices, const ax::IndexArray& indices, ax::Texture2D* texture);
}  // namespace voronoi
