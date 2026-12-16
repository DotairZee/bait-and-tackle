// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's shot plans: the launch the worm's keys can make, the
// weighing of a plan's damage, and which of two plans wins.
#include <computer/plans.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <initializer_list>
#include <limits>

using namespace wh::sim;
using wh::sim::testing::TestWorld;

namespace {

constexpr std::int32_t PIXEL = 0x10000;

struct Plans {
    TestWorld world{{1, 1}};
    ComputerBlock block{};

    Plans() {
        world.state.setup.map_width = 100;
        block.skill = 40;
    }

    [[nodiscard]] bool better(const ComputerPlan& a, const ComputerPlan& b) {
        return plan_at_least_as_good(world.state, block, a, b);
    }
};

ComputerPlan plan_of(PlanKind kind, std::int32_t enemy, std::int32_t own) {
    ComputerPlan plan{};
    plan[PLAN_KIND] = static_cast<std::int32_t>(kind);
    plan[PLAN_ENEMY_DAMAGE] = enemy;
    plan[PLAN_OWN_DAMAGE] = own;
    return plan;
}

WeaponDef aimed(AimedType type) {
    WeaponDef weapon{};
    weapon.aim_style = AimStyle::AIMED;
    weapon.type = static_cast<std::int32_t>(type);
    return weapon;
}

}  // namespace

TEST_CASE("a launch takes the power and the aim the worm's keys can set", "[computer]") {
    Plans plans;
    const MatchState& match = plans.world.state;

    // Straight up at 24 pixels a frame: full power is 75 steps of 0x369,
    // the aim straight up; the bazooka's shot leaves 14 pixels above.
    const Launch up = quantize_launch(match, aimed(AimedType::BAZOOKA), 50 * PIXEL, 50 * PIXEL, 0, -24 * PIXEL);
    CHECK(up.power == 75 * 0x369);
    CHECK(up.angle == 0x10000);
    CHECK(up.facing == 1);
    CHECK(up.x == 50 * PIXEL);
    CHECK(up.y == 36 * PIXEL);
    CHECK(up.speed_x == 0);
    CHECK(up.speed_y == -(75 * 0x369) * 24);

    // Level to the left at 10 pixels a frame, thrown from where it is.
    const Launch left = quantize_launch(match, aimed(AimedType::THROWN), 50 * PIXEL, 50 * PIXEL, -10 * PIXEL, 0);
    CHECK(left.power == 31 * 0x369);
    CHECK(left.angle == 0x8000);
    CHECK(left.facing == -1);
    CHECK(left.x == 50 * PIXEL);
    CHECK(left.y == 50 * PIXEL);
    CHECK(left.speed_x == -(31 * 0x369) * 24);
    CHECK(left.speed_y == 0);

    // The homing weapons' shots leave 14 pixels out too.
    for (const AimedType homing : {AimedType::HOMING_PIGEON, AimedType::HOMING_MISSILE}) {
        CHECK(quantize_launch(match, aimed(homing), 50 * PIXEL, 50 * PIXEL, 0, -24 * PIXEL).y == 36 * PIXEL);
    }

    // Straight down: the lowest aim.
    const Launch down = quantize_launch(match, aimed(AimedType::MORTAR), 0, 0, 0, 24 * PIXEL);
    CHECK(down.angle == 0);
    CHECK(down.facing == -1);
    CHECK(down.y == 14 * PIXEL);
    CHECK(down.speed_y == 75 * 0x369 * 24);
}

TEST_CASE("a plan that spares its own side and hurts an enemy wins first", "[computer]") {
    Plans plans;
    const ComputerPlan none = plan_of(PlanKind::NONE, 50, 0);
    const ComputerPlan clean = plan_of(PlanKind::CLOSE, 10, 0);
    const ComputerPlan costly = plan_of(PlanKind::CLOSE, 90, 5);
    const ComputerPlan harmless = plan_of(PlanKind::CLOSE, 0, 0);
    CHECK_FALSE(plans.better(clean, none));
    CHECK(plans.better(costly, clean));
    CHECK_FALSE(plans.better(clean, costly));
    CHECK(plans.better(harmless, clean));
    CHECK_FALSE(plans.better(clean, harmless));

    // Close combat by damage less own damage; equal is as good.
    const ComputerPlan hurt_more = plan_of(PlanKind::CLOSE, 30, 0);
    CHECK(plans.better(clean, hurt_more));
    CHECK_FALSE(plans.better(hurt_more, clean));
    CHECK(plans.better(clean, clean));
}

TEST_CASE("placed and targeted plans score their damage and how far apart their points are", "[computer]") {
    Plans plans;
    ComputerPlan near = plan_of(PlanKind::PLACED, 40, 0);
    near[PLAN_SIZE] = 10;
    ComputerPlan far = near;
    // 5 pixels (in 16.16) over a size of 10: 0x8000, worth 0x8000 * 10.
    far[11] = 5 * PIXEL;
    CHECK(plans.better(near, far));
    CHECK_FALSE(plans.better(far, near));

    // A damage point is worth (1 << 16) / 20; the farther plan scores
    // 131072 + 327680, as much as 140 damage.
    ComputerPlan stronger = near;
    stronger[PLAN_ENEMY_DAMAGE] = 140;
    CHECK(plans.better(far, stronger));
    stronger[PLAN_ENEMY_DAMAGE] = 139;
    CHECK_FALSE(plans.better(far, stronger));

    // A blast with no size cannot be divided by: below logic version 0x85
    // the match faults, and the plan scores the most there is.
    ComputerPlan sizeless = plan_of(PlanKind::TARGETED, 40, 0);
    ComputerPlan sized = sizeless;
    sized[PLAN_SIZE] = 1;
    plans.world.state.settings.logic_version = 0x85;
    CHECK(plans.better(sized, sizeless));
    CHECK(plans.world.state.data.random.game_state != GameState::FAULT);
    plans.world.state.settings.logic_version = 0x84;
    CHECK_FALSE(plans.better(sizeless, sized));
    CHECK(plans.world.state.data.random.game_state == GameState::FAULT);
}

