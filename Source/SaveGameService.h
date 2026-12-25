/**
 * @file SaveGameService.h
 * @brief Сохранение позиции игрока и журнала изменений блоков в JSON.
 */
#pragma once

#include <string>

class GameScene;

class SaveGameService
{
public:
    /// @brief Сохранить текущее состояние сцены. @return true при успешной записи.
    static bool saveGame(GameScene* scene);
    /// @brief Загрузить состояние в сцену. @return true если файл найден и применён.
    static bool loadGame(GameScene* scene);
    /// @brief Проверяет наличие файла сохранения.
    static bool hasSave();

private:
    /// @brief Абсолютный путь к файлу сохранения в writable-каталоге.
    static std::string savePath();
};
