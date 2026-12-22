// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/scheme_weapons_page.hh>

#include <pages/crafting_options.hh>
#include <pages/weapon_names.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/game/menu/menu_icon.hh>
#include <wh/game/schemes/bt_weapons.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/game/schemes/weapon_games.hh>
#include <wh/game/schemes/weapon_icons.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/match_setup/scheme_weapons.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/picture.hh>
#include <wh/rmlui/ui.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/crafting.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace wh::app {

namespace {

using match_setup::WeaponValue;

constexpr std::string_view MORE_ACTION = "weapons:more";
constexpr std::string_view MORE_OF_ACTION = "weapons:more:";
constexpr std::string_view LESS_ACTION = "weapons:less";
constexpr std::string_view LESS_OF_ACTION = "weapons:less:";
constexpr std::string_view TEAM_ACTION = "weapons:team";
constexpr std::string_view SUPER_ACTION = "weapons:super";
constexpr std::string_view SHOW_ACTION = "weapons:show:";
constexpr std::string_view NEXT_VALUE_ACTION = "weapons:next-value";
constexpr std::string_view PREVIOUS_VALUE_ACTION = "weapons:previous-value";
constexpr std::string_view WEAPON_ID = "weapon-";
constexpr std::string_view SUPER_ID = "super-";
constexpr std::string_view BT_ID = "bt-";
constexpr std::string_view TEAM_WEAPONS_ID = "team-weapons";
constexpr std::string_view SUPER_WEAPONS_ID = "super-weapons";
constexpr std::string_view BT_WEAPONS_ID = "bt-weapons";
constexpr std::string_view VERSION_ID = "version-";
constexpr std::string_view GAME_ID = "game-";
// The control over the tiles that chooses their value.
constexpr std::string_view SHOW_ID = "weapon-show";

constexpr std::string_view PICTURE_SOURCE = "picture:";
constexpr std::string_view ICONS = "icons";
constexpr std::string_view BT_ICONS = "bt_icons";
// The sim's infinite ammunition, where the tiles count 0 to INFINITE_AMMO.
constexpr std::int32_t SIM_INFINITE_AMMO = -1;
// What a Bait & Tackle weapon's Power reads: it has none.
constexpr std::string_view NOT_APPLYING = "Doesn't apply";
// The em dash, U+2014, in UTF-8, the tile's short text for it.
constexpr std::string_view EM_DASH = "\xE2\x80\x94";
// Why a tile is off, as its card and the footer say.
constexpr std::string_view TEAM_WEAPON_OFF = "A team weapon: off while Team weapons is off.";
constexpr std::string_view NO_GAMES_WEAPON = "None of the games chosen had this weapon.";
// The tiles that show an icon: every one of both lists.
constexpr std::size_t ICON_COUNT = match_setup::WINDOW_WEAPON_COUNT + assets::SCHEME_SUPER_WEAPON_COUNT;

struct ValueName {
    WeaponValue value;
    std::string_view key;
};

constexpr auto VALUE_NAMES = std::to_array<ValueName>({
    {.value = WeaponValue::AMMO, .key = "ammo"},
    {.value = WeaponValue::POWER, .key = "power"},
    {.value = WeaponValue::DELAY, .key = "delay"},
    {.value = WeaponValue::CRATES, .key = "crates"},
});

const ValueName& name_of(WeaponValue value) { return VALUE_NAMES.at(std::to_underlying(value)); }

// Ammo 10 is infinite; power counts its five strengths from 1; a delay is
// in turns.
std::string value_text(WeaponValue value, std::int32_t shown) {
    switch (value) {
    case WeaponValue::AMMO:
        return shown == match_setup::INFINITE_AMMO ? std::string("Infinite") : std::to_string(shown);
    case WeaponValue::POWER:
        return std::format("{} of {}", shown + 1, match_setup::most_weapon_value(WeaponValue::POWER) + 1);
    case WeaponValue::DELAY:
        return shown == 0 ? std::string("None") : std::format("{} {}", shown, shown == 1 ? "turn" : "turns");
    case WeaponValue::CRATES:
        break;
    }

    return std::format("{} of {}", shown, match_setup::most_weapon_value(WeaponValue::CRATES));
}

// The infinity sign, U+221E, in UTF-8: written out, as a compiler reading
// the source in another code page would take its bytes for other letters.
constexpr std::string_view INFINITY_SIGN = "\xE2\x88\x9E";

// The tile's short text: the number alone, the infinity sign for infinite
// ammo.
std::string tile_text(WeaponValue value, std::int32_t shown) {
    if (value == WeaponValue::AMMO && shown == match_setup::INFINITE_AMMO) {
        return std::string(INFINITY_SIGN);
    }

    return std::to_string(value == WeaponValue::POWER ? shown + 1 : shown);
}

// A tile of WA's weapons, off for the reason `off` unless it is empty.
template <typename Read>
rmlui::PageFields tile_row(std::string id, std::string_view name, std::string_view off, const Read& read) {
    const bool on = off.empty();
    rmlui::PageFields row{
        {"name", std::string(name)},
        {"icon", std::format("{}{}", PICTURE_SOURCE, id)},
        {"on", on},
        {"off", std::string(off)},
        {"action", on ? std::format("{}{}", MORE_OF_ACTION, id) : std::string()},
        {"less_action", on ? std::format("{}{}", LESS_OF_ACTION, id) : std::string()},
    };
    for (const ValueName& named : VALUE_NAMES) {
        row.emplace(std::string(named.key), value_text(named.value, read(named.value)));
        row.emplace(std::format("{}_tile", named.key), tile_text(named.value, read(named.value)));
    }

    row.emplace("id", std::move(id));
    return row;
}

std::string on_off(bool on) { return on ? "On" : "Off"; }

// The number after `prefix` in `id`, all the rest of it.
std::optional<std::size_t> number_after(std::string_view id, std::string_view prefix) {
    if (!id.starts_with(prefix)) {
        return std::nullopt;
    }

    const std::string_view number = id.substr(prefix.size());
    std::size_t index = 0;
    const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), index);
    if (error != std::errc() || end != number.data() + number.size()) {
        return std::nullopt;
    }

    return index;
}

