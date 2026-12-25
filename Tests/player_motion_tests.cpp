#include "doctest.h"
#include "Gameplay/PlayerMotion.h"

TEST_CASE("Движение: падение, прыжок и остановка")
{
    const player_motion::Settings settings{10, 40, 30, 20, 15, -25, 11, 6};
    auto fall = player_motion::integrate({}, 0, 0, false, true, 0.1f, settings);
    CHECK(fall.y == doctest::Approx(-2.5));
    auto jump = player_motion::integrate(fall, 1, 1, true, true, 0.1f, settings);
    CHECK(jump.y == 11);
    CHECK(jump.x == doctest::Approx(7.0710678));
    CHECK(jump.z == doctest::Approx(jump.x));
    auto stop = player_motion::integrate(jump, 0, 0, true, false, 0.1f, settings);
    CHECK(stop.x == 0);
    CHECK(stop.z == 0);
}

TEST_CASE("Движение: реакция на пол, потолок и ступеньку")
{
    CHECK(player_motion::resolveVertical(-8, true, false, false, 0, 6) == 0);
    CHECK(player_motion::resolveVertical(8, false, true, false, 0, 6) == 0);
    CHECK(player_motion::resolveVertical(0, false, false, true, 0.5f, 6) == 6);
}
