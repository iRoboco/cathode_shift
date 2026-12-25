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

TEST_CASE("Хранилище: обновление только активных соседей на границе")
{
    ChunkStore store;
    const ChunkKey key{0, 0, 0};
    const ChunkKey left{-1, 0, 0};
    const ChunkKey right{1, 0, 0};
    const ChunkKey below{0, -1, 0};
    const ChunkKey front{0, 0, 1};
    store.entries()[left].status = ChunkStatus::Active;
    store.entries()[right].status = ChunkStatus::QueuedForUnload;
    store.entries()[below].status = ChunkStatus::Active;
    store.entries()[front].status = ChunkStatus::Active;

    CHECK(store.findActive(left) != nullptr);
    CHECK(store.findActive(right) == nullptr);
    store.markBoundaryNeighborsDirty(key, 0, 0, 1);
    CHECK(store.entries().at(left).dirty);
    CHECK(store.entries().at(below).dirty);
    CHECK_FALSE(store.entries().at(front).dirty);
    CHECK_FALSE(store.entries().at(right).dirty);

    store.entries().at(left).dirty = false;
    store.markNeighborsDirty(key);
    CHECK(store.entries().at(left).dirty);
    CHECK(store.entries().at(front).dirty);
    CHECK_FALSE(store.entries().at(right).dirty);
}
