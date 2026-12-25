#pragma once

#include "VoxelData.h"

struct MeshJob;
namespace ax { class Node; class Texture2D; class Mesh; class MeshMaterial; }

namespace chunkvisual
{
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
                          float maxDist, float fogStartFactor, float fogEndFactor, int tag);
}