// The Bait & Tackle weapon an id names: "bt-" and its index.
std::optional<std::size_t> bt_tile_named(std::string_view id) {
    const auto index = number_after(id, BT_ID);
    return index && *index < ids::BT_WEAPON_COUNT ? index : std::nullopt;
}

// The tile an id names: "weapon-" or "super-" and its number.
std::optional<SchemeWeaponTile> tile_named(std::string_view id) {
    if (const auto index = number_after(id, SUPER_ID)) {
        return *index < assets::SCHEME_SUPER_WEAPON_COUNT
                   ? std::optional<SchemeWeaponTile>(static_cast<assets::SchemeSuperWeapon>(*index))
                   : std::nullopt;
    }

    const auto index = number_after(id, WEAPON_ID);
    return index && *index < match_setup::WINDOW_WEAPON_COUNT
               ? std::optional<SchemeWeaponTile>(static_cast<assets::SchemeWeapon>(*index))
               : std::nullopt;
}

// The Worms game a switch's id or action names: `prefix` and its number.
std::optional<game::WormsGame> game_named(std::string_view id, std::string_view prefix) {
    const auto index = number_after(id, prefix);
    return index && *index < game::WORMS_GAME_COUNT ? std::optional(static_cast<game::WormsGame>(*index))
                                                    : std::nullopt;
}

// Why a tile is off, or empty while it is on.
std::string_view why_off(const game::MatchScheme& scheme, const game::WeaponGames& games, SchemeWeaponTile tile) {
    const auto kind = std::visit([](auto weapon) { return assets::weapon_kind(weapon); }, tile);
    if (!games.has(kind)) {
        return NO_GAMES_WEAPON;
    }

    const auto* weapon = std::get_if<assets::SchemeWeapon>(&tile);
    return weapon != nullptr && !match_setup::weapon_bar_on(scheme.bytes(), *weapon) ? TEAM_WEAPON_OFF
                                                                                     : std::string_view();
}

