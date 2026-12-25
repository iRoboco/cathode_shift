#pragma once

#include <algorithm>
#include <cmath>

namespace player_motion
{
// Скорость в мировых координатах. Расчёт не зависит от камеры и мира.
struct Velocity
{
    float x = 0, y = 0, z = 0;
};

struct Settings
{
    float speed, groundAccel, groundDecel, airAccel, airDecel, gravity, jumpForce, stepUpSpeed;
};

inline Velocity integrate(Velocity velocity, float dirX, float dirZ, bool grounded, bool jump,
                          float dt, const Settings& settings)
{
    if (dt <= 0.0f)
        return velocity;
    const bool active = dirX * dirX + dirZ * dirZ > 0.0001f;
    if (active)
    {
        const float length = std::sqrt(dirX * dirX + dirZ * dirZ);
        dirX /= length;
        dirZ /= length;
    }
    else
        dirX = dirZ = 0.0f;

    const float rate = active ? (grounded ? settings.groundAccel : settings.airAccel)
                              : (grounded ? settings.groundDecel : settings.airDecel);
    const float factor = std::min(rate * dt, 1.0f);
    velocity.x = std::lerp(velocity.x, dirX * settings.speed, factor);
    velocity.z = std::lerp(velocity.z, dirZ * settings.speed, factor);
    if (!active)
    {
        if (std::abs(velocity.x) < 0.01f) velocity.x = 0;
        if (std::abs(velocity.z) < 0.01f) velocity.z = 0;
    }
    velocity.y += settings.gravity * dt;
    if (grounded && jump)
        velocity.y = settings.jumpForce;
    return velocity;
}

// Вертикальная реакция на результат разрешения коллизий.
inline float resolveVertical(float velocity, bool grounded, bool ceiling, bool stepUp,
                             float stepHeight, float stepSpeed)
{
    if ((grounded && velocity < 0) || (ceiling && velocity > 0))
        velocity = 0;
    if (stepUp)
        velocity = std::clamp(stepHeight * 20.0f, 1.0f, stepSpeed);
    return velocity;
}
}
