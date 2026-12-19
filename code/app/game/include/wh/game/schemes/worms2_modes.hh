// SPDX-License-Identifier: GPL-3.0-or-later
// wh::game::worms2_mode_scheme -- Worms 2's five weapon modes as WA schemes.
//
// A mode is a scheme body of WA's own format. It starts as WA's Intermediate
// and takes the mode's round and turn times, mine fuse, dud mines and crate
// chance; each weapon takes the mode's stock, delay and crate weight, and
// every weapon the mode doesn't have reads 0. The weapons B&T adds to WA's
// (the Homing Cluster Bomb and Homing Air Strike) are not in the scheme and
// are not part of it.
#pragma once

#include <wh/match_setup/scheme_rules.hh>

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

}  // namespace wh::game
