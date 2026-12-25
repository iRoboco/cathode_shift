#pragma once

#include "VoxelData.h"
#include "axmol.h"  // ax::IndexArray
#include <array>
#include <vector>

// Построение кубической геометрии чанков. Реализация не создаёт графические объекты.

/**
 * @struct ChunkVertex
 * @brief Интерливинговая структура вершины для воксельного меша.
 *
 * Оптимизирована под UNLIT-рендеринг:
 * - Позиция (x,y,z): локальные координаты внутри чанка [0..16]×[0..256]×[0..16]
 * - Текстура (u,v): нормированные UV-координаты для атласа [0.0..1.0]
 *
 * Размер: 5 × float = 20 байт. Нормали не хранятся — вычисляются в шейдере
 * или задаются константой для UNLIT-материала.
 */
struct ChunkVertex
{
    float x, y, z;  ///< Позиция вершины в локальном пространстве чанка
    float u, v;     ///< UV-координаты для выборки из текстурного атласа
};

/// @brief UV тайла в атласе и индекс тайла для грани блока.
std::array<float, 4> calculateTileUV(uint16_t tileIndex, int atlasSize = 4);
std::array<float, 4> calculateBlockUV(uint16_t blockId, int atlasSize = 4);
uint16_t getBlockTileIndex(uint16_t blockId, int face);

/// @brief Строит геометрию террейна с учётом соседних чанков.
void buildChunkMesh(const ChunkData& data, const ChunkData* neighborX0, const ChunkData* neighborX1,
                    const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                    std::vector<ChunkVertex>& vertices, ax::IndexArray& indices, uint16_t defaultBlockUV = 1);

/// @brief Строит поверхность воды с учётом соседних чанков.
void buildWaterMesh(const ChunkData& data, const ChunkData* neighborX0, const ChunkData* neighborX1,
                    const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                    std::vector<ChunkVertex>& vertices, ax::IndexArray& indices);

/// @brief Создаёт графический меш Axmol в главном потоке.
ax::Mesh* createMesh(const std::vector<ChunkVertex>& vertices, const ax::IndexArray& indices, ax::Texture2D* texture);
