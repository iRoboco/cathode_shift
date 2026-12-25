#pragma once

#include "Biome.h"
#include "ChunkWorkRevision.h"
#include "ChunkMeshBuilder.h"
#include <atomic>
#include <memory>

// =========================================================================
//  MeshJob — задача фоновой сборки меша
// =========================================================================
//  Воркер работает ТОЛЬКО с неизменяемыми версиями ChunkData, а не с живыми данными
//  _chunks: главный поток вправе менять блоки и выгружать соседей, пока задача
//  в очереди/выполняется. Результат — CPU-массивы; GPU-объекты (ax::Mesh, ноды)
//  создаются исключительно в главном потоке в processMeshResults().
struct MeshJob
{
    ChunkKey key{};
    ChunkWorkStamp stamp{};  ///< Состояние мира на момент снимка
    bool voronoi = false;
    biome::BiomeConfig biomes{};  ///< Копия конфига биомов на момент постановки задачи

    // Вход: снимок чанка и 4 соседей по X/Z (nullptr — сосед не загружен → воздух)
    std::shared_ptr<const ChunkData> self;
    std::shared_ptr<const ChunkData> nbX0, nbX1, nbZ0, nbZ1;

    std::atomic<bool> cancelled{false};  ///< Выставляется главным потоком (выгрузка/пересоздание чанка)

    // Выход (пишет воркер, читает главный поток после передачи через _meshDone под мьютексом)
    bool built     = false;  ///< Есть геометрия
    bool truncated = false;  ///< Воронои-меш усечён по kMaxVertices
    std::vector<float> vertices;             ///< Воронои-путь: интерливинг pos3+normal3+uv2+jelly2
    ChunkInterleavedVertices cubeVerts;      ///< Кубический путь: готовый буфер XYZ + UV
    ax::IndexArray indices;
};

namespace chunkmesh
{
/// @brief Строит CPU-геометрию по снимкам чанков. Вызывается одним воркером.
void runMeshJob(MeshJob& job);
}  // namespace chunkmesh