ids::Weapon bt_weapon(std::size_t index) { return static_cast<ids::Weapon>(ids::WEAPON_COUNT + index); }

std::string_view bt_why_off(const game::WeaponGames& games, std::size_t index) {
    return games.has(bt_weapon(index)) ? std::string_view() : NO_GAMES_WEAPON;
}

// A row's ammunition as the tiles count it, infinite as INFINITE_AMMO.
std::int32_t tile_ammo(std::int32_t ammo) { return ammo < 0 ? match_setup::INFINITE_AMMO : ammo; }

// A row's crates as the tiles count them, a number past the bar's range read
// from the end of it, as WA's weapons' are.
std::int32_t tile_crates(std::int32_t crates) {
    return std::clamp(crates, std::int32_t{0}, match_setup::most_weapon_value(WeaponValue::CRATES));
}

// A Bait & Tackle weapon's tile, off for the reason `off` unless it is empty.
rmlui::PageFields bt_tile_row(std::size_t index, const sim::BtWeaponRow& row, std::string_view off) {
    const bool on = off.empty();
    std::string id = std::format("{}{}", BT_ID, index);
    const auto ammo = tile_ammo(row.ammo);
    const auto crates = tile_crates(row.crates);
    rmlui::PageFields fields{
        {"name", std::string(game::bt_weapon_name(bt_weapon(index)))},
        {"icon", std::format("{}{}", PICTURE_SOURCE, id)},
        {"on", on},
        {"off", std::string(off)},
        {"action", on ? std::format("{}{}", MORE_OF_ACTION, id) : std::string()},
        {"less_action", on ? std::format("{}{}", LESS_OF_ACTION, id) : std::string()},
        {"ammo", value_text(WeaponValue::AMMO, ammo)},
        {"ammo_tile", tile_text(WeaponValue::AMMO, ammo)},
        {"delay", value_text(WeaponValue::DELAY, row.delay)},
        {"delay_tile", tile_text(WeaponValue::DELAY, row.delay)},
        {"power", std::string(NOT_APPLYING)},
        {"power_tile", std::string(EM_DASH)},
        {"crates", value_text(WeaponValue::CRATES, crates)},
        {"crates_tile", tile_text(WeaponValue::CRATES, crates)},
    };
    fields.emplace("id", std::move(id));
    return fields;
}

// The version switch an id names: "version-" and its number.
std::optional<std::size_t> version_named(std::string_view id) {
    const auto index = number_after(id, VERSION_ID);
    return index && *index < sim::VERSIONED_WEAPONS.size() ? index : std::nullopt;
}

// A weapon another game had in another version: its bar in the scheme, which
// names it, none for a Bait & Tackle kind, and how the two differ.
struct VersionRow {
    ids::Weapon weapon;
    std::optional<SchemeWeaponTile> named;
    std::string_view about;
};

