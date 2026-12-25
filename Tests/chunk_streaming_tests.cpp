#include "doctest.h"
#include "ChunkStreaming.h"
#include "ChunkStreamer.h"
#include <set>
#include <utility>

TEST_CASE("Стриминг: видимые чанки и приоритет")
{
    const ChunkKey player{-3, 0, 7};
    std::set<std::pair<int, int>> keys;
    chunk_streaming::forEachVisible(player, 2, [&](const ChunkKey& key, int priority) {
        CHECK(key.y == 0);
        CHECK(priority == chunk_streaming::distance(key, player));
        CHECK(priority <= 2);
        keys.emplace(key.x, key.z);
    });
    CHECK(keys.size() == 25);
    CHECK(keys.count({-5, 5}) == 1);
    CHECK(keys.count({0, 7}) == 0);
}

TEST_CASE("Стриминг: запас удерживает чанки на границе")
{
    const ChunkKey player{0, 0, 0};
    CHECK_FALSE(chunk_streaming::shouldUnload({3, 0, -3}, player, 2, 1));
    CHECK(chunk_streaming::shouldUnload({4, 0, 0}, player, 2, 1));
    CHECK(chunk_streaming::distance({-2, 0, 1}, player) == 2);
}


TEST_CASE("Соседи чанка по горизонтали")
{
    const ChunkKey key{4, 2, -3};
    const auto neighbors = chunk_streaming::horizontalNeighbors(key);
    CHECK(neighbors[0] == ChunkKey{3, 2, -3});
    CHECK(neighbors[1] == ChunkKey{5, 2, -3});
    CHECK(neighbors[2] == ChunkKey{4, 2, -4});
    CHECK(neighbors[3] == ChunkKey{4, 2, -2});
}

TEST_CASE("Стример: кандидаты исключают активные и ожидающие чанки")
{
    ChunkStore store;
    ChunkStreamer streamer;
    const ChunkKey center{0, 0, 0};
    store.entries()[center].status = ChunkStatus::Active;
    const ChunkKey pending{1, 0, 0};
    streamer.beginGeneration(pending);
    auto candidates = streamer.loadCandidates(store, center, 1);
    CHECK(candidates.size() == 7);
    for (const auto& candidate : candidates)
    {
        CHECK_FALSE(candidate.second == center);
        CHECK_FALSE(candidate.second == pending);
    }
    streamer.finishGeneration(pending);
    CHECK(streamer.loadCandidates(store, center, 1).size() == 8);
}
