#pragma once

#include "VoxelData.h"
#include <unordered_map>
#include <vector>

/// @brief Одна правка для сохранения. Координаты блока локальны для чанка.
struct WorldEditRecord
{
    ChunkKey key;
    int x, y, z;
    BlockId original, current;
};

// Журнал живёт вместе с миром и переживает выгрузку чанков.
// Доступ из главного потока. Исходный блок нужен для удаления отменённых правок.
class WorldEdits
{
public:
    /// @brief Записывает изменение локального блока. Некорректные координаты игнорируются.
    void record(const ChunkKey& key, int x, int y, int z, BlockId before, BlockId after);
    /// @brief Применяет правки к заново сгенерированным данным чанка.
    void apply(ChunkData& chunk) const;
    /// @brief Очищает журнал при закрытии мира.
    void clear();
    std::vector<WorldEditRecord> snapshot() const;
    /// @brief Заменяет журнал после проверки всех записей. При ошибке сохраняет старый журнал.
    bool restore(const std::vector<WorldEditRecord>& records);
    size_t chunkCount() const noexcept { return _chunks.size(); }

private:
    struct Edit
    {
        BlockId original;
        BlockId current;
    };
    using ChunkDelta = std::unordered_map<uint32_t, Edit>;
    std::unordered_map<ChunkKey, ChunkDelta, ChunkKey::Hash> _chunks;
};
