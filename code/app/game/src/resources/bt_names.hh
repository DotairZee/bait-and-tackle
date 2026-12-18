// SPDX-License-Identifier: GPL-3.0-or-later
// The names of Bait & Tackle's own weapons, which the game's language files
// do not have: the panel's name line shows them in a Bait & Tackle match.
#pragma once

#include <wh/ids/weapon.hh>

#include <string_view>

namespace wh::game {

// The weapon's name; empty for a kind that is not Bait & Tackle's own.
[[nodiscard]] std::string_view bt_weapon_name(ids::Weapon weapon);

}  // namespace wh::game
