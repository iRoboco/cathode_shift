#include "SaveGameService.h"
#include "SaveData.h"
#include "axmol.h"

namespace
{
std::string savePath()
{
    return ax::FileUtils::getInstance()->getWritablePath() + "savegame.json";
}
}

bool SaveGameService::saveGame(const SaveData& data)
{
    const std::string json = encodeSaveData(data);
    const std::string path = savePath();
    const bool ok = ax::FileUtils::getInstance()->writeStringToFile(json, path);
    AXLOGI("SaveGameService: save {} -> {}", ok ? "OK" : "FAILED", path);
    return ok;
}

bool SaveGameService::loadGame(SaveData& data)
{
    if (!hasSave())
        return false;
    if (!decodeSaveData(ax::FileUtils::getInstance()->getStringFromFile(savePath()), data))
    {
        AXLOGW("SaveGameService: сохранение не удалось прочитать");
        return false;
    }
    return true;
}

bool SaveGameService::hasSave()
{
    return ax::FileUtils::getInstance()->isFileExist(savePath());
}
