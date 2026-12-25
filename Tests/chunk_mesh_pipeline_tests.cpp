#include "doctest.h"
#include "ChunkMeshPipeline.h"

TEST_CASE("Фоновый меш: кубический снимок и отмена")
{
    MeshJob job;
    auto data = std::make_shared<ChunkData>(ChunkKey{0, 0, 0});
    data->setBlock(4, 10, 4, BLOCK_STONE);
    job.self = std::move(data);
    job.cancelled.store(true);
    chunkmesh::runMeshJob(job);
    CHECK_FALSE(job.built);
    CHECK(job.cubeVerts.empty());
    CHECK(job.indices.empty());

    job.cancelled.store(false);
    chunkmesh::runMeshJob(job);
    CHECK(job.built);
    CHECK(job.cubeVerts.size() == 24);
    CHECK(job.indices.size() == 36);
    CHECK(job.vertices.empty());
}

TEST_CASE("Фоновый меш: снимок Вороного и отсутствующие данные")
{
    MeshJob job;
    job.voronoi = true;
    chunkmesh::runMeshJob(job);
    CHECK_FALSE(job.built);
    auto data = std::make_shared<ChunkData>(ChunkKey{0, 0, 0});
    data->setBlock(4, 10, 4, BLOCK_STONE);
    job.self = std::move(data);
    job.biomes.enabled = false;
    job.biomes.forced = biome::BiomeType::Classic;
    chunkmesh::runMeshJob(job);
    CHECK(job.built);
    CHECK_FALSE(job.truncated);
    CHECK_FALSE(job.vertices.empty());
    CHECK_FALSE(job.indices.empty());
    CHECK(job.cubeVerts.empty());
}
