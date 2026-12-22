// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/assets/game_files/scheme.hh>
#include <wh/game/schemes/bt_weapons.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/picture.hh>
#include <wh/rmlui/ui.hh>
#include <wh/sim/state/bt_match.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace wh::app {

// The data model the scheme's weapons page (pages/scheme-weapons.rml)
// reads.
inline constexpr std::string_view SCHEME_WEAPONS_MODEL = "weapons";
// What the B&T weapons switch asks for: Bait & Tackle's own weapons turned
// on or off for the match (game::LocalChoices::bt), which is no byte of the
// scheme.
inline constexpr std::string_view BT_WEAPONS_ACTION = "match:bt-weapons";
// What a version switch asks for, before its number: one of WA's weapons
// (sim::VERSIONED_WEAPONS) turned from WA's version to Worms 2's, or back.
inline constexpr std::string_view BT_VERSION_ACTION = "match:bt-version:";

// What the page shows of `scheme` with the value `shown` chosen and the
// control `lit`: `shown` ("ammo", "power", "delay" or "crates"), `about`,
// the lit tile's or switch's id ("weapon-3", "super-5", "team-weapons"), the
// value's control's ("weapon-show"), or empty, so the card and the footer
// tell about it, `lit_off`, whether the lit tile is off, `scheme_name`, the
// two switches' `team_weapons` and `super_weapons` ("On" or "Off"), and the
// tiles, `weapons` and `super_weapons_tiles`, a row each with its `id`,
// `name`, its `icon`'s source ("picture:" and its id), all four values in
// words (`ammo`, `power`, `delay`, `crates`) and as the tile shows them
// (`ammo_tile`, ...), whether its bar is `on`, and the `action` a press of
// it asks for and the `less_action` a right click does, both empty while it
// is off.
[[nodiscard]] rmlui::PageValues scheme_weapons_values(const game::MatchScheme& scheme, match_setup::WeaponValue shown,
                                                      std::string_view lit);

// The page's model, `icons` false. Made once, before the page shows.
[[nodiscard]] std::expected<void, std::string> add_scheme_weapons_model(rmlui::UI& ui);

// The page shows `scheme`'s weapons with the value `shown` chosen, `lit`
// lit.
void show_scheme_weapons(rmlui::UI& ui, const game::MatchScheme& scheme, match_setup::WeaponValue shown,
                         std::string_view lit);
// Each Bait & Tackle weapon's ammunition, delay and crates for the match, by
// ids::bt_weapon_index, as sim::setup::BtChoice::rows takes them: -1 is
// infinite ammunition.
using BtWeaponRows = std::array<sim::BtWeaponRow, ids::BT_WEAPON_COUNT>;

// The B&T weapons switch's `bt_weapons`, "On" or "Off", and `bt_on`, which
// shows the tiles of Bait & Tackle's own weapons, `bt_weapons_tiles`, rows
// as the others' with ids "bt-0" to "bt-7": their Ammo, Delay and Crates are
// `rows`', and Power, which they have none of, reads as not applying. And
// `bt_versions`, a row for each of WA's weapons that Worms 2 had in another
// version, which show with those tiles: its `id` ("version-0" on), `name`,
// `value`, "WA" or "Worms 2", the `action` a press asks for, and `about`,
// how the two differ.
[[nodiscard]] rmlui::PageValues bt_weapons_values(bool on, const BtWeaponRows& rows, const sim::BtVersions& versions);
void show_bt_weapons(rmlui::UI& ui, bool on, const BtWeaponRows& rows, const sim::BtVersions& versions);

// The weapon whose version switch an action presses, by its place in
// sim::VERSIONED_WEAPONS, and the versions with it turned.
[[nodiscard]] std::optional<std::size_t> bt_version_chosen(std::string_view action);
void turn_bt_version(sim::BtVersions& versions, std::size_t weapon);

