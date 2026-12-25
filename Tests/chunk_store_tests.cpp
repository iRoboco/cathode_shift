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

TEST_CASE("Хранилище: снимок меша независим и учитывает ревизии соседей")
{
    ChunkStore store;
    const ChunkKey key{0, 0, 0};
    const ChunkKey left{-1, 0, 0};
    const ChunkKey right{1, 0, 0};
    auto& center = store.entries()[key];
    center.status = ChunkStatus::Active;
    center.revision = 10;
    center.chunkData = std::make_unique<ChunkData>(key);
    center.chunkData->setBlock(1, 2, 3, BLOCK_STONE);
    auto& neighbor = store.entries()[left];
    neighbor.status = ChunkStatus::Active;
    neighbor.revision = 20;
    neighbor.chunkData = std::make_unique<ChunkData>(left);
    neighbor.chunkData->setBlock(1, 2, 3, BLOCK_DIRT);
    store.entries()[right].status = ChunkStatus::QueuedForUnload;

    auto snapshot = store.snapshotMesh(key, center, 7);
    REQUIRE(static_cast<bool>(snapshot.self));
    REQUIRE(static_cast<bool>(snapshot.nbX0));
    CHECK_FALSE(static_cast<bool>(snapshot.nbX1));
    CHECK(snapshot.stamp.neighbors[0] == 20);
    CHECK(snapshot.stamp.neighbors[1] == 0);
    CHECK(snapshot.stamp.matches(store.meshStamp(key, center, 7)));
    CHECK(snapshot.self.get() == center.chunkData.get());
    CHECK(snapshot.nbX0.get() == neighbor.chunkData.get());
    auto second = store.snapshotMesh(key, center, 7);
    CHECK(second.self.get() == snapshot.self.get());
    CHECK(second.nbX0.get() == snapshot.nbX0.get());

    center.writableData().setBlock(1, 2, 3, BLOCK_AIR);
    neighbor.writableData().setBlock(1, 2, 3, BLOCK_AIR);
    CHECK(snapshot.self.get() != center.chunkData.get());
    CHECK(snapshot.nbX0.get() != neighbor.chunkData.get());
    CHECK(center.chunkData->getBlock(1, 2, 3) == BLOCK_AIR);
    CHECK(neighbor.chunkData->getBlock(1, 2, 3) == BLOCK_AIR);
    neighbor.revision = 21;
    store.entries().erase(left);
    CHECK(snapshot.self->getBlock(1, 2, 3) == BLOCK_STONE);
    CHECK(snapshot.nbX0->getBlock(1, 2, 3) == BLOCK_DIRT);
    CHECK(second.nbX0->getBlock(1, 2, 3) == BLOCK_DIRT);
    CHECK_FALSE(snapshot.stamp.matches(store.meshStamp(key, center, 7)));
    CHECK_FALSE(snapshot.stamp.matches(store.meshStamp(key, center, 8)));

    // Новая версия не разделяется со старыми снимками и редактируется на месте.
    auto* current = center.chunkData.get();
    center.writableData().setBlock(2, 2, 3, BLOCK_DIRT);
    CHECK(center.chunkData.get() == current);
}