constexpr std::array<VersionRow, sim::VERSIONED_WEAPONS.size()> VERSIONS{{
    {.weapon = ids::Weapon::MORTAR,
     .named = assets::SchemeWeapon::MORTAR,
     .about = "Worms 2's Mortar hits harder, 20 a blast to WA's 15, and pushes what it hits."},
    {.weapon = ids::Weapon::BLOW_TORCH,
     .named = assets::SchemeWeapon::BLOW_TORCH,
     .about = "Worms 2's Blow Torch throws a worm it hits up twice as steeply."},
    {.weapon = ids::Weapon::POSTAL_STRIKE,
     .named = assets::SchemeSuperWeapon::MAIL_STRIKE,
     .about = "Worms 2's letters go off a little lower, and throw worms higher."},
    {.weapon = ids::Weapon::SUPER_BANANA,
     .named = assets::SchemeSuperWeapon::SUPER_BANANA,
     .about = "Worms 2's Super Banana pushes half as hard again, and more upwards."},
    {.weapon = ids::Weapon::MING_VASE,
     .named = assets::SchemeSuperWeapon::MING_VASE,
     .about = "The pieces of Worms 2's Ming Vase do up to 50 damage each, not 75."},
    {.weapon = ids::Weapon::SHEEP_STRIKE,
     .named = assets::SchemeSuperWeapon::SHEEP_STRIKE,
     .about = "Worms 2's sheep fall without being on fire. They hurt as much."},
    {.weapon = ids::Weapon::NUCLEAR_BOMB,
     .named = assets::SchemeSuperWeapon::INDIAN_NUCLEAR_TEST,
     .about = "Worms 2's nuclear test raises the water and poisons nobody."},
    {.weapon = ids::Weapon::UZI,
     .named = assets::SchemeWeapon::UZI,
     .about = "W.M.D's Luzi never wobbles, and its bullets bounce off the land. They push nobody."},
    {.weapon = ids::Weapon::HOLY_GRENADE,
     .named = assets::SchemeWeapon::HOLY_GRENADE,
     .about = "W.M.D's Holy Mine Grenade throws out three mines as it goes off."},
    {.weapon = ids::Weapon::HOMING_MISSILE,
     .named = assets::SchemeWeapon::HOMING_MISSILE,
     .about = "W.M.D's Homing Clustile is a little weaker, and bursts into four bomblets."},
    {.weapon = ids::Weapon::SHEEP,
     .named = assets::SchemeWeapon::SHEEP,
     .about = "W.M.D's Electric Sheep is a little weaker, and shocks the three worms nearest it."},
    {.weapon = ids::Weapon::DYNAMITE,
     .named = assets::SchemeWeapon::DYNAMITE,
     .about = "W.M.D's Poisoned Dynamite is a little weaker, and lets out a cloud of poison gas."},
    {.weapon = ids::Weapon::BUNKER_BUSTER,
     .named = std::nullopt,
     .about = "W.M.D's Triple Bunker Buster drops three side by side, each a little stronger."},
}};

consteval bool in_versioned_order() {
    for (std::size_t index = 0; index < VERSIONS.size(); ++index) {
        if (VERSIONS.at(index).weapon != sim::VERSIONED_WEAPONS.at(index).weapon) {
            return false;
        }
    }

    return true;
}

static_assert(in_versioned_order());

std::string_view version_name(const VersionRow& row) {
    if (!row.named) {
        return game::bt_weapon_name(row.weapon);
    }

    const auto* super = std::get_if<assets::SchemeSuperWeapon>(&*row.named);
    return super != nullptr ? super_weapon_name(*super)
                            : scheme_weapon_name(std::get<assets::SchemeWeapon>(*row.named));
}

rmlui::PageFields version_row(std::size_t index, sim::WeaponVersion version) {
    const VersionRow& weapon = VERSIONS.at(index);
    const std::string_view other =
        sim::VERSIONED_WEAPONS.at(index).other == sim::WeaponVersion::WMD ? "W.M.D" : "Worms 2";
    // A Bait & Tackle kind's own version is that of the game it is from.
    const std::string_view own = weapon.named ? "WA" : "Reloaded";
    return {
        {"id", std::format("{}{}", VERSION_ID, index)},
        {"name", std::string(version_name(weapon))},
        {"value", std::string(version == sim::WeaponVersion::ARMAGEDDON ? own : other)},
        {"action", std::format("{}{}", BT_VERSION_ACTION, index)},
        {"about", std::string(weapon.about)},
    };
}

// How many weapons a game brings that WA never had, and what shows them.
std::string game_about(game::WormsGame game) {
    const std::size_t count = game::bt_weapons_of(game);
    if (count == 0) {
        return "All of its weapons that a match here has are WA's too.";
    }

    return std::format("{} of its weapons {} never in WA, and {} in the match while B&T weapons is on.", count,
                       count == 1 ? "was" : "were", count == 1 ? "is" : "are");
}

