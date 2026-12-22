// SPDX-License-Identifier: GPL-3.0-or-later
// The steps plans are made of, and which items a function key cycles to.
#include <wh/bot/plan.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

using namespace wh::bot;

TEST_CASE("each step builder fills the step it names", "[plan]") {
    CHECK(select(Weapon::BAZOOKA).what == Do::SELECT);
    CHECK(select(Weapon::BAZOOKA).weapon == Weapon::BAZOOKA);
    CHECK(face(-1).what == Do::FACE);
    CHECK(face(-1).a == -1);
    CHECK(aim(AIM_LEVEL).a == AIM_LEVEL);
    CHECK(tap(Key::SPACE).key == Key::SPACE);
    CHECK(hold(Key::LEFT, 30).a == 30);
    CHECK(hold(Key::LEFT, 30).what == Do::HOLD);
    const Step pointed = point({.x = 100, .y = 200});
    CHECK(pointed.what == Do::POINT);
    CHECK(pointed.a == 100);
    CHECK(pointed.b == 200);
    CHECK(click().what == Do::CLICK);
    CHECK(wait(12).a == 12);
    const Step waiting = wait_for(WormState::AIMING, 300);
    CHECK(waiting.what == Do::WAIT_STATE);
    CHECK(waiting.a == static_cast<std::int32_t>(WormState::AIMING));
    CHECK(waiting.b == 300);
    CHECK(wait_for_shot(400).what == Do::WAIT_SHOT);
    CHECK(wait_for_shot(400).a == 400);
}

TEST_CASE("a way below 0 is left, else right", "[plan]") {
    CHECK(way_name(-1) == "left");
    CHECK(way_name(1) == "right");
}

TEST_CASE("the function keys cycle to the kinds before the panel's own, in a group they have", "[plan]") {
    CHECK(grouped(Weapon::BAZOOKA, 1));
    CHECK_FALSE(grouped(Weapon::BAZOOKA, -1));
    CHECK_FALSE(grouped(Weapon::BAZOOKA, static_cast<std::int32_t>(GROUP_KEYS.size())));
    CHECK_FALSE(grouped(Weapon::DAMAGEX2, 1));
    // Bait & Tackle's kinds, past WA's, cycle with the weapons they grew from.
    CHECK(grouped(Weapon::BUFFALO_OF_LIES, 11));
    CHECK(grouped(Weapon::STICKY_GRENADE, 2));
    CHECK_FALSE(grouped(Weapon::SENTRY_GUN, -1));
}
