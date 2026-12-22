// SPDX-License-Identifier: GPL-3.0-or-later
// A crate set on the ground of the match the bot's tests play, as the match
// sets one down.
#pragma once

#include <match/handlers.hh>
#include <objects/crate.hh>

#include <wh/bot/plan.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/state/crate_kind.hh>
#include <wh/sim/state/match_state.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

namespace wh::bot::testing {

// What a health crate of the tests' gives.
inline constexpr std::int32_t CRATE_HEALTH = 25;

// A crate of `kind` at `place` or on the ground below it, holding one
// `weapon`.
inline void drop_crate(sim::MatchState& state, Place place, sim::CrateKind kind, Weapon weapon = Weapon::BAZOOKA) {
    sim::CrateContents contents{};
    contents.drop_x = math::Fixed::from_int(place.x);
    contents.drop_y = math::Fixed::from_int(place.y);
    contents.kind = kind;
    contents.amount = 1;
    contents.weapon = weapon;
    contents.health = CRATE_HEALTH;
    sim::ObjectId crate = sim::NO_OBJECT;
    sim::MatchStage stage(state.objects, state, nullptr);
    stage.call(state.objects.root(), [&](auto&, sim::MatchDelivery& delivery) {
        crate = sim::spawn_crate(delivery, contents, sim::CrateEntry::PLACED);
    });
    REQUIRE(crate != sim::NO_OBJECT);
}

}  // namespace wh::bot::testing
