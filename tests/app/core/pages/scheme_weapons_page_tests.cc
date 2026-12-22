// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/scheme_weapons_page.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/game/schemes/weapon_games.hh>
#include <wh/ids/weapon.hh>
#include <wh/ids/weapon_icons.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/sim/setup/bt_choice.hh>

#include <support/builtin_schemes_program.hh>
#include <support/weapon_icons_program.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

using wh::app::BtWeaponRows;
using wh::app::BtWeaponStep;
using wh::app::change_bt_weapons;
using wh::app::change_weapons;
using wh::app::lit_weapon;
using wh::app::scheme_weapons_values;
using wh::app::weapon_change;
using wh::app::weapon_icons;
using wh::app::weapon_value_chosen;
using wh::app::WeaponChange;
using wh::app::WeaponIcons;
using wh::app::WeaponStep;
using wh::app::WeaponSwitch;
using wh::assets::SchemeSuperWeapon;
using wh::assets::SchemeWeapon;
using wh::game::MatchScheme;
using wh::game::WeaponGames;
using wh::game::WormsGame;
using wh::ids::Weapon;
using wh::match_setup::StepEnds;
using wh::match_setup::StepWay;
using wh::match_setup::WeaponValue;
using wh::rmlui::PageField;
using wh::rmlui::PageFields;
using wh::rmlui::PageRows;
using wh::rmlui::PageValue;
using wh::rmlui::PageValues;

namespace {

PageValue text(std::string_view value) { return std::string(value); }

PageField field(std::string_view value) { return std::string(value); }

// The infinity sign in UTF-8.
constexpr std::string_view INFINITY_SIGN = "\xE2\x88\x9E";
// The em dash in UTF-8.
constexpr std::string_view EM_DASH = "\xE2\x80\x94";

const PageFields& tile(const PageValues& values, std::string_view list, std::size_t index) {
    return std::get<PageRows>(values.at(std::string(list))).at(index);
}

}  // namespace

TEST_CASE("the scheme's weapons show a tile each, with its icon and all four values, short and for the card", "[app]") {
    const MatchScheme scheme(wh::assets::test::made_builtin_schemes());
    const PageValues values = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, "");
    CHECK(values.at("shown") == text("ammo"));
    CHECK(values.at("scheme_name") == text("Intermediate"));
    CHECK(std::get<PageRows>(values.at("weapons")).size() == wh::match_setup::WINDOW_WEAPON_COUNT);
    CHECK(std::get<PageRows>(values.at("super_weapons_tiles")).size() == wh::assets::SCHEME_SUPER_WEAPON_COUNT);

    const PageFields& bazooka = tile(values, "weapons", 0);
    CHECK(bazooka.at("id") == field("weapon-0"));
    CHECK(bazooka.at("name") == field("Bazooka"));
    CHECK(bazooka.at("action") == field("weapons:more:weapon-0"));
    CHECK(bazooka.at("less_action") == field("weapons:less:weapon-0"));
    CHECK(bazooka.at("on") == PageField(true));
    const std::int32_t ammo = wh::match_setup::weapon_value(scheme.bytes(), SchemeWeapon::BAZOOKA, WeaponValue::AMMO);
    CHECK(bazooka.at("ammo_tile") ==
          field(ammo == wh::match_setup::INFINITE_AMMO ? std::string(INFINITY_SIGN) : std::to_string(ammo)));
    CHECK(bazooka.at("icon") == field("picture:weapon-0"));
    for (const std::string_view key : {"ammo", "power", "delay", "crates"}) {
        CHECK(bazooka.contains(key));
        CHECK(bazooka.contains(std::format("{}_tile", key)));
    }

    CHECK(tile(values, "weapons", 38).at("name") == field("Mole Bomb"));
    CHECK(tile(values, "super_weapons_tiles", 18).at("id") == field("super-18"));
    CHECK(tile(values, "super_weapons_tiles", 18).at("name") == field("Armageddon"));
    CHECK(tile(values, "super_weapons_tiles", 18).at("icon") == field("picture:super-18"));
}