rmlui::PageFields game_row(std::size_t index, const game::WeaponGames& games) {
    const auto game = static_cast<game::WormsGame>(index);
    return {
        {"id", std::format("{}{}", GAME_ID, index)},
        {"name", std::string(game::worms_game_name(game))},
        {"value", on_off(games.chosen(game))},
        {"action", std::format("{}{}", WEAPON_GAME_ACTION, index)},
        {"only_action", std::format("{}{}", ONLY_WEAPON_GAME_ACTION, index)},
        {"about", game_about(game)},
    };
}

// Why the tile `id` names is off: empty for one that is on, and for any other
// control.
std::string_view lit_off(const game::MatchScheme& scheme, const game::WeaponGames& games, std::string_view id) {
    if (const auto bt = bt_tile_named(id)) {
        return bt_why_off(games, *bt);
    }

    const auto tile = tile_named(id);
    return tile ? why_off(scheme, games, *tile) : std::string_view();
}

// What X asks for while the switch `id` names is a game's: its weapons alone.
std::string lit_only(std::string_view id) {
    return game_named(id, GAME_ID) ? std::format("{}{}", ONLY_WEAPON_GAME_ACTION, id.substr(GAME_ID.size()))
                                   : std::string();
}

}  // namespace

rmlui::PageValues scheme_weapons_values(const game::MatchScheme& scheme, const game::WeaponGames& games,
                                        WeaponValue shown, std::string_view lit) {
    const auto bytes = scheme.bytes();
    rmlui::PageRows weapons;
    for (std::size_t index = 0; index < match_setup::WINDOW_WEAPON_COUNT; ++index) {
        const auto weapon = static_cast<assets::SchemeWeapon>(index);
        weapons.push_back(
            tile_row(std::format("{}{}", WEAPON_ID, index), scheme_weapon_name(weapon), why_off(scheme, games, weapon),
                     [&bytes, weapon](WeaponValue value) { return match_setup::weapon_value(bytes, weapon, value); }));
    }

    rmlui::PageRows supers;
    for (std::size_t index = 0; index < assets::SCHEME_SUPER_WEAPON_COUNT; ++index) {
        const auto weapon = static_cast<assets::SchemeSuperWeapon>(index);
        supers.push_back(tile_row(
            std::format("{}{}", SUPER_ID, index), super_weapon_name(weapon), why_off(scheme, games, weapon),
            [&bytes, weapon](WeaponValue value) { return match_setup::super_weapon_value(bytes, weapon, value); }));
    }

    rmlui::PageRows switches;
    for (std::size_t index = 0; index < game::WORMS_GAME_COUNT; ++index) {
        switches.push_back(game_row(index, games));
    }

    return {
        {"shown", std::string(name_of(shown).key)},
        {"about", std::string(lit)},
        {"lit_off", std::string(lit_off(scheme, games, lit))},
        {"lit_only", lit_only(lit)},
        {"games", std::move(switches)},
        {"scheme_name", scheme.name()},
        {"team_weapons", on_off(match_setup::team_weapons_allowed(bytes))},
        {"super_weapons", on_off(match_setup::super_weapons_allowed(bytes))},
        {"weapons", std::move(weapons)},
        {"super_weapons_tiles", std::move(supers)},
    };
}

std::expected<void, std::string> add_scheme_weapons_model(rmlui::UI& ui) {
    rmlui::PageValues values = scheme_weapons_values(game::MatchScheme(), game::WeaponGames(), WeaponValue::AMMO, "");
    values.emplace(std::string(ICONS), false);
    values.emplace(std::string(BT_ICONS), false);
    values.emplace("lit_bt", false);
    values.emplace("lit_version", false);
    values.emplace("lit_crafting", false);
    values.merge(bt_weapons_values(false, BtWeaponRows{}, {}, game::WeaponGames()));
    values.merge(crafting_option_values({}));
    return ui.add_model(SCHEME_WEAPONS_MODEL, values);
}

