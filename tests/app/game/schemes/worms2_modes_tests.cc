// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/assets/game_files/scheme.hh>
#include <wh/game/schemes/worms2_modes.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>

#include <support/builtin_schemes_program.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

using wh::assets::SchemeSuperWeapon;
using wh::assets::SchemeWeapon;
using wh::game::Worms2Mode;
using wh::match_setup::SchemeRule;
using wh::match_setup::WeaponValue;

namespace {

std::array<std::uint8_t, wh::assets::SCHEME_BODY_SIZE> mode_bytes(Worms2Mode mode) {
    return wh::game::worms2_mode_scheme(mode, wh::assets::test::made_builtin_schemes().load(2).bytes);
}

std::int32_t rule(const std::array<std::uint8_t, wh::assets::SCHEME_BODY_SIZE>& bytes, SchemeRule which) {
    return wh::match_setup::shown_scheme_rule(bytes, which);
}

std::int32_t value(const std::array<std::uint8_t, wh::assets::SCHEME_BODY_SIZE>& bytes, SchemeWeapon weapon,
                   WeaponValue which) {
    return wh::match_setup::weapon_value(bytes, weapon, which);
}

std::int32_t super_value(const std::array<std::uint8_t, wh::assets::SCHEME_BODY_SIZE>& bytes, SchemeSuperWeapon weapon,
                         WeaponValue which) {
    return wh::match_setup::super_weapon_value(bytes, weapon, which);
}

}  // namespace

TEST_CASE("the five modes are named as the Scheme stepper shows them", "[worms2]") {
    CHECK(wh::game::worms2_mode_name(Worms2Mode::STANDARD) == "Worms 2: Standard");
    CHECK(wh::game::worms2_mode_name(Worms2Mode::ORIGINAL) == "Worms 2: Original");
    CHECK(wh::game::worms2_mode_name(Worms2Mode::DIRECTORS_CUT) == "Worms 2: Director's Cut");
    CHECK(wh::game::worms2_mode_name(Worms2Mode::UNITED) == "Worms 2: United");
    CHECK(wh::game::worms2_mode_name(Worms2Mode::TOURNAMENT) == "Worms 2: Tournament");
}

TEST_CASE("each mode sets the round and turn times, mine fuse, dud mines and crate chance", "[worms2]") {
    struct Expected {
        Worms2Mode mode;
        std::int32_t round_minutes;
        std::int32_t turn_seconds;
        std::int32_t mine_fuse;
        std::int32_t dud_mines;
        std::int32_t crate_chance;
    };

    const auto expected =
        GENERATE(Expected{Worms2Mode::STANDARD, 10, 60, 4, 1, 20}, Expected{Worms2Mode::ORIGINAL, 15, 60, 0, 0, 0},
                 Expected{Worms2Mode::DIRECTORS_CUT, 15, 30, 0, 0, 0}, Expected{Worms2Mode::UNITED, 15, 60, 3, 1, 20},
                 Expected{Worms2Mode::TOURNAMENT, 10, 30, 0, 0, 0});
    const auto bytes = mode_bytes(expected.mode);
    CHECK(rule(bytes, SchemeRule::ROUND_TIME) == expected.round_minutes);
    CHECK(rule(bytes, SchemeRule::TURN_TIME) == expected.turn_seconds);
    CHECK(rule(bytes, SchemeRule::MINE_FUSE) == expected.mine_fuse);
    CHECK(rule(bytes, SchemeRule::DUD_MINES) == expected.dud_mines);
    CHECK(rule(bytes, SchemeRule::WEAPON_CRATES) == expected.crate_chance);
}

