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

ChunkWorkStamp ChunkStore::meshStamp(const ChunkKey& key, const ChunkEntry& entry, uint64_t epoch) const
{
    ChunkWorkStamp stamp{epoch, entry.revision, {}};
    const auto neighbors = chunk_streaming::horizontalNeighbors(key);
    for (size_t i = 0; i < neighbors.size(); ++i)
    {
        const auto* neighbor = findActive(neighbors[i]);
        if (neighbor && neighbor->chunkData)
            stamp.neighbors[i] = neighbor->revision;
    }
    return stamp;
}

ChunkMeshSnapshot ChunkStore::snapshotMesh(const ChunkKey& key, ChunkEntry& entry, uint64_t epoch)
{
    ChunkMeshSnapshot snapshot;
    snapshot.stamp = meshStamp(key, entry, epoch);
    if (entry.chunkData)
    {
        entry.meshVersionPublished = true;
        snapshot.self = entry.chunkData;
    }

    auto shareNeighbor = [&](const ChunkKey& neighborKey) -> std::shared_ptr<const ChunkData> {
        auto it = _entries.find(neighborKey);
        if (it == _entries.end() || it->second.status != ChunkStatus::Active || !it->second.chunkData)
            return nullptr;
        it->second.meshVersionPublished = true;
        return it->second.chunkData;
    };
    const auto neighbors = chunk_streaming::horizontalNeighbors(key);
    snapshot.nbX0 = shareNeighbor(neighbors[0]);
    snapshot.nbX1 = shareNeighbor(neighbors[1]);
    snapshot.nbZ0 = shareNeighbor(neighbors[2]);
    snapshot.nbZ1 = shareNeighbor(neighbors[3]);
    return snapshot;
}
