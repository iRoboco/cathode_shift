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

TEST_CASE("Подсветка грани: заливка сеточного квада со сдвигом вдоль нормали")
{
    std::vector<voronoi::Vertex> verts;
    ax::IndexArray indices(ax::backend::IndexFormat::U_INT);
    constexpr float kPush = 0.01f;
    REQUIRE(voronoi::buildCubeFace(4, 10, -2, 0, 1, 0, kPush, verts, indices));
    REQUIRE(verts.size() == 4);
    CHECK(indices.size() == 6);
    // Вся грань лежит на y = 10 + 1 + kPush и накрывает квадрат блока [4,5] x [-2,-1].
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (const auto& v : verts)
    {
        CHECK(v.y == doctest::Approx(11.0f + kPush));
        CHECK(v.nx == doctest::Approx(0.0f));
        CHECK(v.ny == doctest::Approx(1.0f));
        minX = std::min(minX, v.x);
        maxX = std::max(maxX, v.x);
        minZ = std::min(minZ, v.z);
        maxZ = std::max(maxZ, v.z);
    }
    CHECK(minX == doctest::Approx(4.0f));
    CHECK(maxX == doctest::Approx(5.0f));
    CHECK(minZ == doctest::Approx(-2.0f));
    CHECK(maxZ == doctest::Approx(-1.0f));

    // Боковая грань сдвигается по своей оси.
    std::vector<voronoi::Vertex> side;
    ax::IndexArray sideIdx(ax::backend::IndexFormat::U_INT);
    REQUIRE(voronoi::buildCubeFace(4, 10, -2, 1, 0, 0, kPush, side, sideIdx));
    for (const auto& v : side)
        CHECK(v.x == doctest::Approx(5.0f + kPush));

    // Нулевая нормаль — грани нет (луч без хита: подсвечивать нечего).
    std::vector<voronoi::Vertex> none;
    ax::IndexArray noneIdx(ax::backend::IndexFormat::U_INT);
    CHECK_FALSE(voronoi::buildCubeFace(0, 0, 0, 0, 0, 0, kPush, none, noneIdx));
    CHECK(none.empty());
}

TEST_CASE("Подсветка грани: воронои-грань — сплошная заливка со сдвигом, а не полоска")
{
    biome::BiomeConfig biomes;
    biomes.enabled = false;
    biomes.forced = biome::BiomeType::Voronoi;
    auto world = [](int x, int y, int z) -> BlockId { return x == 0 && y == 0 && z == 0 ? BLOCK_STONE : BLOCK_AIR; };
    std::vector<voronoi::Vertex> face, pushed;
    ax::IndexArray fi(ax::backend::IndexFormat::U_INT), pi(ax::backend::IndexFormat::U_INT);
    REQUIRE(voronoi::buildBlockFace(biomes, world, 0, 0, 0, 0, 1, 0, 0.0f, 1.0f, face, fi));
    REQUIRE(voronoi::buildBlockFace(biomes, world, 0, 0, 0, 0, 1, 0, 0.01f, 1.0f, pushed, pi));
    REQUIRE(pushed.size() == face.size());
    CHECK(pi.size() == fi.size());
    for (size_t i = 0; i < face.size(); ++i)
    {
        const float dx = pushed[i].x - face[i].x;
        const float dy = pushed[i].y - face[i].y;
        const float dz = pushed[i].z - face[i].z;
        // Сдвиг ровно на pushOut по итоговой (сглаженной) нормали грани, вверх.
        CHECK(std::sqrt(dx * dx + dy * dy + dz * dz) == doctest::Approx(0.01f));
        CHECK(dy > 0.0f);
    }
}
