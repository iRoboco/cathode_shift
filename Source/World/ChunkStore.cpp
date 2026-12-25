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

ChunkMeshSnapshot ChunkStore::snapshotMesh(const ChunkKey& key, const ChunkEntry& entry, uint64_t epoch) const
{
    ChunkMeshSnapshot snapshot;
    snapshot.stamp = meshStamp(key, entry, epoch);
    if (entry.chunkData)
        snapshot.self = std::make_unique<ChunkData>(*entry.chunkData);

    auto copyNeighbor = [&](const ChunkKey& neighborKey) -> std::unique_ptr<ChunkData> {
        const auto* neighbor = findActive(neighborKey);
        return neighbor && neighbor->chunkData ? std::make_unique<ChunkData>(*neighbor->chunkData) : nullptr;
    };
    const auto neighbors = chunk_streaming::horizontalNeighbors(key);
    snapshot.nbX0 = copyNeighbor(neighbors[0]);
    snapshot.nbX1 = copyNeighbor(neighbors[1]);
    snapshot.nbZ0 = copyNeighbor(neighbors[2]);
    snapshot.nbZ1 = copyNeighbor(neighbors[3]);
    return snapshot;
}
