// SPDX-License-Identifier: GPL-3.0-or-later
// Each Worms game's weapons, and a match with those of the games chosen
// alone.
#include <wh/assets/game_files/scheme.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/game/schemes/weapon_games.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>

#include <support/builtin_schemes_program.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>

using wh::assets::SchemeSuperWeapon;
using wh::assets::SchemeWeapon;
using wh::game::had_weapon;
using wh::game::MatchScheme;
using wh::game::WeaponGames;
using wh::game::WormsGame;
using wh::ids::Weapon;
using wh::match_setup::StepEnds;
using wh::match_setup::StepWay;
using wh::match_setup::WeaponValue;

namespace {

MatchScheme intermediate() { return MatchScheme(wh::assets::test::made_builtin_schemes()); }

std::int32_t ammo(const MatchScheme& scheme, SchemeWeapon weapon) {
    return wh::match_setup::weapon_value(scheme.bytes(), weapon, WeaponValue::AMMO);
}

}  // namespace

TEST_CASE("each game has the weapons it came with, and every game Skip Go and Surrender", "[app][bt weapons]") {
    CHECK(wh::game::worms_game_name(WormsGame::WORMS) == "Worms (1995)");
    CHECK(wh::game::worms_game_name(WormsGame::WMD) == "Worms W.M.D");
    CHECK(had_weapon(WormsGame::WORMS, Weapon::BAZOOKA));
    CHECK(had_weapon(WormsGame::WORMS, Weapon::SKIP_GO));
    CHECK(had_weapon(WormsGame::WORMS, Weapon::SURRENDER));
    CHECK_FALSE(had_weapon(WormsGame::WORMS, Weapon::HOLY_GRENADE));
    CHECK(had_weapon(WormsGame::DIRECTORS_CUT, Weapon::SHEEP_STRIKE));
    CHECK(had_weapon(WormsGame::WORMS2, Weapon::HOMING_AIR_STRIKE));
    CHECK_FALSE(had_weapon(WormsGame::WORMS2, Weapon::JET_PACK));
    CHECK(had_weapon(WormsGame::ARMAGEDDON, Weapon::CRATE_SHOWER));
    CHECK_FALSE(had_weapon(WormsGame::ARMAGEDDON, Weapon::HOMING_CLUSTER_BOMB));
    CHECK(had_weapon(WormsGame::OPEN_WARFARE2, Weapon::BOOMERANG));
    CHECK(had_weapon(WormsGame::RELOADED, Weapon::WORSHIP));
    CHECK(had_weapon(WormsGame::REVOLUTION, Weapon::STEAL));
    CHECK(had_weapon(WormsGame::WORMS3, Weapon::BLACK_HOLE_GRENADE));
    CHECK_FALSE(had_weapon(WormsGame::WORMS3, Weapon::STEAL));
    CHECK(had_weapon(WormsGame::CLAN_WARS, Weapon::GAS_PUMP));
    CHECK(had_weapon(WormsGame::CLAN_WARS, Weapon::WORM_CHARM));
    CHECK_FALSE(had_weapon(WormsGame::REVOLUTION, Weapon::WORM_CHARM));
    CHECK(had_weapon(WormsGame::WMD, Weapon::OMG_STRIKE));
    CHECK(had_weapon(WormsGame::WMD, Weapon::DRONE));
    CHECK(had_weapon(WormsGame::BATTLE_ISLANDS, Weapon::EMP_GRENADE));
    CHECK(had_weapon(WormsGame::WORMS3, Weapon::NORAS_VIRUS));
    CHECK(had_weapon(WormsGame::WORMS4, Weapon::HAILEYS_COMET));
    CHECK_FALSE(had_weapon(WormsGame::WMD, Weapon::HAILEYS_COMET));
    CHECK(wh::game::bt_weapons_of(WormsGame::WORMS) == 1);
    CHECK(wh::game::bt_weapons_of(WormsGame::WORMS2) == 4);
}