TEST_CASE("each value reads as the weapon window's bars", "[app]") {
    MatchScheme scheme(wh::assets::test::made_builtin_schemes());
    // The Grenade's ammo and delay stepped round to their ends.
    scheme.step_weapon(SchemeWeapon::GRENADE, WeaponValue::AMMO, StepWay::DOWN, StepEnds::WRAP);
    while (wh::match_setup::weapon_value(scheme.bytes(), SchemeWeapon::GRENADE, WeaponValue::AMMO) !=
           wh::match_setup::INFINITE_AMMO) {
        scheme.step_weapon(SchemeWeapon::GRENADE, WeaponValue::AMMO, StepWay::UP, StepEnds::WRAP);
    }

    while (wh::match_setup::weapon_value(scheme.bytes(), SchemeWeapon::GRENADE, WeaponValue::DELAY) != 1) {
        scheme.step_weapon(SchemeWeapon::GRENADE, WeaponValue::DELAY, StepWay::UP, StepEnds::WRAP);
    }

    const PageValues values = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, "");
    const PageFields& ammo = tile(values, "weapons", 3);
    CHECK(ammo.at("ammo_tile") == field(INFINITY_SIGN));
    CHECK(ammo.at("ammo") == field("Infinite"));
    CHECK(ammo.at("delay") == field("1 turn"));

    const PageValues power = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::POWER, "");
    const std::int32_t strength =
        wh::match_setup::weapon_value(scheme.bytes(), SchemeWeapon::GRENADE, WeaponValue::POWER);
    CHECK(tile(power, "weapons", 3).at("power_tile") == field(std::to_string(strength + 1)));
    CHECK(tile(power, "weapons", 3).at("power") == field(std::format("{} of 5", strength + 1)));

    scheme.step_weapon(SchemeWeapon::GRENADE, WeaponValue::DELAY, StepWay::DOWN, StepEnds::WRAP);
    const PageValues delay = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::DELAY, "");
    CHECK(tile(delay, "weapons", 3).at("delay") == field("None"));
    CHECK(tile(delay, "weapons", 3).at("delay_tile") == field("0"));
    scheme.step_weapon(SchemeWeapon::GRENADE, WeaponValue::DELAY, StepWay::DOWN, StepEnds::WRAP);
    const PageValues round = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::DELAY, "");
    CHECK(tile(round, "weapons", 3).at("delay") == field("9 turns"));

    const PageValues crates = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::CRATES, "");
    const std::int32_t chance =
        wh::match_setup::weapon_value(scheme.bytes(), SchemeWeapon::GRENADE, WeaponValue::CRATES);
    CHECK(tile(crates, "weapons", 3).at("crates") == field(std::format("{} of 5", chance)));
}

TEST_CASE("the team weapons' tiles are off, with no action, while Team weapons is off", "[app]") {
    MatchScheme scheme(wh::assets::test::made_builtin_schemes());
    if (wh::match_setup::team_weapons_allowed(scheme.bytes())) {
        scheme.switch_team_weapons();
    }

    const PageValues off = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, "");
    CHECK(off.at("team_weapons") == text("Off"));
    CHECK(tile(off, "weapons", 31).at("on") == PageField(false));
    CHECK(tile(off, "weapons", 31).at("action") == field(""));
    CHECK(tile(off, "weapons", 31).at("less_action") == field(""));
    CHECK(tile(off, "weapons", 30).at("on") == PageField(true));

    // A step of an off tile changes nothing.
    const MatchScheme before = scheme;
    const WeaponChange step = WeaponStep{.tile = SchemeWeapon::SUPER_SHEEP, .way = StepWay::DOWN};
    CHECK_FALSE(change_weapons(scheme, WeaponGames(), step, WeaponValue::AMMO));
    CHECK(scheme == before);

    // Lit, an off tile says so; another tile, or a switch, doesn't.
    const PageValues lit_off = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, "weapon-31");
    CHECK(lit_off.at("about") == text("weapon-31"));
    CHECK(lit_off.at("lit_off") == text("A team weapon: off while Team weapons is off."));
    for (const std::string_view lit : {"weapon-30", "super-0", "team-weapons", ""}) {
        CAPTURE(lit);
        const PageValues values = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, lit);
        CHECK(values.at("about") == text(lit));
        CHECK(values.at("lit_off") == text(""));
    }

    CHECK(change_weapons(scheme, WeaponGames(), WeaponSwitch::TEAM_WEAPONS, WeaponValue::AMMO));
    CHECK(scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, "weapon-31").at("lit_off") == text(""));
    const PageValues on = scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, "");
    CHECK(on.at("team_weapons") == text("On"));
    CHECK(tile(on, "weapons", 31).at("on") == PageField(true));
    CHECK(change_weapons(scheme, WeaponGames(), step, WeaponValue::AMMO));
    CHECK(scheme != before);

    const bool super = wh::match_setup::super_weapons_allowed(scheme.bytes());
    CHECK(change_weapons(scheme, WeaponGames(), WeaponSwitch::SUPER_WEAPONS, WeaponValue::AMMO));
    CHECK(scheme_weapons_values(scheme, WeaponGames(), WeaponValue::AMMO, "").at("super_weapons") ==
          text(super ? "Off" : "On"));
}

