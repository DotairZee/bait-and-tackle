// SPDX-License-Identifier: GPL-3.0-or-later
// How well a worm stands: the test match with its land cleared, then a roof,
// a wall and the water put where the test wants them.
#include <bot_match.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/bot/way_field.hh>
#include <wh/sim/state/worm.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <variant>
#include <vector>

namespace wh::bot {

namespace {

constexpr std::int32_t BITS_A_BYTE = 8;

// The match as it stands, with no land left anywhere and the water far
// below.
std::unique_ptr<sim::MatchState> cleared(const sim::MatchState& state) {
    auto copy = std::make_unique<sim::MatchState>(state);
    std::ranges::fill(copy->landscape.mask.rows, std::uint8_t{0});
    copy->data.frame.water_level = copy->landscape.mask.height + 1000;
    return copy;
}

void set_land(sim::MatchState& state, Place place) {
    sim::CollisionMask& mask = state.landscape.mask;
    const std::size_t at =
        (static_cast<std::size_t>(place.y) * mask.stride) + static_cast<std::size_t>(place.x / BITS_A_BYTE);
    mask.rows.at(at) = static_cast<std::uint8_t>(mask.rows.at(at) | (1U << (place.x % BITS_A_BYTE)));
}

// What the enemy team's worms within range see, on open ground: their share
// of the turns the team has before the worm of `turn` plays again.
std::int64_t in_sight(const sim::MatchState& state, Turn turn, Place at) {
    const auto seers = std::ranges::count_if(enemies(state, turn.team),
                                             [at](Place enemy) { return distance(at, enemy) < EXPOSED_RANGE; });
    const std::vector<std::int32_t> alive = alive_worms(state);
    const std::int64_t own = alive.at(turn.team - 1);
    const std::int64_t others = alive.at(turn.team == 1 ? 1 : 0);
    return -std::min(EXPOSED_VALUE * seers * own / others, EXPOSED_VALUE);
}

// What its shot is worth to a worm that sees an enemy one.
std::int64_t shot_worth(const sim::MatchState& state, Turn turn) {
    return SETUP_VALUE / alive_worms(state).at(turn.team - 1);
}

std::int64_t far_cost(const sim::MatchState& state, Turn turn, Place at) {
    const std::int32_t away = nearest(at, enemies(state, turn.team));
    return away > FAR_FROM_FIGHT ? -((away - FAR_FROM_FIGHT) / APPROACH_PIXELS) : 0;
}

}  // namespace

TEST_CASE("land is read off the mask, and outside the map there is none", "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    CHECK_FALSE(land_at(*state, {.x = 10, .y = 10}));
    set_land(*state, {.x = 10, .y = 10});
    CHECK(land_at(*state, {.x = 10, .y = 10}));
    CHECK_FALSE(land_at(*state, {.x = 11, .y = 10}));
    CHECK_FALSE(land_at(*state, {.x = -1, .y = 10}));
    CHECK_FALSE(land_at(*state, {.x = 10, .y = state->landscape.mask.height}));

    // A worm of the real map stands on land, not in it.
    const wh::sim::Worm* const worm = worm_of(match.live->state(), match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const Place at = place_of(*worm);
    CHECK_FALSE(land_at(match.live->state(), at));
    bool ground = false;
    for (std::int32_t down = 1; down < 30; ++down) {
        ground = ground || land_at(match.live->state(), {.x = at.x, .y = at.y + down});
    }

    CHECK(ground);
}

TEST_CASE("a line is clear unless land lies on it away from its ends", "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    const Place from{.x = 100, .y = 100};
    const Place to{.x = 300, .y = 100};
    CHECK(clear_between(*state, from, to));
    CHECK(clear_between(*state, from, from));
    // Land touching an end does not count: a worm stands on land.
    set_land(*state, {.x = 105, .y = 100});
    CHECK(clear_between(*state, from, to));
    set_land(*state, {.x = 200, .y = 100});
    CHECK_FALSE(clear_between(*state, from, to));
    CHECK_FALSE(clear_between(*state, to, from));
}

TEST_CASE("a worm in the open is seen by each enemy worm in range and has a shot; a roof, a wall and the water count",
          "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    const wh::sim::Worm* const worm = worm_of(*state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const Place at = place_of(*worm);
    const std::int64_t open =
        in_sight(*state, match.turn, at) + far_cost(*state, match.turn, at) + shot_worth(*state, match.turn);
    CHECK(position_value(*state, match.turn) == open);
    CHECK(exposure_value(*state, match.turn) == in_sight(*state, match.turn, at));
    CHECK(setup_value(*state, match.turn) == shot_worth(*state, match.turn));
    // Its cover counts the enemy's sight of it, and not its own of them.
    CHECK(cover_value(*state, match.turn) == open - shot_worth(*state, match.turn));

    // A roof just above its head.
    for (std::int32_t dx = -3; dx <= 3; ++dx) {
        set_land(*state, {.x = at.x + dx, .y = at.y - 40});
    }

    CHECK(position_value(*state, match.turn) == open + ROOF_VALUE);

    // The water 20 pixels below it: 60 pixels inside the margin.
    state->data.frame.water_level = at.y + 20;
    CHECK(position_value(*state, match.turn) == open + ROOF_VALUE - ((WATER_MARGIN - 20) * WATER_POINT));
    state->data.frame.water_level = state->landscape.mask.height + 1000;

    // A wall between it and every enemy worm in range hides it from them.
    std::vector<Place> seen;
    for (const Place enemy : enemies(*state, match.turn.team)) {
        if (distance(at, enemy) < EXPOSED_RANGE) {
            seen.push_back(enemy);
        }
    }

    REQUIRE_FALSE(seen.empty());
    for (const Place enemy : seen) {
        const Place middle{.x = (at.x + enemy.x) / 2, .y = (at.y + enemy.y) / 2};
        for (std::int32_t dy = -40; dy <= 40; ++dy) {
            for (std::int32_t dx = -2; dx <= 2; ++dx) {
                set_land(*state, {.x = middle.x + dx, .y = middle.y + dy});
            }
        }
    }

    // Walled in, it has no shot either.
    CHECK(position_value(*state, match.turn) == ROOF_VALUE + approach_value(*state, match.turn));
    CHECK(exposure_value(*state, match.turn) == 0);
    CHECK(setup_value(*state, match.turn) == 0);
    CHECK(cover_value(*state, match.turn) == ROOF_VALUE + far_cost(*state, match.turn, at));
}

TEST_CASE("far from the fight, each few pixels cost a point, and none within reach", "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    wh::sim::Worm* worm = nullptr;
    for (auto& node : state->objects) {
        if (auto* found = std::get_if<wh::sim::Worm>(&node.kind); found != nullptr && !node.removed &&
                                                                  found->block.team == match.turn.team &&
                                                                  found->block.slot == match.turn.worm) {
            worm = found;
        }
    }

    REQUIRE(worm != nullptr);
    const std::vector<Place> others = enemies(*state, match.turn.team);
    REQUIRE_FALSE(others.empty());

    // Beside an enemy worm, within reach.
    worm->entity.block.x = wh::math::Fixed::from_int(others.front().x + 50);
    worm->entity.block.y = wh::math::Fixed::from_int(others.front().y);
    CHECK(approach_value(*state, match.turn) == 0);

    // Off at the map's far end from it.
    const std::int32_t far_x =
        others.front().x < state->landscape.mask.width / 2 ? state->landscape.mask.width - 10 : 10;
    worm->entity.block.x = wh::math::Fixed::from_int(far_x);
    const Place at = place_of(*worm);
    const std::int64_t far = approach_value(*state, match.turn);
    CHECK(far == far_cost(*state, match.turn, at));
    CHECK(far <= 0);
    CHECK(position_value(*state, match.turn) == in_sight(*state, match.turn, at) + far);
    CHECK(approach_value(*state, {.team = match.turn.team, .worm = 99}) == 0);
}

TEST_CASE("a worm boxed off from every enemy worm pays for the land between at any distance, less with each hole in it",
          "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    const wh::sim::Worm* const worm = worm_of(*state, match.turn.team, match.turn.worm);
    REQUIRE(worm != nullptr);
    const Place at = place_of(*worm);
    const std::int64_t in_the_open = approach_value(*state, match.turn);
    sim::CollisionMask& mask = state->landscape.mask;
    std::ranges::fill(mask.rows, std::uint8_t{0xFF});
    const std::int64_t boxed = approach_value(*state, match.turn);
    CHECK(boxed < in_the_open);
    CHECK(boxed <= -((nearest(at, enemies(*state, match.turn.team)) - 50) * LAND_PIXEL) / APPROACH_PIXELS);

    // A hole blown about the worm, 50 pixels around.
    constexpr std::int32_t HOLE = 50;
    for (std::int32_t y = std::max(at.y - HOLE, 0); y < std::min(at.y + HOLE, mask.height); ++y) {
        for (std::int32_t x = std::max(at.x - HOLE, 0); x < std::min(at.x + HOLE, mask.width); ++x) {
            std::uint8_t& byte =
                mask.rows.at((static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x / BITS_A_BYTE));
            byte = static_cast<std::uint8_t>(byte & ~(1U << (x % BITS_A_BYTE)));
        }
    }

    CHECK(approach_value(*state, match.turn) > boxed);
    CHECK(cover_value(*state, match.turn) == shelter_value(*state, match.turn) + distance_value(*state, match.turn));
}

TEST_CASE("an enemy worm near the water is worth more the nearer it stands", "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    CHECK(danger_value(*state, match.turn.team) == 0);
    const std::vector<Place> others = enemies(*state, match.turn.team);
    REQUIRE_FALSE(others.empty());
    const Place lowest = *std::ranges::max_element(others, {}, &Place::y);

    // The water 50 pixels below the lowest enemy worm: 100 pixels inside the
    // range for it, and as much for any other as near.
    state->data.frame.water_level = lowest.y + 50;
    std::int64_t expected = 0;
    for (const Place enemy : others) {
        expected += DANGER_POINT * std::clamp(DANGER_RANGE - (lowest.y + 50 - enemy.y), 0, DANGER_RANGE);
    }

    CHECK(expected >= DANGER_POINT * 100);
    CHECK(danger_value(*state, match.turn.team) == expected);
}

TEST_CASE("being seen costs a worm by the enemy's turns before its next, its own shot is worth more to a last worm",
          "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    const std::uint32_t enemy = match.turn.team == 1 ? 2 : 1;
    REQUIRE(alive_worms(*state) == std::vector<std::int32_t>{2, 2});
    const auto worm_in = [&state](std::uint32_t team, std::uint32_t slot) -> wh::sim::Worm& {
        for (auto& node : state->objects) {
            if (auto* found = std::get_if<wh::sim::Worm>(&node.kind);
                found != nullptr && !node.removed && found->block.team == team && found->block.slot == slot) {
                return *found;
            }
        }

        throw std::out_of_range("no such worm");
    };
    // The enemy's first worm 100 pixels away, its second out of range.
    const wh::sim::Worm& own = worm_in(match.turn.team, match.turn.worm);
    const auto put = [&](std::uint32_t slot, std::int32_t away) {
        wh::sim::Worm& worm = worm_in(enemy, slot);
        worm.entity.block.x = wh::math::Fixed::from_int(place_of(own).x + away);
        worm.entity.block.y = own.entity.block.y;
    };
    put(1, 100);
    put(2, EXPOSED_RANGE + 100);
    CHECK(seen_by(*state, match.turn).at(enemy - 1) == 1);
    CHECK(seen_by(*state, match.turn).at(match.turn.team - 1) == 0);
    // Two turns of the enemy's come before the worm's next, one of them by the
    // worm that sees it.
    CHECK(exposure_value(*state, match.turn) == -EXPOSED_VALUE);
    CHECK(setup_value(*state, match.turn) == SETUP_VALUE / 2);

    // Its last worm plays after one turn of the enemy's, by either worm.
    const std::uint32_t mate = match.turn.worm == 1 ? 2 : 1;
    state->data.teams.teams[match.turn.team - 1].worms[mate - 1].health = 0;
    CHECK(exposure_value(*state, match.turn) == -EXPOSED_VALUE / 2);
    CHECK(setup_value(*state, match.turn) == SETUP_VALUE);
    // Both see it: it is shot at once all the same.
    put(2, 200);
    CHECK(seen_by(*state, match.turn).at(enemy - 1) == 2);
    CHECK(exposure_value(*state, match.turn) == -EXPOSED_VALUE);
}

TEST_CASE("a worm dead or gone stands nowhere", "[position]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    CHECK(position_value(*state, {.team = match.turn.team, .worm = 99}) == 0);
    CHECK(cover_value(*state, {.team = match.turn.team, .worm = 99}) == 0);
    CHECK(exposure_value(*state, {.team = match.turn.team, .worm = 99}) == 0);
    CHECK(setup_value(*state, {.team = match.turn.team, .worm = 99}) == 0);
    for (auto& worm : state->data.teams.teams[match.turn.team - 1].worms) {
        worm.health = 0;
    }

    CHECK(position_value(*state, match.turn) == 0);
    CHECK(setup_value(*state, match.turn) == 0);
}

TEST_CASE("a worm in an open black hole's reach is as good as gone, and one a gun of another team sees takes a burst",
          "[position][bt weapons]") {
    const testing::BotMatch match;
    const auto state = cleared(match.live->state());
    const std::uint32_t team = match.turn.team;
    const std::uint32_t enemy_team = team == 1 ? 2 : 1;
    const sim::Worm* const own_worm = worm_of(*state, team, 1);
    REQUIRE(own_worm != nullptr);
    // The team's one worm left standing.
    for (std::size_t slot = 1; slot < state->data.teams.teams[team - 1].worms.size(); ++slot) {
        state->data.teams.teams[team - 1].worms.at(slot).health = 0;
    }

    const Place own = place_of(*own_worm);
    const std::vector<Place> others = enemies(*state, team);
    REQUIRE_FALSE(others.empty());
    const Place enemy = others.front();
    // Reaching only the worm it is put on.
    constexpr std::int32_t NEAR = 2;
    const auto hole = [](Place at) {
        return sim::BtHazard{.kind = sim::BtHazardKind::BLACK_HOLE, .x = at.x, .y = at.y, .reach = NEAR};
    };
    const auto gun = [](Place at, std::uint32_t owner) {
        return sim::BtHazard{.kind = sim::BtHazardKind::SENTRY_GUN, .x = at.x, .y = at.y, .reach = NEAR, .team = owner};
    };

    CHECK(hazard_value(*state, {}, team) == 0);
    CHECK(hazard_value(*state, std::vector{hole(own)}, team) == -HOLE_OWN_VALUE);
    CHECK(hazard_value(*state, std::vector{hole(enemy)}, team) == HOLE_ENEMY_VALUE);
    CHECK(hazard_value(*state, std::vector{gun(enemy, team)}, team) == SENTRY_ENEMY_VALUE);
    CHECK(hazard_value(*state, std::vector{gun(own, enemy_team)}, team) == -SENTRY_OWN_VALUE);
    // A gun the land started with guards against every worm, and helps no
    // team; a team's own gun leaves it be.
    CHECK(hazard_value(*state, std::vector{gun(own, 0)}, team) == -SENTRY_OWN_VALUE);
    CHECK(hazard_value(*state, std::vector{gun(enemy, 0)}, team) == 0);
    CHECK(hazard_value(*state, std::vector{gun(own, team)}, team) == 0);
    // Out of reach, or out of the gun's sight, nothing.
    const Place away{.x = own.x + 40, .y = own.y};
    CHECK(hazard_value(*state, std::vector{hole(away)}, team) == 0);
    sim::BtHazard behind = gun(away, enemy_team);
    behind.reach = 60;
    for (std::int32_t y = own.y - 20; y <= own.y + 20; ++y) {
        set_land(*state, {.x = own.x + 20, .y = y});
    }
    CHECK(hazard_value(*state, std::vector{behind}, team) == 0);

    // A worm dead counts for nothing.
    for (auto& worm : state->data.teams.teams[team - 1].worms) {
        worm.health = 0;
    }

    CHECK(hazard_value(*state, std::vector{hole(own)}, team) == 0);
}

}  // namespace wh::bot
