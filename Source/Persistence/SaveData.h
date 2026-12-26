#pragma once

#include "WorldEdits.h"
#include <string>

// Данные сохранения не зависят от сцены или графического контекста.
struct SaveData
{
    float playerX = 0, playerY = 0, playerZ = 0;
    std::vector<WorldEditRecord> edits;
    // Углы камеры в градусах, как в контроллере Axmol.
    float playerPitch = 0, playerYaw = 0;
    // id мира из Content/config/worlds.json (версия формата 4).
    // Пустая строка — сейв старого формата (до выбора миров).
    std::string worldId;
};

std::string encodeSaveData(const SaveData& data);
bool decodeSaveData(const std::string& json, SaveData& data);
