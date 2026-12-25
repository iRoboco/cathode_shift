#include "WorldEdits.h"

namespace
{
// Та же Y-major индексация, что у ChunkData.
uint32_t localIndex(int x, int y, int z)
{
    return static_cast<uint32_t>(y + x * CHUNK_SIZE_Y + z * CHUNK_SIZE_X * CHUNK_SIZE_Y);
}

bool validLocal(int x, int y, int z)
{
    return x >= 0 && x < CHUNK_SIZE_X && y >= 0 && y < CHUNK_SIZE_Y && z >= 0 && z < CHUNK_SIZE_Z;
}
}

void WorldEdits::record(const ChunkKey& key, int x, int y, int z, BlockId before, BlockId after)
{
    if (!validLocal(x, y, z) || before == after)
        return;

    const auto index = localIndex(x, y, z);
    auto& delta = _chunks[key];
    auto [it, inserted] = delta.try_emplace(index, Edit{before, after});
    if (!inserted)
        it->second.current = after;

    // Возврат к исходному блоку больше не требует записи в журнале.
    if (it->second.original == it->second.current)
    {
        delta.erase(it);
        if (delta.empty())
            _chunks.erase(key);
    }
}

void WorldEdits::apply(ChunkData& chunk) const
{
    auto it = _chunks.find(chunk.getKey());
    if (it == _chunks.end())
        return;

    for (const auto& [index, edit] : it->second)
    {
        const int y = static_cast<int>(index % CHUNK_SIZE_Y);
        const int x = static_cast<int>((index / CHUNK_SIZE_Y) % CHUNK_SIZE_X);
        const int z = static_cast<int>(index / (CHUNK_SIZE_Y * CHUNK_SIZE_X));
        chunk.setBlock(x, y, z, edit.current);
    }
}

void WorldEdits::clear()
{
    _chunks.clear();
}
