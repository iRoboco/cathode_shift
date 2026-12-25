#include "ChunkStore.h"
#include "ChunkStreaming.h"

void ChunkStore::clear()
{
    _entries.clear();
    _edits.clear();
}

void ChunkStore::applyEdits(ChunkData& data) const
{
    _edits.apply(data);
}

void ChunkStore::recordEdit(const ChunkKey& key, int x, int y, int z, BlockId before, BlockId after)
{
    _edits.record(key, x, y, z, before, after);
}

std::vector<WorldEditRecord> ChunkStore::snapshotEdits() const
{
    return _edits.snapshot();
}

bool ChunkStore::restoreEdits(const std::vector<WorldEditRecord>& records)
{
    return _entries.empty() && _edits.restore(records);
}

const ChunkEntry* ChunkStore::findActive(const ChunkKey& key) const noexcept
{
    auto it = _entries.find(key);
    return it != _entries.end() && it->second.status == ChunkStatus::Active ? &it->second : nullptr;
}

void ChunkStore::markNeighborsDirty(const ChunkKey& key)
{
    for (const auto& neighbor : chunk_streaming::horizontalNeighbors(key))
    {
        auto it = _entries.find(neighbor);
        if (it != _entries.end() && it->second.status == ChunkStatus::Active)
            it->second.dirty = true;
    }
}

void ChunkStore::markBoundaryNeighborsDirty(const ChunkKey& key, int x, int y, int z)
{
    const int coords[] = {x, y, z};
    const int sizes[] = {CHUNK_SIZE_X, CHUNK_SIZE_Y, CHUNK_SIZE_Z};
    for (int axis = 0; axis < 3; ++axis)
    {
        for (int dir : {1, -1})
        {
            if (coords[axis] != (dir > 0 ? sizes[axis] - 1 : 0))
                continue;
            ChunkKey neighbor = key;
            if (axis == 0) neighbor.x += dir;
            else if (axis == 1) neighbor.y += dir;
            else neighbor.z += dir;
            auto it = _entries.find(neighbor);
            if (it != _entries.end() && it->second.status == ChunkStatus::Active)
                it->second.dirty = true;
        }
    }
}
