#include "doctest.h"
#include "Gameplay/VoxelRaycast.h"

using voxel::RayVector;

TEST_CASE("DDA: попадания по шести граням")
{
    const RayVector directions[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    const int targets[][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    for (int i = 0; i < 6; ++i)
    {
        const auto& d = directions[i];
        auto hit = voxel::castRay({0.5f,0.5f,0.5f}, d, 2.0f, [&](int x, int y, int z) {
            return x == targets[i][0] && y == targets[i][1] && z == targets[i][2];
        });
        REQUIRE(hit.has_value());
        CHECK(hit->t == doctest::Approx(0.5f));
        CHECK(hit->normal.x == -d.x);
        CHECK(hit->normal.y == -d.y);
        CHECK(hit->normal.z == -d.z);
    }
}

TEST_CASE("DDA: границы, диагональ и отсутствие направления")
{
    auto negative = voxel::castRay({0,0.5f,0.5f}, {-1,0,0}, 2, [](int x, int, int) { return x == -1; });
    REQUIRE(negative.has_value());
    CHECK(negative->t == 0);
    CHECK(negative->normal.x == 1);

    auto diagonal = voxel::castRay({0.5f,0.5f,0.5f}, {1,1,1}, 2, [](int x, int y, int z) {
        return x == 0 && y == 0 && z == 1;
    });
    REQUIRE(diagonal.has_value());
    CHECK(diagonal->normal.z == -1);
    CHECK(diagonal->t == doctest::Approx(0.5f));

    CHECK_FALSE(voxel::castRay({0,0,0}, {0,0,0}, 5, [](int, int, int) { return false; }).has_value());
    auto inside = voxel::castRay({0.5f,0.5f,0.5f}, {0,0,0}, 5, [](int, int, int) { return true; });
    REQUIRE(inside.has_value());
    CHECK(inside->t == 0);
    CHECK(inside->normal.x == 0);
    CHECK(inside->normal.y == 0);
    CHECK(inside->normal.z == 0);
    CHECK_FALSE(voxel::castRay({0.5f,0.5f,0.5f}, {1,0,0}, 0.4f, [](int x, int, int) { return x == 1; }).has_value());
}
