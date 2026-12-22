// SPDX-License-Identifier: GPL-3.0-or-later
// wh::game::worms2_mode_scheme -- Worms 2's five weapon modes as WA schemes.
//
// A mode is a scheme body of WA's own format. It starts as WA's Intermediate
// and takes the mode's round and turn times, mine fuse, dud mines and crate
// chance; each weapon takes the mode's stock, delay and crate weight, and
// every weapon the mode doesn't have reads 0. The weapons B&T adds to WA's
// (the Homing Cluster Bomb and Homing Air Strike) are not in the scheme;
// worms2_mode_bt_rows gives the mode's stock of them.
#pragma once

#include <wh/match_setup/scheme_rules.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wh::game {

enum class Worms2Mode : std::uint8_t {
    STANDARD,
    ORIGINAL,
    DIRECTORS_CUT,
    UNITED,
    TOURNAMENT,
};

inline constexpr std::array WORMS2_MODES{Worms2Mode::STANDARD, Worms2Mode::ORIGINAL, Worms2Mode::DIRECTORS_CUT,
                                         Worms2Mode::UNITED, Worms2Mode::TOURNAMENT};

// The name the Scheme stepper shows: "Worms 2: Standard" and so on.
[[nodiscard]] std::string_view worms2_mode_name(Worms2Mode mode);

// The mode's scheme bytes, made from WA's Intermediate `intermediate`.
[[nodiscard]] std::array<std::uint8_t, wh::assets::SCHEME_BODY_SIZE> worms2_mode_scheme(
    Worms2Mode mode, match_setup::ConstSchemeBytes intermediate);

// The mode's stock, delay and crates of Bait & Tackle's kinds, by
// ids::bt_weapon_index: Worms 2's Homing Cluster Bomb and Homing Air Strike
// as the mode has them (crates only, as its crate weight halved and rounded
// up), and none of the later games' kinds, which Worms 2 had none of.
[[nodiscard]] std::array<sim::BtWeaponRow, sim::BT_WEAPON_COUNT> worms2_mode_bt_rows(Worms2Mode mode);

// Bait & Tackle's choice for a match of the mode: on, with its rows, and WA's
// weapons that Worms 2 had in another version as Worms 2's, firing as often
// as the mode has them.
[[nodiscard]] sim::setup::BtChoice worms2_mode_bt_choice(Worms2Mode mode);

}  // namespace wh::game
