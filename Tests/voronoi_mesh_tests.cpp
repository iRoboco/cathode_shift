#include "doctest.h"
#include "VoronoiMeshBuilder.h"

TEST_CASE("Вороной: пустой чанк не создаёт геометрию")
{
    ChunkData chunk({0, 0, 0});
    biome::BiomeConfig biomes;
    std::vector<voronoi::Vertex> vertices;
    ax::IndexArray indices(ax::backend::IndexFormat::U_INT);
    CHECK(voronoi::buildChunkMesh(chunk.getKey(), biomes, chunk, nullptr, nullptr, nullptr, nullptr, vertices, indices));
    CHECK(vertices.empty());
    CHECK(indices.empty());
}

TEST_CASE("Вороной: сосед закрывает грань кубического биома")
{
    ChunkData chunk({0, 0, 0});
    ChunkData neighbor({1, 0, 0});
    chunk.setBlock(CHUNK_SIZE_X - 1, 10, 5, BLOCK_STONE);
    neighbor.setBlock(0, 10, 5, BLOCK_STONE);
    biome::BiomeConfig biomes;
    biomes.enabled = false;
    biomes.forced = biome::BiomeType::Classic;
    std::vector<voronoi::Vertex> vertices;
    ax::IndexArray indices(ax::backend::IndexFormat::U_INT);
    REQUIRE(voronoi::buildChunkMesh(chunk.getKey(), biomes, chunk, nullptr, &neighbor, nullptr, nullptr, vertices, indices));
    CHECK(vertices.size() == 20);
    CHECK(indices.size() == 30);
}

TEST_CASE("Вороной: повторяемость геометрии и упаковки")
{
    ChunkData chunk({-1, 0, 2});
    chunk.setBlock(4, 10, 4, BLOCK_STONE);
    biome::BiomeConfig biomes;
    biomes.enabled = false;
    biomes.forced = biome::BiomeType::Voronoi;
    std::vector<voronoi::Vertex> a, b;
    ax::IndexArray ia(ax::backend::IndexFormat::U_INT), ib(ax::backend::IndexFormat::U_INT);
    REQUIRE(voronoi::buildChunkMesh(chunk.getKey(), biomes, chunk, nullptr, nullptr, nullptr, nullptr, a, ia));
    REQUIRE(voronoi::buildChunkMesh(chunk.getKey(), biomes, chunk, nullptr, nullptr, nullptr, nullptr, b, ib));
    REQUIRE_FALSE(a.empty());
    std::vector<float> pa, pb;
    voronoi::packVertices(a, pa);
    voronoi::packVertices(b, pb);
    CHECK(pa == pb);
    REQUIRE(ia.size() == ib.size());
    for (size_t i = 0; i < ia.size(); ++i)
        CHECK(ia.at<uint32_t>(i) == ib.at<uint32_t>(i));
}

TEST_CASE("Вороной: геометрия грани прицела сохраняет мировые координаты для анимации")
{
    biome::BiomeConfig biomes;
    biomes.enabled = false;
    biomes.forced = biome::BiomeType::Voronoi;
    auto world = [](int x, int y, int z) -> BlockId {
        return x == -3 && y == 10 && z == 4 ? BLOCK_STONE : BLOCK_AIR;
    };
    std::vector<voronoi::Vertex> a, b;
    ax::IndexArray ia(ax::backend::IndexFormat::U_INT), ib(ax::backend::IndexFormat::U_INT);
    REQUIRE(voronoi::buildBlockFace(biomes, world, -3, 10, 4, 0, 1, 0, 0.0f, 1.0f, a, ia));
    REQUIRE(voronoi::buildBlockFace(biomes, world, -3, 10, 4, 0, 1, 0, 0.0f, 1.0f, b, ib));
    REQUIRE(a.size() == b.size());
    CHECK(a.size() >= 3);
    std::vector<float> pa, pb;
    voronoi::packVertices(a, pa);
    voronoi::packVertices(b, pb);
    CHECK(pa == pb);
    CHECK(ia.size() == ib.size());
}

TEST_CASE("Контур грани: замкнутый путь и сохранение параметров деформации")
{
    std::vector<voronoi::Vertex> face = {
        {0,0,0, 0,0, 0,1,0, 0.4f,0.2f,1,0,0.5f},
        {1,0,0, 0,0, 0,1,0, 0.4f,0.2f,1,0,0.5f},
        {1,0,1, 0,0, 0,1,0, 0.4f,0.2f,1,0,0.5f},
        {0,0,1, 0,0, 0,1,0, 0.4f,0.2f,1,0,0.5f}};
    std::vector<voronoi::Vertex> ribbon;
    ax::IndexArray indices(ax::backend::IndexFormat::U_INT);
    REQUIRE(voronoi::buildFaceTrace(face, ribbon, indices));
    REQUIRE(ribbon.size() == 16);
    CHECK(indices.size() == 24);
    CHECK(ribbon.front().u == doctest::Approx(0.0));
    CHECK(ribbon.back().u == doctest::Approx(1.0));
    CHECK(ribbon[4].u == doctest::Approx(0.25));
    CHECK(ribbon[0].jm == doctest::Approx(0.4));
    CHECK(ribbon[0].nx == doctest::Approx(1.0));
    CHECK(ribbon[2].tile == doctest::Approx(1.0));
}
