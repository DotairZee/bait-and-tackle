// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/schemes/bt_weapons.hh>

#include <resources/bt_files.hh>
#include <resources/panel_icon.hh>

#include <wh/assets/dir_archive.hh>
#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/game/menu/menu_icon.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/art/bt_art.hh>
#include <wh/renderer/art/hud_art.hh>
#include <wh/sim/state/crafting.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string_view>

namespace wh::game {

namespace {

// By ids::bt_weapon_index.
constexpr std::array<std::string_view, ids::BT_KIND_COUNT> BT_WEAPON_NAMES{
    "Homing Cluster",
    "Homing Air Strike",
    "Cloned Sheep",
    "Boomerang",
    "Sticky Grenade",
    "Sentry Gun",
    "Buffalo of Lies",
    "Black Hole Grenade",
    "Bunker Buster",
    "Super Bunker Buster",
    "Gas Pump",
    "Poison Strike",
    "Ferrets",
    "Termites",
    "Gas Grenade",
    "OMG Strike",
    "Worship",
    "Electromagnet",
    "Dodgy Phone Battery",
    "Unwanted Present",
    "Marked for Death",
    "Steal",
    "Lightning Strike",
    "Emergency Teleport",
    "Sheep on a Rope",
    "Mole Grenade",
    "Chainsaw",
    "Mega Mortar",
    "Whoopsie Cushion",
    "Winged Monkey",
    "Boggy B",
    "Bovine Blitz",
    "Teleport Gun",
    "Teleswap",
    "Teleshield",
    "Knock-Out",
    "Crate Strike",
    "The Equaliser",
    "Gravedigger",
    "Worm Charm",
    "Drone",
    "Tasty Worm Lick",
    "Worm Stinger",
    "W1 Rocket",
    "Nora's Virus",
    "Canned Heat",
    "Hailey's Comet",
    "Dice Bomb",
    "Cracker Jack",
    "Voodoo Doll",
    "Flare",
    "E.M.P. Grenade",
    // What crafting makes.
    "Triple Barrel Shotgun",
    "Laser Sighted Shotgun",
    "Mega Punch",
    "Alloy Bat",
    "Double Prod",
    "Furious Prod",
    "Bazooka Pie",
    "Homing Clustile",
    "Cluster Bomb Mk2",
    "Delayed Clusters",
    "Holy Mine Grenade",
    "Poisoned Dynamite",
    "Barbecued Sheep",
    "Super Flatulence Sheep",
    "Agile Old Lady",
    "Demon Strike",
    "Stinking Carpet Bomb",
    "Full Blow Torch",
    "Safe Teleport",
    "Wormageddon",
    // What the vehicles and the mounted guns fire.
    "Tank Gun",
    "Helicopter Gun",
    "Mech Slam",
    "Boat Drill",
    "Rocket Flip",
    "Mounted Machine Gun",
    "Mounted Sniper Rifle",
    "Mounted Mortar",
    "Mounted Flamethrower",
    "Dubstep Gun",
};

// The parts' pictures in bt.dir, by sim::CraftingPart.
constexpr std::array<std::string_view, sim::CRAFTING_PARTS> PART_RECORDS{"part-scrap", "part-tape", "part-fuse",
                                                                         "part-cog"};

// The 8-bit picture's colours each take an index of a registry of their own,
// past index 0, which the search skips.
constexpr std::uint8_t FIRST_INDEX = 1;
constexpr std::uint8_t LAST_INDEX = 0xFF;
constexpr std::uint8_t EIGHT_BITS = 8;

std::optional<MenuIcon> record_icon(const assets::DirArchive& bt, std::string_view name) {
    const auto entry = bt.find(std::format("hi\\{}.img", name));
    if (!entry) {
        return std::nullopt;
    }

    const auto record = bt.record(*entry);
    if (!record) {
        return std::nullopt;
    }

    assets::PaletteRegistry colours(FIRST_INDEX, LAST_INDEX);
    const auto read = assets::read_image(*record, colours, assets::PixelAlignment::DWORD);
    if (!read || read->image.bits_per_pixel != EIGHT_BITS) {
        return std::nullopt;
    }

    return icon_of(read->image, colours);
}

}  // namespace

std::string_view bt_weapon_name(ids::Weapon weapon) {
    return ids::bt_weapon(weapon) ? BT_WEAPON_NAMES[ids::bt_weapon_index(weapon)] : std::string_view{};
}

BtWeaponIcons bt_weapon_icons(const assets::DirArchive& bt) {
    BtWeaponIcons icons{};
    for (const renderer::WeaponIcon& named : renderer::bt_weapon_icons()) {
        icons.at(ids::bt_weapon_index(named.kind)) = record_icon(bt, named.name);
    }

    return icons;
}

PartIcons part_icons(const assets::DirArchive& bt) {
    PartIcons icons{};
    std::ranges::transform(PART_RECORDS, icons.begin(), [&bt](std::string_view name) { return record_icon(bt, name); });
    return icons;
}

PartIcons part_icons() {
    const auto bt = open_bt_files();
    return bt ? part_icons(*bt) : PartIcons{};
}

BtWeaponIcons bt_weapon_icons() {
    const auto bt = open_bt_files();
    return bt ? bt_weapon_icons(*bt) : BtWeaponIcons{};
}

}  // namespace wh::game
