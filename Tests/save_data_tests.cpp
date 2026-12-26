#include "doctest.h"
#include "SaveData.h"
#include "WorldGenerator.h"

TEST_CASE("Сохранение: позиция и правки восстанавливаются после чтения")
{
    const ChunkKey key{-4, 0, 7};
    ChunkData base(key);
    worldgen::generate(base);
    const auto original = base.getBlock(3, 10, 5);
    const BlockId changed = original == BLOCK_AIR ? BLOCK_STONE : BLOCK_AIR;
    WorldEdits edits;
    edits.record(key, 3, 10, 5, original, changed);
    SaveData data{1.25f, 42.0f, -3.5f, edits.snapshot()};
    SaveData loaded;
    REQUIRE(decodeSaveData(encodeSaveData(data), loaded));
    CHECK(loaded.playerX == data.playerX);
    CHECK(loaded.playerY == data.playerY);
    CHECK(loaded.playerZ == data.playerZ);
    WorldEdits restored;
    REQUIRE(restored.restore(loaded.edits));
    ChunkData regenerated(key);
    worldgen::generate(regenerated);
    restored.apply(regenerated);
    CHECK(regenerated.getBlock(3, 10, 5) == changed);
    restored.record(key, 3, 10, 5, changed, original);
    CHECK(restored.chunkCount() == 0);
}

TEST_CASE("Сохранение: старый формат и повреждённые записи")
{
    SaveData data;
    REQUIRE(decodeSaveData(R"({"version":1,"playerX":1,"playerY":2,"playerZ":3})", data));
    CHECK(data.edits.empty());
    CHECK(data.playerZ == 3);
    CHECK_FALSE(decodeSaveData(R"({"version":2,"playerX":1,"playerY":2,"playerZ":3,"edits":[{"chunk":[0,0,0],"local":[16,0,0],"original":1,"current":0}]})", data));
    CHECK_FALSE(decodeSaveData("{", data));
    CHECK(data.playerZ == 3); // Ошибка не меняет данные вызывающего кода
}

TEST_CASE("Журнал: некорректное восстановление сохраняет прежние правки")
{
    WorldEdits edits;
    edits.record({0, 0, 0}, 1, 2, 3, BLOCK_STONE, BLOCK_AIR);
    auto records = edits.snapshot();
    records.push_back(records.front());
    CHECK_FALSE(edits.restore(records));
    CHECK(edits.snapshot().size() == 1);
}

TEST_CASE("Сохранение: перенос старого формата в новый сохраняет позицию")
{
    SaveData legacy;
    REQUIRE(decodeSaveData(R"({"version":1,"playerX":-12.5,"playerY":70,"playerZ":8})", legacy));
    legacy.edits.push_back({{-1, 0, 2}, 15, 255, 0, BLOCK_AIR, BLOCK_DIRT});
    SaveData restored;
    REQUIRE(decodeSaveData(encodeSaveData(legacy), restored));
    REQUIRE(restored.edits.size() == 1);
    CHECK(restored.playerX == -12.5f);
    CHECK(restored.playerY == 70.0f);
    CHECK(restored.playerZ == 8.0f);
    CHECK(restored.edits[0].key == ChunkKey{-1, 0, 2});
    CHECK(restored.edits[0].current == BLOCK_DIRT);
}

TEST_CASE("Сохранение: направление взгляда и совместимость")
{
    SaveData data;
    data.playerPitch = -32.5f;
    data.playerYaw = 147.25f;
    SaveData loaded;
    REQUIRE(decodeSaveData(encodeSaveData(data), loaded));
    CHECK(loaded.playerPitch == data.playerPitch);
    CHECK(loaded.playerYaw == data.playerYaw);
    REQUIRE(decodeSaveData(R"({"version":2,"playerX":1,"playerY":2,"playerZ":3,"edits":[]})", loaded));
    CHECK(loaded.playerPitch == 0);
    CHECK(loaded.playerYaw == 0);
    CHECK_FALSE(decodeSaveData(R"({"version":3,"playerX":1,"playerY":2,"playerZ":3,"playerPitch":"bad","playerYaw":0,"edits":[]})", loaded));
}

TEST_CASE("Сохранение: id мира в версии 4 и совместимость со старыми сейвами")
{
    SaveData data;
    data.playerX = 5.0f;
    data.worldId = "overworld";
    SaveData loaded;
    REQUIRE(decodeSaveData(encodeSaveData(data), loaded));
    CHECK(loaded.worldId == "overworld");
    CHECK(loaded.playerX == 5.0f);

    // Сейв версии 3 (без worldId) читается, мир пустой → выбирается по умолчанию.
    REQUIRE(decodeSaveData(R"({"version":3,"playerX":1,"playerY":2,"playerZ":3,"playerPitch":0,"playerYaw":0,"edits":[]})", loaded));
    CHECK(loaded.worldId.empty());

    // Версия 4 без обязательного поля worldId или с неверным типом отклоняется целиком.
    CHECK_FALSE(decodeSaveData(R"({"version":4,"playerX":1,"playerY":2,"playerZ":3,"playerPitch":0,"playerYaw":0,"edits":[]})", loaded));
    CHECK_FALSE(decodeSaveData(R"({"version":4,"worldId":42,"playerX":1,"playerY":2,"playerZ":3,"playerPitch":0,"playerYaw":0,"edits":[]})", loaded));
    REQUIRE(decodeSaveData(R"({"version":4,"worldId":"classic","playerX":1,"playerY":2,"playerZ":3,"playerPitch":0,"playerYaw":0,"edits":[]})", loaded));
    CHECK(loaded.worldId == "classic");

    // Круговорот: пустой id мира тоже кодируется и читается обратно (сейв без мира).
    SaveData noWorld;
    SaveData back;
    REQUIRE(decodeSaveData(encodeSaveData(noWorld), back));
    CHECK(back.worldId.empty());
}