TEST_CASE("every other rule stays Intermediate's", "[worms2]") {
    const auto intermediate = wh::assets::test::made_builtin_schemes().load(2).bytes;
    for (const Worms2Mode mode : wh::game::WORMS2_MODES) {
        const auto bytes = mode_bytes(mode);
        for (const SchemeRule which : wh::match_setup::SCHEME_RULES) {
            if (which == SchemeRule::ROUND_TIME || which == SchemeRule::TURN_TIME || which == SchemeRule::MINE_FUSE ||
                which == SchemeRule::DUD_MINES || which == SchemeRule::WEAPON_CRATES ||
                which == SchemeRule::HEALTH_CRATES || which == SchemeRule::UTILITY_CRATES) {
                continue;
            }

            CHECK(rule(bytes, which) == wh::match_setup::shown_scheme_rule(intermediate, which));
        }

        // The utilities past the window's weapons, from the Jet Pack on, keep
        // their power bytes (the Jet Pack's fuel); the extended options stay
        // Intermediate's too.
        for (std::size_t weapon = wh::match_setup::WINDOW_WEAPON_COUNT; weapon < wh::assets::SCHEME_WEAPON_COUNT;
             ++weapon) {
            const std::size_t power = wh::assets::SCHEME_WEAPONS_OFFSET + (4 * weapon) + 1;
            CHECK(bytes[power] == intermediate[power]);
        }
        for (std::size_t at = wh::assets::SCHEME_EXTENDED_OFFSET; at < bytes.size(); ++at) {
            CHECK(bytes[at] == intermediate[at]);
        }
    }
}

TEST_CASE("a mode with no crates drops none; one with crates keeps Intermediate's health and utility crates",
          "[worms2]") {
    const auto intermediate = wh::assets::test::made_builtin_schemes().load(2).bytes;
    for (const Worms2Mode mode : {Worms2Mode::ORIGINAL, Worms2Mode::DIRECTORS_CUT, Worms2Mode::TOURNAMENT}) {
        const auto bytes = mode_bytes(mode);
        CHECK(rule(bytes, SchemeRule::HEALTH_CRATES) == 0);
        CHECK(rule(bytes, SchemeRule::UTILITY_CRATES) == 0);
    }
    for (const Worms2Mode mode : {Worms2Mode::STANDARD, Worms2Mode::UNITED}) {
        const auto bytes = mode_bytes(mode);
        for (const SchemeRule which : {SchemeRule::HEALTH_CRATES, SchemeRule::UTILITY_CRATES}) {
            CHECK(rule(bytes, which) == wh::match_setup::shown_scheme_rule(intermediate, which));
        }
    }
}

TEST_CASE("Worms 2 has none of the utilities from the Jet Pack on", "[worms2]") {
    for (const Worms2Mode mode : wh::game::WORMS2_MODES) {
        const auto bytes = mode_bytes(mode);
        for (const SchemeWeapon weapon :
             {SchemeWeapon::JET_PACK, SchemeWeapon::LOW_GRAVITY, SchemeWeapon::LASER_SIGHT, SchemeWeapon::FAST_WALK,
              SchemeWeapon::INVISIBILITY, SchemeWeapon::DAMAGE_X2}) {
            const std::size_t at = wh::assets::SCHEME_WEAPONS_OFFSET + (4 * static_cast<std::size_t>(weapon));
            CHECK(bytes[at] == 0);
            CHECK(bytes[at + 2] == 0);
            CHECK(bytes[at + 3] == 0);
        }
    }
}

TEST_CASE("a mode gives its weapons their stock, delay and crates", "[worms2]") {
    const auto standard = mode_bytes(Worms2Mode::STANDARD);
    CHECK(value(standard, SchemeWeapon::BAZOOKA, WeaponValue::AMMO) == wh::match_setup::INFINITE_AMMO);
    CHECK(value(standard, SchemeWeapon::BAZOOKA, WeaponValue::POWER) == 2);
    CHECK(value(standard, SchemeWeapon::AIR_STRIKE, WeaponValue::DELAY) == 4);
    CHECK(value(standard, SchemeWeapon::NAPALM_STRIKE, WeaponValue::CRATES) == 5);

    const auto tournament = mode_bytes(Worms2Mode::TOURNAMENT);
    CHECK(value(tournament, SchemeWeapon::MINE, WeaponValue::AMMO) == 0);
    CHECK(value(tournament, SchemeWeapon::HOMING_MISSILE, WeaponValue::AMMO) == 1);
    CHECK(value(tournament, SchemeWeapon::PNEUMATIC_DRILL, WeaponValue::AMMO) == 3);

    const auto united = mode_bytes(Worms2Mode::UNITED);
    CHECK(value(united, SchemeWeapon::HOMING_MISSILE, WeaponValue::DELAY) == 4);
    CHECK(value(united, SchemeWeapon::HOMING_MISSILE, WeaponValue::CRATES) == 5);
    CHECK(value(united, SchemeWeapon::AIR_STRIKE, WeaponValue::DELAY) == 8);
}

