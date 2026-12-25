#include "doctest.h"
#include "VoxelData.h"
#include "WorldGenerator.h"
#include <future>

TEST_CASE("Voxel: мировые координаты на границах чанков")
{
    const auto a = voxel::worldToChunk({0.0f, 0.0f, 0.0f});
    CHECK(a == ChunkKey{0, 0, 0});
    const auto b = voxel::worldToChunk({-0.01f, -0.01f, -0.01f});
    CHECK(b == ChunkKey{-1, -1, -1});
    const auto c = voxel::worldToChunk({16.0f, 256.0f, 16.0f});
    CHECK(c == ChunkKey{1, 1, 1});
    const auto d = voxel::worldToChunk({-16.0f, -256.0f, -16.0f});
    CHECK(d == ChunkKey{-1, -1, -1});
    const auto e = voxel::worldToChunk({-16.01f, -256.01f, -16.01f});
    CHECK(e == ChunkKey{-2, -2, -2});
}

TEST_CASE("Voxel: начало чанка преобразуется обратно в ключ")
{
    for (const ChunkKey key : {ChunkKey{3, 2, -5}, ChunkKey{-8, -2, 4}, ChunkKey{0, 0, 0}})
        CHECK(voxel::worldToChunk(voxel::chunkToWorld(key)) == key);
    const auto origin = voxel::chunkToWorld({-2, 1, 3});
    CHECK(origin.x == -32.0f);
    CHECK(origin.y == 256.0f);
    CHECK(origin.z == 48.0f);
}

TEST_CASE("WorldGenerator: одинаковый ключ даёт одинаковые блоки")
{
    ChunkData first({-3, 0, 7});
    ChunkData second({-3, 0, 7});
    worldgen::generate(first);
    worldgen::generate(second);
    CHECK_FALSE(first.isAllAir());
    CHECK(first.maxFilledY() == second.maxFilledY());
    CHECK(first.rawBlocks() == second.rawBlocks());
}

TEST_CASE("WorldGenerator: параллельная генерация совпадает с последовательной")
{
    const ChunkKey key{-3, 0, 7};
    ChunkData reference(key);
    worldgen::generate(reference);
    auto generate = [key] {
        ChunkData chunk(key);
        worldgen::generate(chunk);
        return chunk;
    };
    auto first = std::async(std::launch::async, generate);
    auto second = std::async(std::launch::async, generate);
    auto a = first.get();
    auto b = second.get();
    CHECK(a.maxFilledY() == reference.maxFilledY());
    CHECK(b.maxFilledY() == reference.maxFilledY());
    CHECK(a.rawBlocks() == reference.rawBlocks());
    CHECK(b.rawBlocks() == reference.rawBlocks());
}
