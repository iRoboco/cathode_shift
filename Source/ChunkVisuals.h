#pragma once

#include "VoxelData.h"

struct MeshJob;
namespace ax { class Node; class Texture2D; class Mesh; }

namespace chunkvisual
{
/// @brief Создаёт узел террейна в главном потоке. Узел принадлежит сцене после визуализации.
ax::Node* finishChunkNode(const ChunkKey& key, ax::Mesh* mesh, ax::Texture2D* atlas, bool voronoiTerrain, bool pixelArtAA);
/// @brief Создаёт узел из готового CPU-меша в главном потоке.
ax::Node* createJobNode(const MeshJob& job, ax::Texture2D* atlas, bool voronoiTerrain, bool pixelArtAA);
}