// The page's card and footer tell about `lit`, as `about`, `lit_off`,
// `lit_bt`, whether it is a Bait & Tackle weapon's tile, and `lit_version`,
// whether it is a version switch.
void show_lit_weapon(rmlui::UI& ui, const game::MatchScheme& scheme, std::string_view lit);

// The tiles' icons read from `program`, WA.exe's bytes (game/weapon_icons.hh):
// the pictures their tiles show, by name ("weapon-0" on, then "super-0" on),
// and how many of them read. With one missing there are none, as a gap
// would show in the tiles' line of icons.
struct WeaponIcons {
    std::vector<std::pair<std::string, rmlui::Picture>> pictures;
    std::size_t read = 0;
};

[[nodiscard]] WeaponIcons weapon_icons(std::span<const std::uint8_t> program);
// The tiles show `program`'s icons, `icons` true, once all of them read.
void show_weapon_icons(rmlui::UI& ui, std::span<const std::uint8_t> program);
// Bait & Tackle's tiles show `icons` ("bt-0" on), `bt_icons` true, once all
// of them read.
void show_bt_weapon_icons(rmlui::UI& ui, game::BtWeaponIcons&& icons);

// The control lit as the one with the id `focused` has the focus, `before`
// lit until then: a tile, switch or the value's control ("weapon-show")
// itself, none for another control, as a tab, and still `before` while none
// has the focus, as when the pointer left a tile for the footer.
[[nodiscard]] std::string lit_weapon(std::string_view focused, std::string_view before);

// A change the page asks of the scheme: a weapon's chosen value stepped, or
// a switch turned.
using SchemeWeaponTile = std::variant<assets::SchemeWeapon, assets::SchemeSuperWeapon>;

struct WeaponStep {
    SchemeWeaponTile tile;
    match_setup::StepWay way;

    bool operator==(const WeaponStep&) const = default;
};

enum class WeaponSwitch : std::uint8_t {
    TEAM_WEAPONS,
    SUPER_WEAPONS,
};

// A step of a Bait & Tackle weapon's chosen value, by ids::bt_weapon_index.
struct BtWeaponStep {
    std::size_t weapon = 0;
    match_setup::StepWay way = match_setup::StepWay::UP;

    bool operator==(const BtWeaponStep&) const = default;
};

using WeaponChange = std::variant<WeaponStep, WeaponSwitch, BtWeaponStep>;

// The change an action asks for: "weapons:more:" and a tile's id
// ("weapon-3", "super-5"), as a press of the tile asks, or "weapons:less:"
// and its id, as a right click on it does; "weapons:more", Y's, or
// "weapons:less", X's, of the tile `lit`, the id of the lit control;
// "weapons:team" or "weapons:super". A Bait & Tackle tile's ("bt-3") is a
// BtWeaponStep. None for any other action, or a tile that isn't one.
[[nodiscard]] std::optional<WeaponChange> weapon_change(std::string_view action, std::string_view lit);

// The scheme after the change, unless it is a step of a bar that is off,
// or of a Bait & Tackle weapon, which is no byte of the scheme: whether it
// changed.
bool change_weapons(game::MatchScheme& scheme, const WeaponChange& change, match_setup::WeaponValue shown);

// The rows after the step of `shown`, going round at the ends as WA's tiles
// do: Ammo from 0 to infinite, Delay from 0 to the scheme's most, Crates from
// 0 to 5. Power takes no step: whether it changed.
bool change_bt_weapons(BtWeaponRows& rows, const BtWeaponStep& step, match_setup::WeaponValue shown);

// The value an action chooses, `shown` chosen until then: "weapons:show:"
// and its name, as a click on its key does, or "weapons:next-value", the one
// after `shown`, going round, as a middle click on a tile does, or
// "weapons:previous-value", the one before it. None for any other action.
[[nodiscard]] std::optional<match_setup::WeaponValue> weapon_value_chosen(std::string_view action,
                                                                          match_setup::WeaponValue shown);

}  // namespace wh::app
