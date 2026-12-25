#include "doctest.h"
#include "WorldEdits.h"
#include "WorldGenerator.h"

TEST_CASE("WorldEdits: правки переживают выгрузку и повторную генерацию")
{
    WorldEdits edits;
    const ChunkKey key{-2, 0, 3};
    BlockId original;
    {
        ChunkData loaded(key);
        worldgen::generate(loaded);
        original = loaded.getBlock(4, 20, 7);
        const BlockId changed = original == BLOCK_AIR ? BLOCK_STONE : BLOCK_AIR;
        edits.record(key, 4, 20, 7, original, changed);
        loaded.setBlock(4, 20, 7, changed);
    }
    ChunkData restored(key);
    worldgen::generate(restored);
    CHECK(restored.getBlock(4, 20, 7) == original);
    edits.apply(restored);
    const BlockId changed = original == BLOCK_AIR ? BLOCK_STONE : BLOCK_AIR;
    CHECK(restored.getBlock(4, 20, 7) == changed);
    edits.record(key, 4, 20, 7, changed, original);
    CHECK(edits.chunkCount() == 0);
    ChunkData regenerated(key);
    worldgen::generate(regenerated);
    edits.apply(regenerated);
    CHECK(regenerated.getBlock(4, 20, 7) == original);
}

TEST_CASE("WorldEdits: независимые чанки, воздух и границы")
{
    WorldEdits edits;
    ChunkData a({0, 0, 0}), b({1, 0, 0});
    a.setBlock(0, 255, 15, BLOCK_STONE);
    edits.record(a.getKey(), 0, 255, 15, BLOCK_STONE, BLOCK_AIR);
    edits.record(b.getKey(), 15, 0, 0, BLOCK_AIR, BLOCK_DIRT);
    edits.record(b.getKey(), -1, 0, 0, BLOCK_AIR, BLOCK_DIRT);
    edits.record(b.getKey(), 0, 256, 0, BLOCK_AIR, BLOCK_DIRT);
    edits.apply(a);
    edits.apply(b);
    CHECK(a.getBlock(0, 255, 15) == BLOCK_AIR);
    CHECK(b.getBlock(15, 0, 0) == BLOCK_DIRT);
    CHECK(b.getBlock(0, 0, 0) == BLOCK_AIR);
    CHECK(edits.chunkCount() == 2);
    edits.clear();
    CHECK(edits.chunkCount() == 0);
}
