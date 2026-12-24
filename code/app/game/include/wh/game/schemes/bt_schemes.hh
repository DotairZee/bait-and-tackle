// SPDX-License-Identifier: GPL-3.0-or-later
// wh::game::bt_scheme_bytes -- Bait & Tackle's own ready-made schemes, each
// built round something only a Bait & Tackle match has: its weapons, its
// workbench, its vehicles and mounted guns, or its crowds of teams.
//
// A scheme is in two parts. WA's half is a scheme body of WA's own format,
// made from WA's Intermediate: the scheme's round, turn and crates, and a
// stock of WA's weapons, every other weapon reading 0. Bait & Tackle's half is
// a BtChoice: its weapons' stock, the workbench, the vehicles and what starts
// sudden death. Every team starts with the same: none has a team weapon.
#pragma once

#include <wh/assets/game_files/scheme.hh>
#include <wh/match_setup/scheme_rules.hh>
#include <wh/sim/setup/bt_choice.hh>

#include <array>
#include <cstdint>
#include <string_view>

namespace wh::game {

enum class BtScheme : std::uint8_t {
    TACKLE_BOX,
    WORKSHOP,
    MOTOR_POOL,
    OVERBOARD,
    MENAGERIE,
    SLOW_BURN,
    FULL_HOUSE,
    LUCKY_DIP,
};

inline constexpr std::array BT_SCHEMES{BtScheme::TACKLE_BOX, BtScheme::WORKSHOP,  BtScheme::MOTOR_POOL,
                                       BtScheme::OVERBOARD,  BtScheme::MENAGERIE, BtScheme::SLOW_BURN,
                                       BtScheme::FULL_HOUSE, BtScheme::LUCKY_DIP};

// The name the Scheme stepper shows: "B&T: Tackle Box" and so on.
[[nodiscard]] std::string_view bt_scheme_name(BtScheme scheme);

// What a match of it is like, in a line under Match setup.
[[nodiscard]] std::string_view bt_scheme_about(BtScheme scheme);

// WA's half, made from WA's Intermediate `intermediate`.
[[nodiscard]] std::array<std::uint8_t, assets::SCHEME_BODY_SIZE> bt_scheme_bytes(
    BtScheme scheme, match_setup::ConstSchemeBytes intermediate);

// Bait & Tackle's half.
[[nodiscard]] sim::setup::BtChoice bt_scheme_choice(BtScheme scheme);

}  // namespace wh::game
