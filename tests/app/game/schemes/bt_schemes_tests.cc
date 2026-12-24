// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/assets/game_files/scheme.hh>
#include <wh/game/schemes/bt_schemes.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/bt_rules.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/crafting.hh>

#include <support/builtin_schemes_program.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>

using wh::assets::SchemeSuperWeapon;
using wh::assets::SchemeWeapon;
using wh::game::BT_SCHEMES;
using wh::game::BtScheme;
using wh::ids::Weapon;
using wh::match_setup::SchemeRule;
using wh::match_setup::WeaponValue;

namespace {

using Bytes = std::array<std::uint8_t, wh::assets::SCHEME_BODY_SIZE>;

// An infinite supply, as the window counts it.
constexpr std::int32_t ENDLESS = 10;

Bytes bytes_of(BtScheme scheme) {
    return wh::game::bt_scheme_bytes(scheme, wh::assets::test::made_builtin_schemes().load(2).bytes);
}

// The scheme's stock of Bait & Tackle's weapons; none where it leaves them be.
std::array<wh::sim::BtWeaponRow, wh::sim::BT_WEAPON_COUNT> rows_of(BtScheme scheme) {
    return wh::game::bt_scheme_choice(scheme).rows.value_or(
        std::array<wh::sim::BtWeaponRow, wh::sim::BT_WEAPON_COUNT>{});
}

wh::sim::BtWeaponRow row(BtScheme scheme, Weapon weapon) {
    return rows_of(scheme).at(wh::ids::bt_weapon_index(weapon));
}

}  // namespace

TEST_CASE("each of B&T's schemes has a name and a line of its own", "[bt schemes]") {
    std::set<std::string_view> names;
    std::set<std::string_view> lines;
    for (const BtScheme scheme : BT_SCHEMES) {
        CHECK(wh::game::bt_scheme_name(scheme).starts_with("B&T: "));
        CHECK_FALSE(wh::game::bt_scheme_about(scheme).empty());
        names.insert(wh::game::bt_scheme_name(scheme));
        lines.insert(wh::game::bt_scheme_about(scheme));
    }

    CHECK(names.size() == BT_SCHEMES.size());
    CHECK(lines.size() == BT_SCHEMES.size());
}

TEST_CASE("in each of B&T's schemes every team starts alike, and can always attack", "[bt schemes]") {
    const BtScheme scheme = GENERATE(from_range(BT_SCHEMES));
    CAPTURE(wh::game::bt_scheme_name(scheme));
    const Bytes bytes = bytes_of(scheme);
    CHECK_FALSE(wh::match_setup::team_weapons_allowed(bytes));
    const auto ammo = [&bytes](SchemeWeapon weapon) {
        return wh::match_setup::weapon_value(bytes, weapon, WeaponValue::AMMO);
    };
    CHECK(std::max(ammo(SchemeWeapon::BAZOOKA), ammo(SchemeWeapon::GRENADE)) == ENDLESS);
    CHECK(ammo(SchemeWeapon::PROD) == ENDLESS);
    CHECK(ammo(SchemeWeapon::NINJA_ROPE) > 0);
}

TEST_CASE("each of B&T's schemes turns its weapons on, and its rules cross to the other players", "[bt schemes]") {
    const BtScheme scheme = GENERATE(from_range(BT_SCHEMES));
    CAPTURE(wh::game::bt_scheme_name(scheme));
    const wh::sim::setup::BtChoice choice = wh::game::bt_scheme_choice(scheme);
    CHECK(choice.on);
    CHECK(choice.weapons);
    CHECK(std::ranges::any_of(rows_of(scheme), [](const wh::sim::BtWeaponRow& kind) { return kind.ammo > 0; }));
    CHECK(wh::match_setup::bt_choice_of(wh::match_setup::bt_rules_bytes(choice)) == choice);
}

TEST_CASE("a scheme's round, turn and crates are its own, and the rest is Intermediate's", "[bt schemes]") {
    const Bytes bytes = bytes_of(BtScheme::FULL_HOUSE);
    const auto rule = [&bytes](SchemeRule which) { return wh::match_setup::shown_scheme_rule(bytes, which); };
    CHECK(rule(SchemeRule::WORM_ENERGY) == 75);
    CHECK(rule(SchemeRule::TURN_TIME) == 30);
    const Bytes intermediate = wh::assets::test::made_builtin_schemes().load(2).bytes;
    CHECK(rule(SchemeRule::RETREAT_TIME) == wh::match_setup::shown_scheme_rule(intermediate, SchemeRule::RETREAT_TIME));
    // A weapon the scheme doesn't name has none.
    CHECK(wh::match_setup::weapon_value(bytes, SchemeWeapon::MAD_COW, WeaponValue::AMMO) == 0);
}

TEST_CASE("the schemes with a workbench, vehicles or a longer round are the ones that say so", "[bt schemes]") {
    for (const BtScheme scheme : BT_SCHEMES) {
        CAPTURE(wh::game::bt_scheme_name(scheme));
        const wh::sim::setup::BtChoice choice = wh::game::bt_scheme_choice(scheme);
        CHECK(choice.crafting.on == (scheme == BtScheme::WORKSHOP));
        CHECK((choice.vehicles.vehicles > 0) == (scheme == BtScheme::MOTOR_POOL));
        CHECK((choice.vehicles.guns > 0) == (scheme == BtScheme::MOTOR_POOL));
        CHECK((choice.sudden_death != wh::sim::SuddenDeathRule{}) == (scheme == BtScheme::FULL_HOUSE));
    }
}

TEST_CASE("only the Menagerie drops super weapons, those with animals", "[bt schemes]") {
    for (const BtScheme scheme : BT_SCHEMES) {
        CAPTURE(wh::game::bt_scheme_name(scheme));
        const Bytes bytes = bytes_of(scheme);
        CHECK(wh::match_setup::super_weapons_allowed(bytes) == (scheme == BtScheme::MENAGERIE));
        const std::int32_t strike =
            wh::match_setup::super_weapon_value(bytes, SchemeSuperWeapon::SHEEP_STRIKE, WeaponValue::CRATES);
        CHECK(strike == (scheme == BtScheme::MENAGERIE ? 1 : 0));
    }
}

TEST_CASE("any of B&T's weapons may be in a Lucky Dip crate, and few are in hand", "[bt schemes]") {
    std::size_t in_hand = 0;
    for (const wh::sim::BtWeaponRow& kind : rows_of(BtScheme::LUCKY_DIP)) {
        CHECK(kind.crates > 0);
        in_hand += kind.ammo > 0 ? 1U : 0U;
    }

    CHECK(in_hand < 10);
    CHECK(row(BtScheme::LUCKY_DIP, Weapon::BOOMERANG).ammo > 0);
    // Elsewhere a kind the scheme doesn't name is in no crate.
    CHECK(row(BtScheme::TACKLE_BOX, Weapon::OMG_STRIKE) == wh::sim::BtWeaponRow{.ammo = 0, .delay = 0, .crates = 0});
}
