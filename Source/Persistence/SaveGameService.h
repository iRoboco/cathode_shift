/**
 * @file SaveGameService.h
 * @brief Чтение и запись данных сохранения.
 */
#pragma once

#include <string>

struct SaveData;

class SaveGameService
{
public:
    /// @brief Записывает снимок состояния. Возвращает false при ошибке записи.
    static bool saveGame(const SaveData& data);
    /// @brief Читает снимок. При ошибке выходные данные остаются прежними.
    static bool loadGame(SaveData& data);
    /// @brief Прочитать только id мира из сейва (без создания сцены).
    /// Нужен GameScene::createFromSave, чтобы сразу поднять правильный мир.
    /// @return id мира или пустая строка (нет сейва / поля / повреждённый файл).
    static std::string readSavedWorldId();
    /// @brief Проверяет наличие файла сохранения.
    static bool hasSave();
};
