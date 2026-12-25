#pragma once

#include <cstddef>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace voxel
{
/// @brief Координаты вектора без зависимости от графического движка.
struct RayVector { float x, y, z; };

/// @brief Результат пересечения луча с блоком сетки.
struct RayHit
{
    int x, y, z;
    RayVector position;
    RayVector normal;
    float t;
};

/// @brief Обходит сетку методом DDA. Направление задаёт масштаб параметра t.
/// При старте внутри блока нормаль нулевая. При равных границах приоритет Z, Y, X.
template <typename IsSolid>
std::optional<RayHit> castRay(const RayVector& origin, const RayVector& direction, float maxT, IsSolid&& isSolid)
{
    const std::array<double, 3> o{origin.x, origin.y, origin.z};
    const std::array<double, 3> d{direction.x, direction.y, direction.z};
    if (!std::isfinite(maxT) || maxT < 0)
        return std::nullopt;

    std::array<int, 3> cell{}, step{};
    std::array<double, 3> next{}, delta{};
    const double inf = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < 3; ++i)
    {
        if (!std::isfinite(o[i]) || !std::isfinite(d[i]))
            return std::nullopt;
        const double floorPos = std::floor(o[i]);
        if (floorPos < std::numeric_limits<int>::min() || floorPos > std::numeric_limits<int>::max())
            return std::nullopt;
        cell[i] = static_cast<int>(floorPos);
        step[i] = (d[i] > 0) - (d[i] < 0);
        delta[i] = step[i] ? std::abs(1.0 / d[i]) : inf;
        // На целой границе отрицательный луч входит в соседний блок при t=0.
        const double boundary = step[i] > 0 ? floorPos + 1.0 : floorPos;
        next[i] = step[i] ? std::abs(boundary - o[i]) * delta[i] : inf;
    }
    if (isSolid(cell[0], cell[1], cell[2]))
        return RayHit{cell[0], cell[1], cell[2], origin, {0, 0, 0}, 0};

    while (true)
    {
        const std::size_t axis = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
        const double t = next[axis];
        if (!std::isfinite(t) || t > maxT)
            return std::nullopt;
        if ((step[axis] > 0 && cell[axis] == std::numeric_limits<int>::max()) ||
            (step[axis] < 0 && cell[axis] == std::numeric_limits<int>::min()))
            return std::nullopt;
        cell[axis] += step[axis];
        next[axis] += delta[axis];
        if (!isSolid(cell[0], cell[1], cell[2]))
            continue;

        RayVector normal{0, 0, 0};
        if (axis == 0) normal.x = static_cast<float>(-step[axis]);
        if (axis == 1) normal.y = static_cast<float>(-step[axis]);
        if (axis == 2) normal.z = static_cast<float>(-step[axis]);
        return RayHit{cell[0], cell[1], cell[2],
                      {static_cast<float>(o[0] + d[0] * t), static_cast<float>(o[1] + d[1] * t),
                       static_cast<float>(o[2] + d[2] * t)},
                      normal, static_cast<float>(t)};
    }
}
}  // namespace voxel
