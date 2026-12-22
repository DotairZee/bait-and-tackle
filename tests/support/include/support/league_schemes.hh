// SPDX-License-Identifier: GPL-3.0-or-later
// Schemes with the settings the leagues play a Roper and a BnG by, made
// setting by setting.
#pragma once

#include <wh/assets/game_files/scheme.hh>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>

namespace wh::testing {

inline constexpr std::uint8_t UNLIMITED_AMMO = 10;
// A weapon's four bytes in the scheme, its ammunition first.
inline constexpr std::size_t SCHEME_WEAPON_BYTES = 4;

inline void set_option(assets::SchemeBody& body, assets::SchemeOption option, std::uint8_t value) {
    body.bytes.at(std::to_underlying(option)) = value;
}

inline void set_stock(assets::SchemeBody& body, std::initializer_list<assets::SchemeWeapon> weapons,
                      std::uint8_t ammo) {
    for (const assets::SchemeWeapon weapon : weapons) {
        body.bytes.at(wh::assets::SCHEME_WEAPONS_OFFSET + (SCHEME_WEAPON_BYTES * std::to_underlying(weapon))) = ammo;
    }
}

// What the leagues' Roper and BnG share.
[[nodiscard]] inline assets::SchemeBody league_scheme() {
    assets::SchemeBody body;
    set_option(body, assets::SchemeOption::TURN_TIME, 15);
    set_option(body, assets::SchemeOption::INITIAL_WORM_ENERGY, 200);
    return body;
}

[[nodiscard]] inline assets::SchemeBody roper_scheme() {
    assets::SchemeBody body = league_scheme();
    set_option(body, assets::SchemeOption::RETREAT_TIME, 3);
    set_option(body, assets::SchemeOption::HEALTH_CRATE_PROBABILITY, 100);
    set_option(body, assets::SchemeOption::INDESTRUCTIBLE_LAND, 1);
    set_stock(body,
              {assets::SchemeWeapon::BAZOOKA, assets::SchemeWeapon::GRENADE, assets::SchemeWeapon::MINE,
               assets::SchemeWeapon::NINJA_ROPE, assets::SchemeWeapon::PARACHUTE},
              UNLIMITED_AMMO);
    return body;
}

[[nodiscard]] inline assets::SchemeBody bng_scheme() {
    assets::SchemeBody body = league_scheme();
    set_option(body, assets::SchemeOption::ARTILLERY_MODE, 1);
    set_stock(body,
              {assets::SchemeWeapon::BAZOOKA, assets::SchemeWeapon::GRENADE, assets::SchemeWeapon::TELEPORT,
               assets::SchemeWeapon::LOW_GRAVITY},
              UNLIMITED_AMMO);
    return body;
}

}  // namespace wh::testing
