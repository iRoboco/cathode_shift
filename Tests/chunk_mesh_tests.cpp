#include "doctest.h"
#include "ChunkMeshBuilder.h"
#include "ChunkVisuals.h"

TEST_CASE("Кубический меш: учебное разделение атрибутов")
{
    const std::vector<ChunkVertex> vertices = {{1, 2, 3, 0.25f, 0.5f}, {4, 5, 6, 0.75f, 1}};
    const auto arrays = deinterleaveChunkVertices(vertices);
    CHECK(arrays.positions == std::vector<float>{1, 2, 3, 4, 5, 6});
    CHECK(arrays.normals == std::vector<float>{0, 1, 0, 0, 1, 0});
    CHECK(arrays.uvs == std::vector<float>{0.25f, 0.5f, 0.75f, 1});
    CHECK(deinterleaveChunkVertices({}).positions.empty());
}

TEST_CASE("Кубический меш: пустой чанк")
{
    ChunkData chunk({0, 0, 0});
    std::vector<ChunkVertex> vertices;
    ax::IndexArray indices;
    buildChunkMesh(chunk, nullptr, nullptr, nullptr, nullptr, vertices, indices);
    CHECK(vertices.empty());
    CHECK(indices.empty());
    CHECK(createMesh(vertices, indices, nullptr) == nullptr);
    buildWaterMesh(chunk, nullptr, nullptr, nullptr, nullptr, vertices, indices);
    CHECK(vertices.empty());
    CHECK(indices.empty());
}

TEST_CASE("Кубический меш: открытые и закрытые грани на границе чанка")
{
    ChunkData chunk({0, 0, 0});
    ChunkData neighbor({1, 0, 0});
    chunk.setBlock(CHUNK_SIZE_X - 1, 10, 5, BLOCK_STONE);
    neighbor.setBlock(0, 10, 5, BLOCK_STONE);
    std::vector<ChunkVertex> vertices;
    ax::IndexArray indices;
    buildChunkMesh(chunk, nullptr, nullptr, nullptr, nullptr, vertices, indices);
    CHECK(vertices.size() == 24);
    CHECK(indices.size() == 36);
    vertices.clear();
    indices.clear();
    buildChunkMesh(chunk, nullptr, &neighbor, nullptr, nullptr, vertices, indices);
    CHECK(vertices.size() == 20);
    CHECK(indices.size() == 30);
}

TEST_CASE("Кубический меш: вода не закрывает грань камня")
{
    ChunkData chunk({0, 0, 0});
    chunk.setBlock(4, 10, 4, BLOCK_STONE);
    chunk.setBlock(5, 10, 4, BLOCK_WATER);
    std::vector<ChunkVertex> vertices;
    ax::IndexArray indices;
    buildChunkMesh(chunk, nullptr, nullptr, nullptr, nullptr, vertices, indices);
    CHECK(vertices.size() == 24);
    CHECK(indices.size() == 36);
}


TEST_CASE("Туман: ближние, переходные и дальние чанки")
{
    CHECK(chunkvisual::fogOpacity(0, 0, 100, 0.55f, 1.0f) == 255);
    CHECK(chunkvisual::fogOpacity(55, 0, 100, 0.55f, 1.0f) == 255);
    CHECK(chunkvisual::fogOpacity(100, 0, 100, 0.55f, 1.0f) == 0);
    CHECK(chunkvisual::fogOpacity(0, -120, 100, 0.55f, 1.0f) == 0);
    const auto middle = chunkvisual::fogOpacity(0, 77.5f, 100, 0.55f, 1.0f);
    CHECK(middle >= 126);
    CHECK(middle <= 128);
    CHECK(chunkvisual::fogOpacity(100, 0, 0, 0.55f, 1.0f) == 255);
}

TEST_CASE("Кубический меш: интерливинговый буфер совпадает с учебным форматом")
{
    ChunkData chunk({0, 0, 0});
    ChunkData neighbor({1, 0, 0});
    chunk.setBlock(CHUNK_SIZE_X - 1, 38, 4, BLOCK_STONE);
    chunk.setBlock(3, 38, 4, BLOCK_WATER);
    neighbor.setBlock(0, 38, 4, BLOCK_STONE);

    for (bool water : {false, true})
    {
        std::vector<ChunkVertex> legacy;
        ChunkInterleavedVertices packed;
        ax::IndexArray oldIndices, newIndices;
        if (water)
        {
            buildWaterMesh(chunk, nullptr, &neighbor, nullptr, nullptr, legacy, oldIndices);
            buildWaterMesh(chunk, nullptr, &neighbor, nullptr, nullptr, packed, newIndices);
        }
        else
        {
            buildChunkMesh(chunk, nullptr, &neighbor, nullptr, nullptr, legacy, oldIndices);
            buildChunkMesh(chunk, nullptr, &neighbor, nullptr, nullptr, packed, newIndices);
        }
        REQUIRE_FALSE(legacy.empty());
        REQUIRE(packed.data.size() == legacy.size() * ChunkInterleavedVertices::stride);
        REQUIRE(oldIndices.size() == newIndices.size());
        for (size_t i = 0; i < legacy.size(); ++i)
        {
            const auto& v = legacy[i];
            const size_t base = i * ChunkInterleavedVertices::stride;
            CHECK(packed.data[base] == v.x);
            CHECK(packed.data[base + 1] == v.y);
            CHECK(packed.data[base + 2] == v.z);
            CHECK(packed.data[base + 3] == v.u);
            CHECK(packed.data[base + 4] == v.v);
        }
        for (size_t i = 0; i < oldIndices.size(); ++i)
            CHECK(oldIndices.at(i) == newIndices.at(i));
    }
    CHECK(createMesh(ChunkInterleavedVertices{}, ax::IndexArray{}, nullptr) == nullptr);
}