TEST_CASE("a game's switch turns it on and off, the last one stays, and one alone goes back to every one",
          "[app][bt weapons]") {
    WeaponGames games;
    CHECK(games.every());
    CHECK(games.turn(WormsGame::WORMS2));
    CHECK_FALSE(games.chosen(WormsGame::WORMS2));
    CHECK_FALSE(games.every());
    CHECK(games.has(Weapon::BAZOOKA));
    CHECK_FALSE(games.has(Weapon::CLONED_SHEEP));
    CHECK(games.turn(WormsGame::WORMS2));
    CHECK(games == WeaponGames());

    games.turn_only(WormsGame::OPEN_WARFARE2);
    CHECK(games.has(Weapon::BOOMERANG));
    CHECK_FALSE(games.has(Weapon::ARMAGEDDON));
    CHECK_FALSE(games.turn(WormsGame::OPEN_WARFARE2));
    CHECK(games.chosen(WormsGame::OPEN_WARFARE2));
    // From two, one alone; from it alone, every one.
    CHECK(games.turn(WormsGame::WORMS));
    games.turn_only(WormsGame::OPEN_WARFARE2);
    CHECK_FALSE(games.chosen(WormsGame::WORMS));
    games.turn_only(WormsGame::OPEN_WARFARE2);
    CHECK(games.every());
}

TEST_CASE("a match has the scheme's stock of the weapons its games had, and none of the others", "[app][bt weapons]") {
    MatchScheme scheme = intermediate();
    // With every game chosen the scheme is itself, a built-in still.
    CHECK(wh::game::scheme_of_games(scheme, WeaponGames()) == scheme);

    for (const SchemeWeapon weapon : {SchemeWeapon::BAZOOKA, SchemeWeapon::HOLY_GRENADE, SchemeWeapon::JET_PACK}) {
        while (ammo(scheme, weapon) != 3 && wh::match_setup::has_weapon_bar(weapon)) {
            scheme.step_weapon(weapon, WeaponValue::AMMO, StepWay::UP, StepEnds::WRAP);
        }
    }

    scheme.step_super_weapon(SchemeSuperWeapon::ARMAGEDDON, WeaponValue::CRATES, StepWay::UP, StepEnds::WRAP);
    WeaponGames games;
    games.turn_only(WormsGame::WORMS);
    const MatchScheme first = wh::game::scheme_of_games(scheme, games);
    CHECK(first.builtin() == MatchScheme::CUSTOM);
    CHECK(ammo(first, SchemeWeapon::BAZOOKA) == 3);
    CHECK(ammo(first, SchemeWeapon::HOLY_GRENADE) == 0);
    CHECK(ammo(first, SchemeWeapon::JET_PACK) == 0);
    CHECK(wh::match_setup::super_weapon_value(first.bytes(), SchemeSuperWeapon::ARMAGEDDON, WeaponValue::CRATES) == 0);
    // Its power stays, and so do the rules but for the utility crates.
    CHECK(wh::match_setup::weapon_value(first.bytes(), SchemeWeapon::HOLY_GRENADE, WeaponValue::POWER) ==
          wh::match_setup::weapon_value(scheme.bytes(), SchemeWeapon::HOLY_GRENADE, WeaponValue::POWER));
    CHECK(wh::match_setup::shown_scheme_rule(first.bytes(), wh::match_setup::SchemeRule::UTILITY_CRATES) == 0);
    CHECK(wh::match_setup::shown_scheme_rule(first.bytes(), wh::match_setup::SchemeRule::TURN_TIME) ==
          wh::match_setup::shown_scheme_rule(scheme.bytes(), wh::match_setup::SchemeRule::TURN_TIME));

    games.turn(WormsGame::WMD);
    CHECK(ammo(wh::game::scheme_of_games(scheme, games), SchemeWeapon::HOLY_GRENADE) == 3);
}

TEST_CASE("Bait & Tackle's weapons are those of the games chosen", "[app][bt weapons]") {
    const auto rows = wh::sim::setup::bt_starting_rows();
    CHECK(wh::game::bt_rows_of_games(rows, WeaponGames()) == rows);

    WeaponGames games;
    games.turn_only(WormsGame::WORMS2);
    const auto left = wh::game::bt_rows_of_games(rows, games);
    for (std::size_t index = 0; index < left.size(); ++index) {
        CAPTURE(index);
        const bool own = index < 3 || index == wh::ids::bt_weapon_index(Weapon::SHEEP_ON_A_ROPE);
        CHECK(left.at(index) == (own ? rows.at(index) : wh::sim::BtWeaponRow{}));
    }
}
