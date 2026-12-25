#include "doctest.h"
#include "ChunkMeshBuilder.h"
#include "ChunkVisuals.h"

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
