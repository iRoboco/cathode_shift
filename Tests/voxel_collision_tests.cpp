#include "doctest.h"
#include "Gameplay/Player/VoxelCollisionResolver.h"
#include <cmath>

TEST_CASE("Коллизии: пол и потолок в искусственном мире")
{
    VoxelCollisionResolver resolver([](const ax::Vec3& p) { return p.y < 0 || p.y >= 4; });
    PlayerCapsule capsule;
    capsule.bottomPos = {0.5f, 0.3f, 0.5f};
    auto floor = resolver.resolve(0.1f, {0, -5, 0}, capsule);
    CHECK(floor.isGrounded);
    CHECK(capsule.bottomPos.y >= 0);
    capsule.bottomPos = {0.5f, 1.8f, 0.5f};
    auto ceiling = resolver.resolve(0.1f, {0, 5, 0}, capsule);
    CHECK(ceiling.hitCeiling);
    CHECK(capsule.bottomPos.y + capsule.height <= 4);
}

TEST_CASE("Коллизии: скольжение вдоль стены и отсутствие движения при нулевом времени")
{
    VoxelCollisionResolver resolver([](const ax::Vec3& p) { return p.x >= 1; });
    PlayerCapsule capsule;
    capsule.bottomPos = {0.5f, 1, 0.5f};
    auto result = resolver.resolve(0.2f, {5, 0, 5}, capsule);
    CHECK(capsule.bottomPos.x < 1);
    CHECK(capsule.bottomPos.z > 1);
    const auto previous = capsule.bottomPos;
    resolver.resolve(0, {5, 0, 5}, capsule);
    CHECK(capsule.bottomPos == previous);
}

TEST_CASE("Коллизии: запрос подъёма на ступеньку")
{
    VoxelCollisionResolver resolver([](const ax::Vec3& p) {
        return p.y < 0 || (p.x >= 1 && p.y < 1);
    });
    PlayerCapsule capsule;
    capsule.bottomPos = {0.5f, 0.05f, 0.5f};
    const auto result = resolver.resolve(0.1f, {5, -1, 0}, capsule);
    CHECK(result.isGrounded);
    CHECK(result.stepUp);
    CHECK(result.stepUpHeight > 0);
    CHECK(capsule.bottomPos.x < 1);
}