rmlui::PageValues bt_weapons_values(bool on, const BtWeaponRows& rows, const sim::BtVersions& versions,
                                    const game::WeaponGames& games) {
    rmlui::PageRows tiles;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        tiles.push_back(bt_tile_row(index, rows.at(index), bt_why_off(games, index)));
    }

    rmlui::PageRows switches;
    for (std::size_t index = 0; index < versions.size(); ++index) {
        switches.push_back(version_row(index, versions.at(index)));
    }

    return {{"bt_weapons", on_off(on)},
            {"bt_on", on},
            {"bt_weapons_tiles", std::move(tiles)},
            {"bt_versions", std::move(switches)}};
}

void show_bt_weapons(rmlui::UI& ui, bool on, const BtWeaponRows& rows, const sim::BtVersions& versions,
                     const game::WeaponGames& games) {
    for (const auto& [name, value] : bt_weapons_values(on, rows, versions, games)) {
        if (const auto set = ui.set_value(SCHEME_WEAPONS_MODEL, name, value); !set) {
            spdlog::error("the scheme's weapons can't show {}: {}", name, set.error());
        }
    }
}

void show_crafting_options(rmlui::UI& ui, const sim::CraftingSetup& crafting) {
    for (const auto& [name, value] : crafting_option_values(crafting)) {
        if (const auto set = ui.set_value(SCHEME_WEAPONS_MODEL, name, value); !set) {
            spdlog::error("the scheme's weapons can't show {}: {}", name, set.error());
        }
    }
}

void show_scheme_weapons(rmlui::UI& ui, const game::MatchScheme& scheme, const game::WeaponGames& games,
                         WeaponValue shown, std::string_view lit) {
    for (const auto& [name, value] : scheme_weapons_values(scheme, games, shown, lit)) {
        if (const auto set = ui.set_value(SCHEME_WEAPONS_MODEL, name, value); !set) {
            spdlog::error("the scheme's weapons can't show {}: {}", name, set.error());
        }
    }
}

void show_lit_weapon(rmlui::UI& ui, const game::MatchScheme& scheme, const game::WeaponGames& games,
                     std::string_view lit) {
    const rmlui::PageValues values{{"about", std::string(lit)},
                                   {"lit_off", std::string(lit_off(scheme, games, lit))},
                                   {"lit_only", lit_only(lit)},
                                   {"lit_bt", bt_tile_named(lit).has_value()},
                                   {"lit_version", version_named(lit).has_value()},
                                   {"lit_crafting", is_crafting_option(lit)}};
    for (const auto& [name, value] : values) {
        if (const auto set = ui.set_value(SCHEME_WEAPONS_MODEL, name, value); !set) {
            spdlog::error("the scheme's weapons can't light {}: {}", name, set.error());
        }
    }
}

WeaponIcons weapon_icons(std::span<const std::uint8_t> program) {
    WeaponIcons icons;
    const auto add = [&icons](std::string&& id, std::optional<game::MenuIcon>&& icon) {
        if (!icon) {
            return;
        }

        game::MenuIcon read = *std::move(icon);
        icons.pictures.emplace_back(
            std::move(id), rmlui::Picture{.width = read.width, .height = read.height, .rgba = std::move(read.rgba)});
    };

    for (std::size_t index = 0; index < match_setup::WINDOW_WEAPON_COUNT; ++index) {
        add(std::format("{}{}", WEAPON_ID, index),
            game::weapon_icon(program, static_cast<assets::SchemeWeapon>(index)));
    }

    for (std::size_t index = 0; index < assets::SCHEME_SUPER_WEAPON_COUNT; ++index) {
        add(std::format("{}{}", SUPER_ID, index),
            game::weapon_icon(program, static_cast<assets::SchemeSuperWeapon>(index)));
    }

    icons.read = icons.pictures.size();
    if (icons.read != ICON_COUNT) {
        icons.pictures.clear();
    }

    return icons;
}

