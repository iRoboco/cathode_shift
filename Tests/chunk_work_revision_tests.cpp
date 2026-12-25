#include "doctest.h"
#include "ChunkWorkRevision.h"

TEST_CASE("Ревизии меша: мир, чанк и четыре соседа")
{
    const ChunkWorkStamp snapshot{3, 10, {11, 12, 0, 14}};
    CHECK(snapshot.matches(snapshot));
    auto current = snapshot;
    ++current.epoch;
    CHECK_FALSE(snapshot.matches(current));
    current = snapshot;
    ++current.revision;
    CHECK_FALSE(snapshot.matches(current));
    for (size_t i = 0; i < snapshot.neighbors.size(); ++i)
    {
        current = snapshot;
        ++current.neighbors[i];
        CHECK_FALSE(snapshot.matches(current));
    }
    current = snapshot;
    current.neighbors[0] = 0;
    CHECK_FALSE(snapshot.matches(current)); // Сосед выгружен
    current = snapshot;
    current.revision = 15;
    CHECK_FALSE(snapshot.matches(current)); // Чанк создан заново
}

TEST_CASE("Генерация: повторный запрос и смена мира")
{
    const ChunkGenerationStamp request{4, 20};
    CHECK(request.matches({4, 20}));
    CHECK_FALSE(request.matches({4, 21}));
    CHECK_FALSE(request.matches({5, 20}));
}
