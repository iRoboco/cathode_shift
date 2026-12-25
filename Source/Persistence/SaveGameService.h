/**
 * @file SaveGameService.h
 * @brief Чтение и запись данных сохранения.
 */
#pragma once

struct SaveData;

class SaveGameService
{
public:
    /// @brief Записывает снимок состояния. Возвращает false при ошибке записи.
    static bool saveGame(const SaveData& data);
    /// @brief Читает снимок. При ошибке выходные данные остаются прежними.
    static bool loadGame(SaveData& data);
    /// @brief Проверяет наличие файла сохранения.
    static bool hasSave();
};