TEST_CASE("a weapon's crate weight 0 to 10 becomes WA's 0 to 5, rounded up", "[worms2]") {
    const auto dc = mode_bytes(Worms2Mode::DIRECTORS_CUT);
    // Weight 5 is 3 and weight 10 is 5.
    CHECK(super_value(dc, SchemeSuperWeapon::MAIL_STRIKE, WeaponValue::CRATES) == 3);
    CHECK(value(dc, SchemeWeapon::BANANA_BOMB, WeaponValue::CRATES) == 5);
}

TEST_CASE("a weapon a mode lacks reads 0, and every weapon's power is 100 %", "[worms2]") {
    const auto original = mode_bytes(Worms2Mode::ORIGINAL);
    CHECK(value(original, SchemeWeapon::HANDGUN, WeaponValue::AMMO) == 0);
    CHECK(value(original, SchemeWeapon::PARACHUTE, WeaponValue::AMMO) == 0);
    CHECK(value(original, SchemeWeapon::HOLY_GRENADE, WeaponValue::CRATES) == 0);
    // WA's weapons Worms 2 doesn't have.
    for (const SchemeWeapon weapon :
         {SchemeWeapon::SKUNK, SchemeWeapon::LONGBOW, SchemeWeapon::AXE, SchemeWeapon::FLAME_THROWER,
          SchemeWeapon::SHEEP_LAUNCHER, SchemeWeapon::MOLE_BOMB}) {
        for (const Worms2Mode mode : wh::game::WORMS2_MODES) {
            const auto bytes = mode_bytes(mode);
            CHECK(value(bytes, weapon, WeaponValue::AMMO) == 0);
            CHECK(value(bytes, weapon, WeaponValue::DELAY) == 0);
            CHECK(value(bytes, weapon, WeaponValue::CRATES) == 0);
        }
    }

    for (const Worms2Mode mode : wh::game::WORMS2_MODES) {
        const auto bytes = mode_bytes(mode);
        for (std::size_t weapon = 0; weapon < wh::match_setup::WINDOW_WEAPON_COUNT; ++weapon) {
            CHECK(value(bytes, static_cast<SchemeWeapon>(weapon), WeaponValue::POWER) == 2);
        }
        for (std::size_t weapon = 0; weapon < wh::assets::SCHEME_SUPER_WEAPON_COUNT; ++weapon) {
            CHECK(super_value(bytes, static_cast<SchemeSuperWeapon>(weapon), WeaponValue::POWER) == 2);
        }
    }
}

TEST_CASE("the super weapons are on once a mode gives one ammo or crates", "[worms2]") {
    // Standard, Director's Cut and Tournament drop super weapons.
    for (const Worms2Mode mode : {Worms2Mode::STANDARD, Worms2Mode::DIRECTORS_CUT, Worms2Mode::TOURNAMENT}) {
        const auto bytes = mode_bytes(mode);
        CHECK(wh::match_setup::super_weapons_allowed(bytes));
        CHECK(super_value(bytes, SchemeSuperWeapon::MING_VASE, WeaponValue::CRATES) == 5);
        CHECK(super_value(bytes, SchemeSuperWeapon::FREEZE, WeaponValue::AMMO) == 0);
        CHECK(super_value(bytes, SchemeSuperWeapon::ARMAGEDDON, WeaponValue::CRATES) == 0);
    }

    // Original and United have none, so Allow Super stays as Intermediate's.
    auto intermediate = wh::assets::test::made_builtin_schemes().load(2).bytes;
    for (const bool on : {false, true}) {
        if (wh::match_setup::super_weapons_allowed(intermediate) != on) {
            wh::match_setup::switch_super_weapons(intermediate);
        }

        for (const Worms2Mode mode : {Worms2Mode::ORIGINAL, Worms2Mode::UNITED}) {
            CHECK(wh::match_setup::super_weapons_allowed(wh::game::worms2_mode_scheme(mode, intermediate)) == on);
        }
    }
}