TEST_CASE("a tile's press steps its chosen value up, Y the lit tile's up and X its down", "[app]") {
    CHECK(weapon_change("weapons:more:weapon-3", "") ==
          WeaponChange{WeaponStep{.tile = SchemeWeapon::GRENADE, .way = StepWay::UP}});
    CHECK(weapon_change("weapons:more:super-18", "") ==
          WeaponChange{WeaponStep{.tile = SchemeSuperWeapon::ARMAGEDDON, .way = StepWay::UP}});
    CHECK(weapon_change("weapons:more", "super-18") ==
          WeaponChange{WeaponStep{.tile = SchemeSuperWeapon::ARMAGEDDON, .way = StepWay::UP}});
    CHECK(weapon_change("weapons:less", "weapon-38") ==
          WeaponChange{WeaponStep{.tile = SchemeWeapon::MOLE_BOMB, .way = StepWay::DOWN}});
    // A right click names its tile, whichever is lit.
    CHECK(weapon_change("weapons:less:super-0", "weapon-38") ==
          WeaponChange{WeaponStep{.tile = SchemeSuperWeapon::FREEZE, .way = StepWay::DOWN}});
    CHECK(weapon_change("weapons:team", "") == WeaponChange{WeaponSwitch::TEAM_WEAPONS});
    CHECK(weapon_change("weapons:super", "weapon-1") == WeaponChange{WeaponSwitch::SUPER_WEAPONS});

    // Y or X on a switch, or a tile that isn't one, is nothing.
    const std::string_view lit = GENERATE("team-weapons", "weapon-39", "super-19", "weapon-", "weapon-1x", "");
    CAPTURE(lit);
    CHECK_FALSE(weapon_change("weapons:more", lit).has_value());
    CHECK_FALSE(weapon_change("weapons:less", lit).has_value());
    CHECK_FALSE(weapon_change(std::string("weapons:more:") + std::string(lit), "").has_value());
    CHECK_FALSE(weapon_change(std::string("weapons:less:") + std::string(lit), "weapon-1").has_value());
    CHECK_FALSE(weapon_change("rule:wins:up", "weapon-1").has_value());

    MatchScheme scheme(wh::assets::test::made_builtin_schemes());
    const MatchScheme before = scheme;
    CHECK(change_weapons(scheme, WeaponGames(), WeaponStep{.tile = SchemeSuperWeapon::FREEZE, .way = StepWay::UP},
                         WeaponValue::CRATES));
    CHECK(wh::match_setup::super_weapon_value(scheme.bytes(), SchemeSuperWeapon::FREEZE, WeaponValue::CRATES) ==
          wh::match_setup::super_weapon_value(before.bytes(), SchemeSuperWeapon::FREEZE, WeaponValue::CRATES) + 1);
}

TEST_CASE("a click on a value's key chooses it, a middle click on a tile the next one, and Show either way", "[app]") {
    const WeaponValue shown = GENERATE(Catch::Generators::from_range(wh::match_setup::WEAPON_VALUES));
    const PageValues values =
        scheme_weapons_values(MatchScheme(wh::assets::test::made_builtin_schemes()), WeaponGames(), shown, "");
    const std::string& key = std::get<std::string>(values.at("shown"));
    CHECK(weapon_value_chosen(std::format("weapons:show:{}", key), WeaponValue::AMMO) == shown);
    CHECK_FALSE(weapon_value_chosen("weapons:show:size", shown).has_value());
    CHECK_FALSE(weapon_value_chosen("rules:group:game", shown).has_value());

    // The next value, going round from Crates to Ammo, and the one before,
    // from Ammo to Crates.
    const auto at = static_cast<std::size_t>(std::to_underlying(shown));
    const auto& all = wh::match_setup::WEAPON_VALUES;
    CHECK(weapon_value_chosen("weapons:next-value", shown) == all.at((at + 1) % all.size()));
    CHECK(weapon_value_chosen("weapons:previous-value", shown) == all.at((at + all.size() - 1) % all.size()));
}