void show_weapon_icons(rmlui::UI& ui, std::span<const std::uint8_t> program) {
    WeaponIcons icons = weapon_icons(program);
    if (icons.pictures.empty()) {
        spdlog::warn("the scheme's weapons show no icons: {} of {} read from WA.exe", icons.read, ICON_COUNT);
    }

    bool shown = !icons.pictures.empty();
    for (auto& [id, picture] : icons.pictures) {
        if (const auto set = ui.set_picture(id, std::move(picture)); !set) {
            spdlog::error("the scheme's weapons can't show the icon of {}: {}", id, set.error());
            shown = false;
        }
    }

    if (const auto set = ui.set_value(SCHEME_WEAPONS_MODEL, ICONS, shown); !set) {
        spdlog::error("the scheme's weapons can't show their icons: {}", set.error());
    }
}

void show_bt_weapon_icons(rmlui::UI& ui, game::BtWeaponIcons&& icons) {
    game::BtWeaponIcons owned = std::move(icons);
    bool shown = std::ranges::all_of(owned, [](const std::optional<game::MenuIcon>& icon) { return icon.has_value(); });
    if (!shown) {
        spdlog::warn("Bait & Tackle's weapon tiles show no icons: bt.dir lacks one or doesn't read");
    }

    for (std::size_t index = 0; shown && index < owned.size(); ++index) {
        game::MenuIcon read = std::move(owned.at(index)).value();
        const std::string id = std::format("{}{}", BT_ID, index);
        if (const auto set = ui.set_picture(
                id, rmlui::Picture{.width = read.width, .height = read.height, .rgba = std::move(read.rgba)});
            !set) {
            spdlog::error("Bait & Tackle's weapon tiles can't show the icon of {}: {}", id, set.error());
            shown = false;
        }
    }

    if (const auto set = ui.set_value(SCHEME_WEAPONS_MODEL, BT_ICONS, shown); !set) {
        spdlog::error("Bait & Tackle's weapon tiles can't show their icons: {}", set.error());
    }
}

std::string lit_weapon(std::string_view focused, std::string_view before) {
    if (focused.empty()) {
        return std::string(before);
    }

    const bool own = tile_named(focused) || bt_tile_named(focused) || version_named(focused) ||
                     game_named(focused, GAME_ID) || focused == TEAM_WEAPONS_ID || focused == SUPER_WEAPONS_ID ||
                     focused == BT_WEAPONS_ID || focused == SHOW_ID || is_crafting_option(focused);
    return own ? std::string(focused) : std::string();
}

std::optional<WeaponChange> weapon_change(std::string_view action, std::string_view lit) {
    if (action == TEAM_ACTION) {
        return WeaponSwitch::TEAM_WEAPONS;
    }

    if (action == SUPER_ACTION) {
        return WeaponSwitch::SUPER_WEAPONS;
    }

    const bool more_of = action.starts_with(MORE_OF_ACTION);
    const bool less_of = action.starts_with(LESS_OF_ACTION);
    const bool more = more_of || action == MORE_ACTION;
    if (!more && !less_of && action != LESS_ACTION) {
        return std::nullopt;
    }

    std::string_view named = lit;
    if (more_of) {
        named = action.substr(MORE_OF_ACTION.size());
    } else if (less_of) {
        named = action.substr(LESS_OF_ACTION.size());
    }

    const auto way = more ? match_setup::StepWay::UP : match_setup::StepWay::DOWN;
    if (const auto bt = bt_tile_named(named)) {
        return BtWeaponStep{.weapon = *bt, .way = way};
    }

    const auto tile = tile_named(named);
    if (!tile) {
        return std::nullopt;
    }

    return WeaponStep{.tile = *tile, .way = way};
}

