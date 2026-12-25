#pragma once

#include "World/VoxelData.h"
#include <functional>

// Цель взаимодействия задаётся в координатах блока и нормалью выбранной грани.
struct BlockTarget
{
    int x, y, z;
    int nx, ny, nz;
    BlockId block;
};

struct BlockBounds
{
    float minX, minY, minZ;
    float maxX, maxY, maxZ;
};

// Правила изменения блоков. Запись передаётся адаптером мира.
class BlockInteractor
{
public:
    using SetBlock = std::function<bool(int, int, int, BlockId)>;

    static bool breakBlock(const BlockTarget& target, const SetBlock& setBlock);
    static bool placeBlock(const BlockTarget& target, BlockId id, const BlockBounds* player,
                           const SetBlock& setBlock);
};
