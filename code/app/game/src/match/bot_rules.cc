// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/match/bot_rules.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/game/schemes/match_scheme.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace wh::game {

namespace {

using assets::SchemeOption;
using assets::SchemeWeapon;

// The leagues' turn, in seconds, and worm energy, for both schemes.
constexpr std::uint8_t LEAGUE_TURN = 15;
constexpr std::uint8_t LEAGUE_ENERGY = 200;
constexpr std::uint8_t EVERY_TURN = 100;  // a crate after each turn
constexpr std::uint8_t UNLIMITED = 10;    // ammunition without end
constexpr std::array ROPER_ITEMS{SchemeWeapon::BAZOOKA, SchemeWeapon::GRENADE, SchemeWeapon::MINE,
                                 SchemeWeapon::NINJA_ROPE, SchemeWeapon::PARACHUTE};
constexpr std::array BNG_ITEMS{SchemeWeapon::BAZOOKA, SchemeWeapon::GRENADE, SchemeWeapon::TELEPORT,
                               SchemeWeapon::LOW_GRAVITY};

[[nodiscard]] bool unlimited(const assets::SchemeBody& body, std::span<const SchemeWeapon> items) {
    return std::ranges::all_of(items, [&body](SchemeWeapon weapon) { return body.weapon(weapon).ammo == UNLIMITED; });
}

// Whether a team starts with none but `items`.
[[nodiscard]] bool nothing_but(const assets::SchemeBody& body, std::span<const SchemeWeapon> items) {
    for (std::size_t index = 0; index < assets::SCHEME_WEAPON_COUNT; ++index) {
        const auto weapon = static_cast<SchemeWeapon>(index);
        if (body.weapon(weapon).ammo != 0 && !std::ranges::contains(items, weapon)) {
            return false;
        }
    }

    for (std::size_t index = 0; index < assets::SCHEME_SUPER_WEAPON_COUNT; ++index) {
        if (body.super_weapon(static_cast<assets::SchemeSuperWeapon>(index)).ammo != 0) {
            return false;
        }
    }

    return true;
}

}  // namespace

std::optional<BotRules> bot_rules_like(const MatchScheme& scheme) {
    assets::SchemeBody body;
    std::ranges::copy(scheme.bytes(), body.bytes.begin());
    if (body.option(SchemeOption::TURN_TIME) != LEAGUE_TURN ||
        body.option(SchemeOption::INITIAL_WORM_ENERGY) != LEAGUE_ENERGY ||
        body.option(SchemeOption::WEAPON_CRATE_PROBABILITY) != 0) {
        return std::nullopt;
    }

    const bool lasting = body.option(SchemeOption::INDESTRUCTIBLE_LAND) != 0;
    if (lasting && body.option(SchemeOption::HEALTH_CRATE_PROBABILITY) == EVERY_TURN && unlimited(body, ROPER_ITEMS) &&
        nothing_but(body, ROPER_ITEMS)) {
        return BotRules::ROPER;
    }

    if (!lasting && body.option(SchemeOption::HEALTH_CRATE_PROBABILITY) == 0 &&
        body.option(SchemeOption::UTILITY_CRATE_PROBABILITY) == 0 && body.option(SchemeOption::RETREAT_TIME) == 0 &&
        body.option(SchemeOption::ARTILLERY_MODE) != 0 && unlimited(body, BNG_ITEMS)) {
        return BotRules::BNG;
    }

    return std::nullopt;
}

}  // namespace wh::game
