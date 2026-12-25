#pragma once

#include "WorldEdits.h"
#include <string>

// Данные сохранения не зависят от сцены или графического контекста.
struct SaveData
{
    float playerX = 0, playerY = 0, playerZ = 0;
    std::vector<WorldEditRecord> edits;
};

std::string encodeSaveData(const SaveData& data);
bool decodeSaveData(const std::string& json, SaveData& data);