bool change_weapons(game::MatchScheme& scheme, const game::WeaponGames& games, const WeaponChange& change,
                    WeaponValue shown) {
    if (const auto* turned = std::get_if<WeaponSwitch>(&change)) {
        if (*turned == WeaponSwitch::TEAM_WEAPONS) {
            scheme.switch_team_weapons();
        } else {
            scheme.switch_super_weapons();
        }

        return true;
    }

    const auto* step_of = std::get_if<WeaponStep>(&change);
    if (step_of == nullptr) {
        return false;
    }

    const WeaponStep& step = *step_of;
    if (!why_off(scheme, games, step.tile).empty()) {
        return false;
    }

    if (const auto* super = std::get_if<assets::SchemeSuperWeapon>(&step.tile)) {
        scheme.step_super_weapon(*super, shown, step.way, match_setup::StepEnds::WRAP);
        return true;
    }

    const auto weapon = std::get<assets::SchemeWeapon>(step.tile);
    scheme.step_weapon(weapon, shown, step.way, match_setup::StepEnds::WRAP);
    return true;
}

bool change_bt_weapons(BtWeaponRows& rows, const game::WeaponGames& games, const BtWeaponStep& step,
                       WeaponValue shown) {
    if (shown == WeaponValue::POWER || !bt_why_off(games, step.weapon).empty()) {
        return false;
    }

    sim::BtWeaponRow& row = rows.at(step.weapon);
    const std::int32_t most = match_setup::most_weapon_value(shown);
    std::int32_t now = row.delay;
    if (shown == WeaponValue::AMMO) {
        now = tile_ammo(row.ammo);
    } else if (shown == WeaponValue::CRATES) {
        now = tile_crates(row.crates);
    }

    const std::int32_t next =
        step.way == match_setup::StepWay::UP ? (now >= most ? 0 : now + 1) : (now <= 0 ? most : now - 1);
    if (shown == WeaponValue::DELAY) {
        row.delay = next;
    } else if (shown == WeaponValue::CRATES) {
        row.crates = next;
    } else {
        row.ammo = next == match_setup::INFINITE_AMMO ? SIM_INFINITE_AMMO : next;
    }

    return true;
}

bool change_weapon_games(game::WeaponGames& games, std::string_view action) {
    if (const auto game = game_named(action, WEAPON_GAME_ACTION)) {
        games.turn(*game);
        return true;
    }

    if (const auto game = game_named(action, ONLY_WEAPON_GAME_ACTION)) {
        games.turn_only(*game);
        return true;
    }

    return false;
}

std::optional<std::size_t> bt_version_chosen(std::string_view action) {
    const auto weapon = number_after(action, BT_VERSION_ACTION);
    return weapon && *weapon < sim::VERSIONED_WEAPONS.size() ? weapon : std::nullopt;
}

void turn_bt_version(sim::BtVersions& versions, std::size_t weapon) {
    sim::WeaponVersion& version = versions.at(weapon);
    version = version == sim::WeaponVersion::ARMAGEDDON ? sim::VERSIONED_WEAPONS.at(weapon).other
                                                        : sim::WeaponVersion::ARMAGEDDON;
}

std::optional<WeaponValue> weapon_value_chosen(std::string_view action, WeaponValue shown) {
    const auto at = static_cast<std::size_t>(std::to_underlying(shown));
    if (action == NEXT_VALUE_ACTION) {
        return VALUE_NAMES.at((at + 1) % VALUE_NAMES.size()).value;
    }

    if (action == PREVIOUS_VALUE_ACTION) {
        return VALUE_NAMES.at((at + VALUE_NAMES.size() - 1) % VALUE_NAMES.size()).value;
    }

    if (!action.starts_with(SHOW_ACTION)) {
        return std::nullopt;
    }

    const auto value = std::ranges::find(VALUE_NAMES, action.substr(SHOW_ACTION.size()), &ValueName::key);
    if (value == VALUE_NAMES.end()) {
        return std::nullopt;
    }

    return value->value;
}

}  // namespace wh::app