TEST_CASE(
    "the lit control is the tile, switch or Show with the focus, none for another control, and stays while none "
    "has it",
    "[app]") {
    CHECK(lit_weapon("weapon-3", "weapon-2") == "weapon-3");
    CHECK(lit_weapon("super-18", "") == "super-18");
    CHECK(lit_weapon("team-weapons", "weapon-2") == "team-weapons");
    CHECK(lit_weapon("super-weapons", "weapon-2") == "super-weapons");
    CHECK(lit_weapon("bt-weapons", "weapon-2") == "bt-weapons");
    CHECK(lit_weapon("weapon-show", "weapon-2") == "weapon-show");
    CHECK(lit_weapon("tab-game", "weapon-2").empty());
    CHECK(lit_weapon("weapon-39", "weapon-2").empty());
    CHECK(lit_weapon("", "weapon-2") == "weapon-2");
}

TEST_CASE("the tiles' icons are WA.exe's, named by their tiles, and none with one missing", "[app]") {
    using wh::assets::test::WEAPON_ICON_COLOUR;
    using wh::assets::test::WEAPON_ICON_PIXELS;
    using wh::assets::test::weapon_icons_program;
    constexpr std::size_t ALL = wh::match_setup::WINDOW_WEAPON_COUNT + wh::assets::SCHEME_SUPER_WEAPON_COUNT;
    constexpr std::size_t RGBA = 4;

    const WeaponIcons all = weapon_icons(weapon_icons_program());
    CHECK(all.read == ALL);
    REQUIRE(all.pictures.size() == ALL);
    CHECK(all.pictures.front().first == "weapon-0");
    CHECK(all.pictures.at(wh::match_setup::WINDOW_WEAPON_COUNT - 1).first == "weapon-38");
    CHECK(all.pictures.at(wh::match_setup::WINDOW_WEAPON_COUNT).first == "super-0");
    CHECK(all.pictures.back().first == "super-18");
    const wh::rmlui::Picture& bazooka = all.pictures.front().second;
    CHECK(bazooka.width == WEAPON_ICON_PIXELS);
    CHECK(bazooka.height == WEAPON_ICON_PIXELS);
    REQUIRE(bazooka.rgba.size() == static_cast<std::size_t>(WEAPON_ICON_PIXELS * WEAPON_ICON_PIXELS) * RGBA);
    CHECK(bazooka.rgba[0] == WEAPON_ICON_COLOUR.red);
    CHECK(bazooka.rgba[1] == WEAPON_ICON_COLOUR.green);
    CHECK(bazooka.rgba[2] == WEAPON_ICON_COLOUR.blue);

    // One missing, or no program: no tile shows one.
    const WeaponIcons one_missing =
        weapon_icons(weapon_icons_program(wh::ids::weapon_icon_resource(wh::ids::Weapon::BAZOOKA)));
    CHECK(one_missing.read == ALL - 1);
    CHECK(one_missing.pictures.empty());
    const WeaponIcons none = weapon_icons({});
    CHECK(none.read == 0);
    CHECK(none.pictures.empty());
}

