#include "doctest.h"
#include "SaveFileStore.h"
#include "SaveData.h"
#include <atomic>
#include <chrono>
#include <fstream>

namespace
{
struct TemporarySaveDirectory
{
    std::filesystem::path path;
    TemporarySaveDirectory()
    {
        static std::atomic<unsigned> counter{0};
        const auto base = std::filesystem::temp_directory_path();
        const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        do
        {
            path = base / ("cathode-save-test-" + std::to_string(tick) + "-" + std::to_string(counter++));
        } while (!std::filesystem::create_directory(path));
    }
    ~TemporarySaveDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

std::filesystem::path withSuffix(std::filesystem::path path, const char* suffix)
{
    path += suffix;
    return path;
}

bool validSave(const std::string& contents)
{
    SaveData data;
    return decodeSaveData(contents, data);
}
}

TEST_CASE("Файлы сохранения: замена и восстановление резервной копии")
{
    TemporarySaveDirectory directory;
    const auto path = directory.path / "savegame.json";
    SaveData data;
    data.playerX = 1;
    const auto first = encodeSaveData(data);
    data.playerX = 2;
    const auto second = encodeSaveData(data);
    REQUIRE(savefiles::writeAtomic(path, first, validSave));
    REQUIRE(savefiles::writeAtomic(path, second, validSave));
    std::string contents;
    bool backup = false;
    REQUIRE(savefiles::readValid(path, contents, validSave, backup));
    CHECK_FALSE(backup);
    CHECK(contents == second);

    std::ofstream(path, std::ios::binary | std::ios::trunc) << "{";
    REQUIRE(savefiles::readValid(path, contents, validSave, backup));
    CHECK(backup);
    CHECK(contents == first);
    REQUIRE(savefiles::writeAtomic(path, second, validSave));
    std::ofstream(path, std::ios::binary | std::ios::trunc) << "{";
    REQUIRE(savefiles::readValid(path, contents, validSave, backup));
    CHECK(contents == first);  // Повреждённый файл не затёр резервную копию.
    std::filesystem::remove(path);
    REQUIRE(savefiles::readValid(path, contents, validSave, backup));
    CHECK(backup);
    CHECK(contents == first);
}

TEST_CASE("Файлы сохранения: отказ записи сохраняет основной файл")
{
    TemporarySaveDirectory directory;
    const auto path = directory.path / "savegame.json";
    SaveData data;
    const auto first = encodeSaveData(data);
    data.playerY = 80;
    const auto second = encodeSaveData(data);
    REQUIRE(savefiles::writeAtomic(path, first, validSave));
    CHECK_FALSE(savefiles::writeAtomic(path, "{", validSave));

    // Каталог на месте временного файла воспроизводит отказ открытия.
    REQUIRE(std::filesystem::create_directory(withSuffix(path, ".bak.tmp")));
    CHECK_FALSE(savefiles::writeAtomic(path, second, validSave));
    std::string contents;
    bool backup = false;
    REQUIRE(savefiles::readValid(path, contents, validSave, backup));
    CHECK_FALSE(backup);
    CHECK(contents == first);
    std::filesystem::remove(withSuffix(path, ".bak.tmp"));
    REQUIRE(std::filesystem::create_directory(withSuffix(path, ".tmp")));
    CHECK_FALSE(savefiles::writeAtomic(path, second, validSave));
    REQUIRE(savefiles::readValid(path, contents, validSave, backup));
    CHECK(contents == first);
    std::filesystem::remove(withSuffix(path, ".tmp"));

    // Замена резервного файла также может завершиться ошибкой.
    std::filesystem::remove(withSuffix(path, ".bak"));
    REQUIRE(std::filesystem::create_directory(withSuffix(path, ".bak")));
    CHECK_FALSE(savefiles::writeAtomic(path, second, validSave));
    REQUIRE(savefiles::readValid(path, contents, validSave, backup));
    CHECK_FALSE(backup);
    CHECK(contents == first);
}
