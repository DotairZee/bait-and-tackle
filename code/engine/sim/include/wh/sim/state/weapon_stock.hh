// SPDX-License-Identifier: GPL-3.0-or-later
// An alliance's count and delay of any weapon kind, as the front end reads
// them: WA's kinds from WA's inventory, Bait & Tackle's from the B&T block,
// which stays empty in a WA match.
#pragma once

#include <wh/ids/weapon.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <cstdint>

namespace wh::sim {

[[nodiscard]] inline std::int32_t stock_count(const MatchState& match, std::size_t alliance, ids::Weapon weapon) {
    if (ids::bt_weapon(weapon)) {
        return match.bt.inventories.at(alliance).counts[ids::bt_weapon_index(weapon)];
    }

    return match.data.teams.inventories.at(alliance).counts.at(ids::weapon_index(weapon));
}

[[nodiscard]] inline std::int32_t stock_delay(const MatchState& match, std::size_t alliance, ids::Weapon weapon) {
    if (ids::bt_weapon(weapon)) {
        return match.bt.inventories.at(alliance).delays[ids::bt_weapon_index(weapon)];
    }

    return match.data.teams.inventories.at(alliance).flags.at(ids::weapon_index(weapon));
}

}  // namespace wh::sim