TEST_CASE("the B&T weapons switch shows whether the match has Bait & Tackle's own weapons, and their tiles",
          "[app][bt weapons]") {
    const BtWeaponRows rows = wh::sim::setup::bt_starting_rows();
    const PageValues on = wh::app::bt_weapons_values(true, rows, {}, WeaponGames());
    CHECK(on.at("bt_weapons") == text("On"));
    CHECK(on.at("bt_on") == PageValue(true));
    const PageValues off = wh::app::bt_weapons_values(false, rows, {}, WeaponGames());
    CHECK(off.at("bt_weapons") == text("Off"));
    CHECK(off.at("bt_on") == PageValue(false));
    // It changes the match, not the scheme.
    CHECK_FALSE(weapon_change(wh::app::BT_WEAPONS_ACTION, "bt-weapons").has_value());

    // A tile each, named and pictured as its weapon, with the match's Ammo
    // Delay and Crates; Power doesn't apply.
    REQUIRE(std::get<PageRows>(on.at("bt_weapons_tiles")).size() == wh::ids::BT_WEAPON_COUNT);
    const PageFields& boomerang = tile(on, "bt_weapons_tiles", wh::ids::bt_weapon_index(Weapon::BOOMERANG));
    CHECK(boomerang.at("id") == field("bt-3"));
    CHECK(boomerang.at("name") == field("Boomerang"));
    CHECK(boomerang.at("icon") == field("picture:bt-3"));
    CHECK(boomerang.at("action") == field("weapons:more:bt-3"));
    CHECK(boomerang.at("less_action") == field("weapons:less:bt-3"));
    CHECK(boomerang.at("ammo") == field("2"));
    CHECK(boomerang.at("ammo_tile") == field("2"));
    CHECK(boomerang.at("delay") == field("None"));
    CHECK(boomerang.at("delay_tile") == field("0"));
    CHECK(boomerang.at("power") == field("Doesn't apply"));
    CHECK(boomerang.at("power_tile") == field(EM_DASH));
    CHECK(boomerang.at("crates") == field("2 of 5"));
    CHECK(boomerang.at("crates_tile") == field("2"));
    const PageFields& black_hole = tile(on, "bt_weapons_tiles", wh::ids::bt_weapon_index(Weapon::BLACK_HOLE_GRENADE));
    CHECK(black_hole.at("delay") == field("6 turns"));
    CHECK(black_hole.at("crates") == field("1 of 5"));

    // A number of crates past the bar reads from the end of its range.
    BtWeaponRows past = rows;
    past.at(0).crates = 9;
    past.at(1).crates = -2;
    const PageValues past_shown = wh::app::bt_weapons_values(true, past, {}, WeaponGames());
    CHECK(tile(past_shown, "bt_weapons_tiles", 0).at("crates") == field("5 of 5"));
    CHECK(tile(past_shown, "bt_weapons_tiles", 1).at("crates_tile") == field("0"));

    // Infinite ammunition, the sim's -1, reads as the others' does.
    BtWeaponRows endless = rows;
    endless.at(0).ammo = -1;
    const PageValues shown = wh::app::bt_weapons_values(true, endless, {}, WeaponGames());
    CHECK(tile(shown, "bt_weapons_tiles", 0).at("ammo") == field("Infinite"));
    CHECK(tile(shown, "bt_weapons_tiles", 0).at("ammo_tile") == field(INFINITY_SIGN));
}

TEST_CASE("a switch for each weapon Worms 2 or W.M.D had in another version turns it to that version and back",
          "[app][bt weapons]") {
    wh::sim::BtVersions versions{};
    const PageValues wa = wh::app::bt_weapons_values(true, wh::sim::setup::bt_starting_rows(), versions, WeaponGames());
    REQUIRE(std::get<PageRows>(wa.at("bt_versions")).size() == wh::sim::VERSIONED_WEAPONS.size());
    const PageFields& mortar = tile(wa, "bt_versions", 0);
    CHECK(mortar.at("id") == field("version-0"));
    CHECK(mortar.at("name") == field("Mortar"));
    CHECK(mortar.at("value") == field("WA"));
    CHECK(mortar.at("action") == field("match:bt-version:0"));
    CHECK(tile(wa, "bt_versions", 4).at("name") == field("Ming Vase"));

    CHECK(wh::app::bt_version_chosen("match:bt-version:0") == 0);
    CHECK(wh::app::bt_version_chosen("match:bt-version:6") == 6);
    CHECK(wh::app::bt_version_chosen("match:bt-version:12") == 12);
    CHECK_FALSE(wh::app::bt_version_chosen("match:bt-version:13"));
    CHECK_FALSE(wh::app::bt_version_chosen("match:bt-version:"));
    CHECK_FALSE(wh::app::bt_version_chosen("match:bt-weapons"));

    wh::app::turn_bt_version(versions, 0);
    const PageValues turned =
        wh::app::bt_weapons_values(true, wh::sim::setup::bt_starting_rows(), versions, WeaponGames());
    CHECK(tile(turned, "bt_versions", 0).at("value") == field("Worms 2"));
    CHECK(tile(turned, "bt_versions", 1).at("value") == field("WA"));
    wh::app::turn_bt_version(versions, 0);
    CHECK(versions == wh::sim::BtVersions{});

    // The later ones turn to W.M.D's; the Bunker Buster, no weapon of WA's, from
    // Reloaded's.
    CHECK(tile(wa, "bt_versions", 7).at("name") == field("Uzi"));
    CHECK(tile(wa, "bt_versions", 12).at("name") == field("Bunker Buster"));
    CHECK(tile(wa, "bt_versions", 12).at("value") == field("Reloaded"));
    wh::app::turn_bt_version(versions, 7);
    wh::app::turn_bt_version(versions, 12);
    CHECK(versions.at(7) == wh::sim::WeaponVersion::WMD);
    const PageValues later =
        wh::app::bt_weapons_values(true, wh::sim::setup::bt_starting_rows(), versions, WeaponGames());
    CHECK(tile(later, "bt_versions", 7).at("value") == field("W.M.D"));
    CHECK(tile(later, "bt_versions", 12).at("value") == field("W.M.D"));

    // The card and the footer tell about a switch lit.
    CHECK(wh::app::lit_weapon("version-6", "weapon-3") == "version-6");
    CHECK(wh::app::lit_weapon("version-13", "weapon-3").empty());
    // It is no value to step.
    CHECK_FALSE(weapon_change("weapons:more", "version-0").has_value());
}