TEST_CASE("line plans score their damage, their reach and their length", "[computer]") {
    Plans plans;
    ComputerPlan short_shot = plan_of(PlanKind::LINE, 40, 0);
    ComputerPlan long_shot = short_shot;
    long_shot[9] = 50 * PIXEL;
    CHECK(plans.better(long_shot, short_shot));
    CHECK_FALSE(plans.better(short_shot, long_shot));
    ComputerPlan reaching = short_shot;
    reaching[15] = 50 * PIXEL;
    reaching[14] = 10 * PIXEL;
    CHECK_FALSE(plans.better(short_shot, reaching));

    // Half the map's length costs as much as all 40 damage is worth.
    long_shot[PLAN_ENEMY_DAMAGE] = 80;
    CHECK(plans.better(short_shot, long_shot));
    long_shot[PLAN_ENEMY_DAMAGE] = 79;
    CHECK_FALSE(plans.better(short_shot, long_shot));
}

TEST_CASE("thrown plans score their damage, their miss, their flight and their drift", "[computer]") {
    Plans plans;
    ComputerPlan straight = plan_of(PlanKind::THROWN, 40, 0);
    ComputerPlan missed = straight;
    missed[THROW_HIT_X] = 10 * PIXEL;
    CHECK_FALSE(plans.better(straight, missed));
    CHECK(plans.better(missed, straight));

    ComputerPlan long_flight = straight;
    long_flight[THROW_FLOWN] = 100;
    CHECK_FALSE(plans.better(straight, long_flight));
    ComputerPlan drifting = straight;
    drifting[THROW_DRIFT] = 1;
    CHECK_FALSE(plans.better(straight, drifting));

    // 10 pixels of a 100-pixel map is 6553, costing 6553000 for the miss
    // and again for the flight; 127 damage makes up for both.
    ComputerPlan far = straight;
    far[THROW_FROM_X] = -10 * PIXEL;
    far[THROW_AT_X] = 10 * PIXEL;
    far[PLAN_ENEMY_DAMAGE] = 127;
    CHECK(plans.better(straight, far));
    far[PLAN_ENEMY_DAMAGE] = 126;
    CHECK_FALSE(plans.better(straight, far));
}

TEST_CASE("plans of different kinds compare their weighed ratios of damage", "[computer]") {
    Plans plans;
    // (40 + 25) / (0 + 25) against five sixths of (50 + 25) / (0 + 25).
    const ComputerPlan close = plan_of(PlanKind::CLOSE, 50, 0);
    ComputerPlan placed = plan_of(PlanKind::PLACED, 40, 0);
    CHECK(plans.better(close, placed));
    placed[PLAN_ENEMY_DAMAGE] = 34;
    CHECK_FALSE(plans.better(close, placed));

    // So do two plans of a kind past the five.
    ComputerPlan other = plan_of(PlanKind::CLOSE, 50, 0);
    other[PLAN_KIND] = 6;
    ComputerPlan weaker = other;
    weaker[PLAN_ENEMY_DAMAGE] = 34;
    CHECK_FALSE(plans.better(other, weaker));
    CHECK(plans.better(weaker, other));

    // A thrown plan's enemy damage is weighed by its flight, at least 0x1999.
    ComputerPlan thrown = plan_of(PlanKind::THROWN, 100, 0);
    CHECK(weighed_damage(plans.world.state, thrown).enemy == 100);
    thrown[THROW_FLOWN] = 125;
    CHECK(weighed_damage(plans.world.state, thrown).enemy == 50);
    thrown[THROW_FLOWN] = 1000;
    CHECK(weighed_damage(plans.world.state, thrown).enemy == (100 * 0x1999) >> 16);
    thrown[THROW_FLOWN] = 0;
    thrown[THROW_DRIFT] = 0x10000;
    CHECK(weighed_damage(plans.world.state, thrown).enemy == 50);

    // Lines and strikes by their reach over the map's width.
    ComputerPlan line = plan_of(PlanKind::LINE, 100, 7);
    line[11] = 25 * PIXEL;
    CHECK(weighed_damage(plans.world.state, line).enemy == 75);
    CHECK(weighed_damage(plans.world.state, line).own == 7);
    line[10] = 200 * PIXEL;
    CHECK(weighed_damage(plans.world.state, line).enemy == 0);
    ComputerPlan strike = plan_of(PlanKind::TARGETED, 100, 0);
    strike[13] = 50 * PIXEL;
    CHECK(weighed_damage(plans.world.state, strike).enemy == 50);
    CHECK(weighed_damage(plans.world.state, close).enemy == 50);
}
