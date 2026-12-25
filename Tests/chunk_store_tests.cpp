#include "doctest.h"
#include "ChunkStore.h"

TEST_CASE("Хранилище: правки переживают выгрузку чанка")
{
    const ChunkKey key{-2, 0, 3};
    ChunkStore store;
    auto& entry = store.entries()[key];
    entry.status = ChunkStatus::Active;
    entry.chunkData = std::make_unique<ChunkData>(key);
    entry.chunkData->setBlock(1, 5, 2, BLOCK_STONE);
    store.recordEdit(key, 1, 5, 2, BLOCK_STONE, BLOCK_DIRT);
    entry.chunkData->setBlock(1, 5, 2, BLOCK_DIRT);
    CHECK_FALSE(store.restoreEdits({}));
    store.entries().erase(key);  // Выгрузка данных оставляет журнал.
    ChunkData regenerated(key);
    regenerated.setBlock(1, 5, 2, BLOCK_STONE);
    store.applyEdits(regenerated);
    CHECK(regenerated.getBlock(1, 5, 2) == BLOCK_DIRT);
    auto snapshot = store.snapshotEdits();
    store.clear();
    CHECK(store.snapshotEdits().empty());
    REQUIRE(store.restoreEdits(snapshot));
    CHECK(store.snapshotEdits().size() == 1);
}