TEST_CASE("a Bait & Tackle tile's press steps the match's Ammo, Delay or Crates, going round, and not Power",
          "[app][bt weapons]") {
    CHECK(weapon_change("weapons:more:bt-3", "") == WeaponChange(BtWeaponStep{.weapon = 3, .way = StepWay::UP}));
    CHECK(weapon_change("weapons:less:bt-7", "") == WeaponChange(BtWeaponStep{.weapon = 7, .way = StepWay::DOWN}));
    CHECK(weapon_change("weapons:more", "bt-0") == WeaponChange(BtWeaponStep{.weapon = 0, .way = StepWay::UP}));
    CHECK_FALSE(weapon_change("weapons:more:bt-52", "").has_value());
    CHECK_FALSE(weapon_change("weapons:more:bt-x", "").has_value());
    CHECK(lit_weapon("bt-7", "weapon-2") == "bt-7");
    CHECK(lit_weapon("bt-52", "weapon-2").empty());

    BtWeaponRows rows = wh::sim::setup::bt_starting_rows();
    const BtWeaponStep up{.weapon = 3, .way = StepWay::UP};
    const BtWeaponStep down{.weapon = 3, .way = StepWay::DOWN};
    REQUIRE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::AMMO));
    CHECK(rows.at(3).ammo == 3);

    // Ammo goes 9, infinite (-1), 0 and back.
    rows.at(3).ammo = 9;
    REQUIRE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::AMMO));
    CHECK(rows.at(3).ammo == -1);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::AMMO));
    CHECK(rows.at(3).ammo == 0);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), down, WeaponValue::AMMO));
    CHECK(rows.at(3).ammo == -1);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), down, WeaponValue::AMMO));
    CHECK(rows.at(3).ammo == 9);

    // Delay goes round from the most to none.
    const std::int32_t most = wh::match_setup::most_weapon_value(WeaponValue::DELAY);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), down, WeaponValue::DELAY));
    CHECK(rows.at(3).delay == most);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::DELAY));
    CHECK(rows.at(3).delay == 0);

    // Crates go 0 to 5 and round, from past the bar's end too.
    rows.at(3).crates = 4;
    REQUIRE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::CRATES));
    CHECK(rows.at(3).crates == 5);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::CRATES));
    CHECK(rows.at(3).crates == 0);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), down, WeaponValue::CRATES));
    CHECK(rows.at(3).crates == 5);
    REQUIRE(change_bt_weapons(rows, WeaponGames(), down, WeaponValue::CRATES));
    CHECK(rows.at(3).crates == 4);
    rows.at(3).crates = 8;
    REQUIRE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::CRATES));
    CHECK(rows.at(3).crates == 0);

    // Power takes no step, and the scheme takes none of these.
    const BtWeaponRows before = rows;
    CHECK_FALSE(change_bt_weapons(rows, WeaponGames(), up, WeaponValue::POWER));
    CHECK(rows == before);
    MatchScheme scheme(wh::assets::test::made_builtin_schemes());
    const MatchScheme unchanged = scheme;
    CHECK_FALSE(
        change_weapons(scheme, WeaponGames(), BtWeaponStep{.weapon = 0, .way = StepWay::UP}, WeaponValue::AMMO));
    CHECK(std::ranges::equal(scheme.bytes(), unchanged.bytes()));
}

