#include "Gameplay/BlockInteractor.h"
#include <cstdlib>

namespace
{
bool hasFace(const BlockTarget& t)
{
    return (t.nx == 1 || t.nx == -1) && t.ny == 0 && t.nz == 0 ||
           (t.ny == 1 || t.ny == -1) && t.nx == 0 && t.nz == 0 ||
           (t.nz == 1 || t.nz == -1) && t.nx == 0 && t.ny == 0;
}

bool overlapsBlock(const BlockBounds& b, int x, int y, int z)
{
    return x < b.maxX && x + 1 > b.minX && y < b.maxY && y + 1 > b.minY &&
           z < b.maxZ && z + 1 > b.minZ;
}
}

bool BlockInteractor::breakBlock(const BlockTarget& target, const SetBlock& setBlock)
{
    if (!setBlock || !hasFace(target) || target.block == BLOCK_AIR || target.block == BLOCK_WATER)
        return false;
    return setBlock(target.x, target.y, target.z, BLOCK_AIR);
}

bool BlockInteractor::placeBlock(const BlockTarget& target, BlockId id, const BlockBounds* player,
                                const SetBlock& setBlock)
{
    if (!setBlock || !hasFace(target) || id == BLOCK_AIR)
        return false;
    const int x = target.x + target.nx;
    const int y = target.y + target.ny;
    const int z = target.z + target.nz;
    // Проверяем объём игрока до изменения мира.
    if (player && overlapsBlock(*player, x, y, z))
        return false;
    return setBlock(x, y, z, id);
}
