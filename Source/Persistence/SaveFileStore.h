#pragma once

#include <filesystem>
#include <string>

// Файловые операции сохранения. Вызываются последовательно из главного потока.
namespace savefiles
{
using Validator = bool (*)(const std::string&);

// Готовый файл заменяется только после записи и сброса временного файла.
bool writeAtomic(const std::filesystem::path& path, const std::string& contents, Validator valid);
// Сначала проверяет основной файл, затем резервную копию.
bool readValid(const std::filesystem::path& path, std::string& contents, Validator valid, bool& fromBackup);
bool exists(const std::filesystem::path& path);
}