TEST_CASE("a switch for each Worms game puts its weapons in the match or takes them out, and X leaves them alone",
          "[app][bt weapons]") {
    const MatchScheme scheme(wh::assets::test::made_builtin_schemes());
    WeaponGames games;
    const PageValues every = scheme_weapons_values(scheme, games, WeaponValue::AMMO, "game-0");
    REQUIRE(std::get<PageRows>(every.at("games")).size() == wh::game::WORMS_GAME_COUNT);
    const PageFields& worms2 = tile(every, "games", 2);
    CHECK(worms2.at("id") == field("game-2"));
    CHECK(worms2.at("name") == field("Worms 2"));
    CHECK(worms2.at("value") == field("On"));
    CHECK(worms2.at("action") == field("match:weapon-game:2"));
    CHECK(worms2.at("only_action") == field("match:only-weapon-game:2"));
    CHECK(worms2.at("about") ==
          field("4 of its weapons were never in WA, and are in the match while B&T weapons is on."));
    CHECK(tile(every, "games", 3).at("about") == field("All of its weapons that a match here has are WA's too."));
    // X's hint is the lit switch's.
    CHECK(every.at("lit_only") == text("match:only-weapon-game:0"));
    CHECK(scheme_weapons_values(scheme, games, WeaponValue::AMMO, "weapon-0").at("lit_only") == text(""));
    CHECK(lit_weapon("game-12", "weapon-3") == "game-12");
    CHECK(lit_weapon("game-13", "weapon-3").empty());

    CHECK_FALSE(wh::app::change_weapon_games(games, "match:weapon-game:13"));
    CHECK_FALSE(wh::app::change_weapon_games(games, "match:only-weapon-game:"));
    CHECK_FALSE(wh::app::change_weapon_games(games, "match:bt-weapons"));
    CHECK(games.every());
    REQUIRE(wh::app::change_weapon_games(games, "match:only-weapon-game:0"));
    CHECK(games.chosen(WormsGame::WORMS));
    CHECK_FALSE(games.chosen(WormsGame::WORMS2));

    // The tiles of the weapons it didn't have are off, and say why.
    const std::string_view why = "None of the games chosen had this weapon.";
    const PageValues first = scheme_weapons_values(scheme, games, WeaponValue::AMMO, "super-18");
    CHECK(first.at("lit_off") == text(why));
    CHECK(tile(first, "weapons", 0).at("on") == PageField(true));
    CHECK(tile(first, "weapons", 0).at("off") == field(""));
    CHECK(tile(first, "super_weapons_tiles", 18).at("on") == PageField(false));
    CHECK(tile(first, "super_weapons_tiles", 18).at("off") == field(why));
    CHECK(tile(first, "super_weapons_tiles", 18).at("action") == field(""));
    BtWeaponRows rows = wh::sim::setup::bt_starting_rows();
    const PageValues own = wh::app::bt_weapons_values(true, rows, {}, games);
    CHECK(tile(own, "bt_weapons_tiles", 0).at("on") == PageField(false));
    CHECK(tile(own, "bt_weapons_tiles", 0).at("action") == field(""));
    CHECK(tile(own, "bt_weapons_tiles", 0).at("less_action") == field(""));
    CHECK(scheme_weapons_values(scheme, games, WeaponValue::AMMO, "bt-0").at("lit_off") == text(why));

    // They take no step.
    MatchScheme stepped = scheme;
    CHECK_FALSE(change_weapons(stepped, games, WeaponStep{.tile = SchemeSuperWeapon::ARMAGEDDON, .way = StepWay::UP},
                               WeaponValue::AMMO));
    CHECK(stepped == scheme);
    CHECK_FALSE(change_bt_weapons(rows, games, BtWeaponStep{.weapon = 0, .way = StepWay::UP}, WeaponValue::AMMO));
    CHECK(rows == wh::sim::setup::bt_starting_rows());

    // Another game's join them.
    REQUIRE(wh::app::change_weapon_games(games, "match:weapon-game:2"));
    CHECK(change_bt_weapons(rows, games, BtWeaponStep{.weapon = 0, .way = StepWay::UP}, WeaponValue::AMMO));
}
