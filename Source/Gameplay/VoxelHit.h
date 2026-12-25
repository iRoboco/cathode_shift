#pragma once

#include "axmol.h"
#include "World/VoxelData.h"

struct VoxelHit
{
    int bx, by, bz;
    ax::Vec3 hitPos;
    ax::Vec3 normal;
    float t;
    BlockId blockId;

    int adjX() const noexcept { return bx + static_cast<int>(normal.x); }
    int adjY() const noexcept { return by + static_cast<int>(normal.y); }
    int adjZ() const noexcept { return bz + static_cast<int>(normal.z); }

    ax::Vec3 adjacentCenter() const noexcept
    {
        return {static_cast<float>(adjX()) + 0.5f, static_cast<float>(adjY()) + 0.5f,
                static_cast<float>(adjZ()) + 0.5f};
    }

    // Оператор сравнения для кэширования
    bool operator==(const VoxelHit& o) const noexcept
    {
        return bx == o.bx && by == o.by && bz == o.bz && normal == o.normal;
    }
    bool operator!=(const VoxelHit& o) const noexcept { return !(*this == o); }
};