TEST_CASE("Worms 2's Homing Cluster Bomb and Homing Air Strike are crate-only in Standard and Tournament",
          "[app][worms2][bt weapons]") {
    const auto crates_in = [](Worms2Mode mode) {
        const auto rows = wh::game::worms2_mode_bt_rows(mode);
        const auto cluster = rows.at(wh::ids::bt_weapon_index(wh::ids::Weapon::HOMING_CLUSTER_BOMB));
        const auto strike = rows.at(wh::ids::bt_weapon_index(wh::ids::Weapon::HOMING_AIR_STRIKE));
        // No stock and no delay: they only come in crates.
        CHECK(cluster.ammo == 0);
        CHECK(cluster.delay == 0);
        CHECK(strike.ammo == 0);
        CHECK(strike.delay == 0);
        CHECK(cluster.crates == strike.crates);
        return cluster.crates;
    };
    // Worms 2's crate weight of 10 is WA's 5.
    CHECK(crates_in(Worms2Mode::STANDARD) == 5);
    CHECK(crates_in(Worms2Mode::TOURNAMENT) == 5);
    CHECK(crates_in(Worms2Mode::ORIGINAL) == 0);
    CHECK(crates_in(Worms2Mode::DIRECTORS_CUT) == 0);
    CHECK(crates_in(Worms2Mode::UNITED) == 0);
}

TEST_CASE("Worms 2 had none of the later games' kinds, so a mode gives them nothing", "[app][worms2][bt weapons]") {
    for (const Worms2Mode mode : wh::game::WORMS2_MODES) {
        const auto rows = wh::game::worms2_mode_bt_rows(mode);
        for (std::size_t index = 0; index < rows.size(); ++index) {
            if (index != wh::ids::bt_weapon_index(wh::ids::Weapon::HOMING_CLUSTER_BOMB) &&
                index != wh::ids::bt_weapon_index(wh::ids::Weapon::HOMING_AIR_STRIKE)) {
                CAPTURE(index);
                CHECK(rows.at(index) == wh::sim::BtWeaponRow{});
            }
        }
    }
}

TEST_CASE("a Worms 2 mode turns Bait & Tackle's weapons on with its stock, Worms 2's versions and its shots",
          "[app][worms2][bt weapons]") {
    using Counts = wh::sim::BtCounts;
    const std::array<Counts, 5> expected{Counts{3, 2, 3, 6, 20}, Counts{1, 1, 3, 3, 10}, Counts{3, 2, 3, 3, 20},
                                         Counts{1, 1, 3, 3, 10}, Counts{3, 2, 3, 6, 20}};
    for (std::size_t index = 0; index < expected.size(); ++index) {
        CAPTURE(index);
        const Worms2Mode mode = wh::game::WORMS2_MODES.at(index);
        const wh::sim::setup::BtChoice choice = wh::game::worms2_mode_bt_choice(mode);
        CHECK(choice.on);
        CHECK(choice.rows == wh::game::worms2_mode_bt_rows(mode));
        CHECK(choice.counts == expected.at(index));
        // Those of W.M.D's stay WA's.
        for (std::size_t version = 0; version < choice.versions.size(); ++version) {
            CHECK(choice.versions.at(version) == (version < wh::sim::WORMS2_VERSIONS
                                                      ? wh::sim::WeaponVersion::WORMS2
                                                      : wh::sim::WeaponVersion::ARMAGEDDON));
        }
    }
}
