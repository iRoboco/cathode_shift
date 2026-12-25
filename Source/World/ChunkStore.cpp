#include "ChunkStore.h"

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
