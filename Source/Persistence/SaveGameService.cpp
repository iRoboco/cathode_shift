#include "SaveGameService.h"
#include "SaveData.h"
#include "SaveFileStore.h"
#include "axmol.h"

namespace
{
std::filesystem::path savePath()
{
    return std::filesystem::u8path(ax::FileUtils::getInstance()->getWritablePath() + "savegame.json");
}

bool validSave(const std::string& contents)
{
    SaveData parsed;
    return decodeSaveData(contents, parsed);
}
}

bool SaveGameService::saveGame(const SaveData& data)
{
    const bool ok = savefiles::writeAtomic(savePath(), encodeSaveData(data), validSave);
    AXLOGI("SaveGameService: save {}", ok ? "OK" : "FAILED");
    return ok;
}

bool SaveGameService::loadGame(SaveData& data)
{
    std::string contents;
    bool fromBackup = false;
    if (!savefiles::readValid(savePath(), contents, validSave, fromBackup) || !decodeSaveData(contents, data))
    {
        AXLOGW("SaveGameService: сохранение не удалось прочитать");
        return false;
    }
    if (fromBackup)
        AXLOGW("SaveGameService: загружена резервная копия");
    return true;
}

bool SaveGameService::hasSave()
{
    return savefiles::exists(savePath());
}

std::string SaveGameService::readSavedWorldId()
{
    std::string contents;
    bool fromBackup = false;
    // readValid сам проверяет основной файл и резервную копию (валидатор — decodeSaveData).
    if (!savefiles::readValid(savePath(), contents, validSave, fromBackup))
        return {};
    SaveData data;
    if (!decodeSaveData(contents, data))
        return {};
    return data.worldId;
}
