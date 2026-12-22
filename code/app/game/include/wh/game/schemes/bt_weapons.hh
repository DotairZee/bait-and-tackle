// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's own weapons as the program names and shows them: their
// names, which the game's language files lack, and the icons Match setup's
// weapon tiles show, read from bt.dir.
#pragma once

#include <wh/assets/dir_archive.hh>
#include <wh/game/menu/menu_icon.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/crafting.hh>

#include <array>
#include <optional>
#include <string_view>

namespace wh::game {

// The weapon's name; empty for a kind that is not Bait & Tackle's own.
[[nodiscard]] std::string_view bt_weapon_name(ids::Weapon weapon);

// Each Bait & Tackle kind's icon, by ids::bt_weapon_index.
using BtWeaponIcons = std::array<std::optional<MenuIcon>, ids::BT_KIND_COUNT>;

// The icons from `bt`: each weapon's hi\<name>.img, the picture its panel
// shows, drawn in the picture's own colours, see-through where its pixel is
// 0, as WA's own tiles are. None for one `bt` lacks or that doesn't read as
// an 8-bit picture.
[[nodiscard]] BtWeaponIcons bt_weapon_icons(const assets::DirArchive& bt);

// The same from bt.dir beside the program; none without one that reads.
[[nodiscard]] BtWeaponIcons bt_weapon_icons();

// Each crafting part's picture, by sim::CraftingPart, read as the icons are;
// none without a bt.dir that has them.
using PartIcons = std::array<std::optional<MenuIcon>, sim::CRAFTING_PARTS>;
[[nodiscard]] PartIcons part_icons(const assets::DirArchive& bt);
[[nodiscard]] PartIcons part_icons();

}  // namespace wh::game
