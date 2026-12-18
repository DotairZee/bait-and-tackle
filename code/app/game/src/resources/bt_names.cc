// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/bt_names.hh>

#include <array>
#include <cstddef>

namespace wh::game {

namespace {

// By ids::bt_weapon_index.
constexpr std::array<std::string_view, ids::BT_WEAPON_COUNT> BT_WEAPON_NAMES{
    "Homing Cluster", "Homing Air Strike", "Cloned Sheep",    "Boomerang",
    "Sticky Grenade", "Sentry Gun",        "Buffalo of Lies", "Black Hole Grenade",
};

}  // namespace

std::string_view bt_weapon_name(ids::Weapon weapon) {
    return ids::bt_weapon(weapon) ? BT_WEAPON_NAMES[ids::bt_weapon_index(weapon)] : std::string_view{};
}

}  // namespace wh::game
