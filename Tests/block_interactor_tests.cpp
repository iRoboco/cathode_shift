#include "doctest.h"
#include "Gameplay/BlockInteractor.h"

TEST_CASE("BlockInteractor: разрушение и отказ мира")
{
    BlockTarget target{2, 4, -3, 0, 1, 0, BLOCK_STONE};
    int calls = 0;
    auto write = [&](int x, int y, int z, BlockId id) {
        ++calls;
        CHECK(x == 2);
        CHECK(y == 4);
        CHECK(z == -3);
        CHECK(id == BLOCK_AIR);
        return false;
    };
    CHECK_FALSE(BlockInteractor::breakBlock(target, write));
    CHECK(calls == 1);
    target.block = BLOCK_WATER;
    CHECK_FALSE(BlockInteractor::breakBlock(target, write));
    target.block = BLOCK_STONE;
    target.ny = 0;
    CHECK_FALSE(BlockInteractor::breakBlock(target, write));
    CHECK(calls == 1);
}

TEST_CASE("BlockInteractor: установка и границы игрока")
{
    BlockTarget target{0, 0, 0, 1, 0, 0, BLOCK_STONE};
    BlockBounds player{1.1f, 0, 0, 1.8f, 1.8f, 0.8f};
    int calls = 0;
    auto write = [&](int x, int y, int z, BlockId id) {
        ++calls;
        CHECK(x == 1);
        CHECK(y == 0);
        CHECK(z == 0);
        CHECK(id == BLOCK_DIRT);
        return true;
    };
    CHECK_FALSE(BlockInteractor::placeBlock(target, BLOCK_DIRT, &player, write));
    CHECK(calls == 0);
    player = {2, 0, 0, 3, 1.8f, 1}; // Касание границы допустимо
    CHECK_FALSE(BlockInteractor::placeBlock(target, BLOCK_AIR, &player, write));
    CHECK(BlockInteractor::placeBlock(target, BLOCK_DIRT, &player, write));
    CHECK(calls == 1);
}
