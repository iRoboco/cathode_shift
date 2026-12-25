#include "SaveGameService.h"
#include "GameScene.h"
#include "SaveData.h"
#include "axmol.h"

using namespace ax;

std::string SaveGameService::savePath()
{
    return FileUtils::getInstance()->getWritablePath() + "savegame.json";
}

bool SaveGameService::saveGame(GameScene* scene)
{
    if (!scene)
        return false;

    const Vec3 pos = scene->getPlayerPosition();
    SaveData data{pos.x, pos.y, pos.z, scene->getWorldEdits()};
    const std::string json = encodeSaveData(data);
    const std::string path = savePath();
    const bool ok = FileUtils::getInstance()->writeStringToFile(json, path);
    AXLOGI("SaveGameService: save {} -> {}", ok ? "OK" : "FAILED", path);
    return ok;
}

bool SaveGameService::loadGame(GameScene* scene)
{
    if (!scene || !hasSave())
        return false;

    SaveData data;
    if (!decodeSaveData(FileUtils::getInstance()->getStringFromFile(savePath()), data) ||
        !scene->restoreWorldEdits(data.edits))
    {
        AXLOGW("SaveGameService: сохранение не удалось прочитать или применить");
        return false;
    }

    scene->setPlayerPosition(Vec3{data.playerX, data.playerY, data.playerZ});
    return true;
}

bool SaveGameService::hasSave()
{
    return FileUtils::getInstance()->isFileExist(savePath());
}
