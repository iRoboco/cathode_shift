#pragma once

#include <array>
#include <cstdint>

// Ревизии выдаются главным потоком. Ноль обозначает отсутствующий чанк.
struct ChunkWorkStamp
{
    uint64_t epoch = 0;
    uint64_t revision = 0;
    std::array<uint64_t, 4> neighbors{};  // X-, X+, Z-, Z+

    bool matches(const ChunkWorkStamp& current) const noexcept
    {
        return epoch == current.epoch && revision == current.revision && neighbors == current.neighbors;
    }
};

// Запрос генерации отличается от предыдущего даже при повторной загрузке того же ключа.
struct ChunkGenerationStamp
{
    uint64_t epoch = 0;
    uint64_t request = 0;

    bool matches(const ChunkGenerationStamp& current) const noexcept
    {
        return epoch == current.epoch && request == current.request;
    }
};
