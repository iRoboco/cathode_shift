#pragma once

#include "VoxelData.h"
#include <algorithm>
#include <array>
#include <cstdlib>

namespace chunk_streaming
{
// Приоритет и радиусы используют метрику Чебышёва, как очередь чанков.
inline int distance(const ChunkKey& a, const ChunkKey& b) noexcept
{
    return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)});
}

inline bool shouldUnload(const ChunkKey& key, const ChunkKey& player, int radius, int margin) noexcept
{
    return distance(key, player) > radius + margin;
}

// Четыре соседа по горизонтали участвуют в построении стыковых граней.
inline std::array<ChunkKey, 4> horizontalNeighbors(const ChunkKey& key) noexcept
{
    return {{{key.x - 1, key.y, key.z}, {key.x + 1, key.y, key.z},
             {key.x, key.y, key.z - 1}, {key.x, key.y, key.z + 1}}};
}

// Мир сейчас загружается одним слоем чанков по Y.
template <class Visitor>
void forEachVisible(const ChunkKey& player, int radius, Visitor&& visit)
{
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dz = -radius; dz <= radius; ++dz)
        {
            const ChunkKey key{player.x + dx, 0, player.z + dz};
            const int priority = distance(key, player);
            if (priority <= radius)
                visit(key, priority);
        }
}
}
