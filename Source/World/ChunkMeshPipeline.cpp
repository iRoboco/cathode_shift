#include "ChunkMeshPipeline.h"
#include "VoronoiMeshBuilder.h"

namespace chunkmesh
{
/// Выполняется в воркере. Не трогает ничего, кроме полей задачи.
void runMeshJob(MeshJob& j)
{
    if (j.cancelled.load(std::memory_order_relaxed) || !j.self)
        return;

    if (j.voronoi)
    {
        j.indices = ax::IndexArray(ax::backend::IndexFormat::U_INT);
        std::vector<voronoi::Vertex> verts;
        j.truncated = !voronoi::buildChunkMesh(j.key, j.biomes, *j.self, j.nbX0.get(), j.nbX1.get(), j.nbZ0.get(),
                                               j.nbZ1.get(), verts, j.indices);
        voronoi::packVertices(verts, j.vertices);
        j.built = !verts.empty() && !j.indices.empty();
    }
    else
    {
        buildChunkMesh(*j.self, j.nbX0.get(), j.nbX1.get(), j.nbZ0.get(), j.nbZ1.get(), j.cubeVerts, j.indices);
        j.built = !j.cubeVerts.empty();
    }
}
}  // namespace chunkmesh
