#include "SaveFileStore.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace savefiles
{
namespace
{
std::filesystem::path suffix(std::filesystem::path path, const char* ending)
{
    path += ending;
    return path;
}

bool readFile(const std::filesystem::path& path, std::string& contents)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return false;
    std::string data{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (input.bad())
        return false;
    contents = std::move(data);
    return true;
}

bool writeFlushed(const std::filesystem::path& path, const std::string& contents)
{
#ifdef _WIN32
    FILE* file = _wfopen(path.c_str(), L"wb");
#else
    FILE* file = std::fopen(path.c_str(), "wb");
#endif
    if (!file)
        return false;
    bool ok = std::fwrite(contents.data(), 1, contents.size(), file) == contents.size();
    if (ok)
        ok = std::fflush(file) == 0;
    if (ok)
    {
#ifdef _WIN32
        ok = _commit(_fileno(file)) == 0;
#else
        ok = ::fsync(fileno(file)) == 0;
#endif
    }
    if (std::fclose(file) != 0)
        ok = false;
    return ok;
}

bool replaceFile(const std::filesystem::path& source, const std::filesystem::path& destination)
{
#ifdef _WIN32
    return MoveFileExW(source.c_str(), destination.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    if (std::rename(source.c_str(), destination.c_str()) != 0)
        return false;
    // После rename по возможности сбрасываем запись каталога.
    const auto parent = destination.has_parent_path() ? destination.parent_path() : std::filesystem::path(".");
    const int fd = ::open(parent.c_str(), O_RDONLY);
    if (fd >= 0)
    {
        ::fsync(fd);
        ::close(fd);
    }
    return true;
#endif
}

bool writeAndReplace(const std::filesystem::path& destination, const std::string& contents)
{
    const auto temporary = suffix(destination, ".tmp");
    if (!writeFlushed(temporary, contents))
        return false;
    if (replaceFile(temporary, destination))
        return true;
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    return false;
}
}

bool writeAtomic(const std::filesystem::path& path, const std::string& contents, Validator valid)
{
    if (!valid || !valid(contents))
        return false;
    std::error_code error;
    const bool present = std::filesystem::exists(path, error);
    if (error)
        return false;
    if (present)
    {
        std::string previous;
        if (!readFile(path, previous))
            return false;
        // Повреждённый основной файл не должен затереть исправную резервную копию.
        if (valid(previous) && !writeAndReplace(suffix(path, ".bak"), previous))
            return false;
    }
    return writeAndReplace(path, contents);
}

bool readValid(const std::filesystem::path& path, std::string& contents, Validator valid, bool& fromBackup)
{
    if (!valid)
        return false;
    std::string candidate;
    if (readFile(path, candidate) && valid(candidate))
    {
        contents = std::move(candidate);
        fromBackup = false;
        return true;
    }
    if (readFile(suffix(path, ".bak"), candidate) && valid(candidate))
    {
        contents = std::move(candidate);
        fromBackup = true;
        return true;
    }
    return false;
}

bool exists(const std::filesystem::path& path)
{
    std::error_code error;
    if (std::filesystem::is_regular_file(path, error))
        return true;
    error.clear();
    return std::filesystem::is_regular_file(suffix(path, ".bak"), error);
}
}
