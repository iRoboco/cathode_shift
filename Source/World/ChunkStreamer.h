#pragma once

#include "ChunkStore.h"
#include "ChunkStreaming.h"
#include <unordered_set>
#include <vector>

// Учёт запросов стриминга принадлежит главному потоку.
class ChunkStreamer
{
public:
    using Candidates = std::vector<std::pair<int, ChunkKey>>;
    Candidates loadCandidates(const ChunkStore& store, const ChunkKey& player, int radius) const
    {
        Candidates result;
        chunk_streaming::forEachVisible(player, radius, [&](const ChunkKey& key, int distance) {
            auto it = store.entries().find(key);
            if ((it != store.entries().end() && it->second.status != ChunkStatus::None) || pending(key))
                return;
            result.emplace_back(distance, key);
        });
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        return result;
    }

    bool pending(const ChunkKey& key) const { return _pending.count(key) != 0; }
    void beginGeneration(const ChunkKey& key) { _pending.insert(key); }
    void finishGeneration(const ChunkKey& key) { _pending.erase(key); }
    void enqueueUnload(const ChunkKey& key) { _unload.push_back(key); }
    std::vector<ChunkKey>& unloadQueue() noexcept { return _unload; }
    void clearPending() { _pending.clear(); }
    void clear() { _pending.clear(); _unload.clear(); }

private:
    std::unordered_set<ChunkKey, ChunkKey::Hash> _pending;
    std::vector<ChunkKey> _unload;
};
