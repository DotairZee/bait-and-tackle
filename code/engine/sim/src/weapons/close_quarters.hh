// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's weapons of close combat, never in a WA match: the Knock-Out,
// The Equaliser and the Gravedigger (Worms Revolution, Worms Clan Wars), Nora's
// Virus (Worms 3) and the Cracker Jack (Worms 4). Each is the Prod with
// another blow.
#pragma once

#include <match/handlers.hh>
#include <weapons/weapon_settings.hh>

#include <wh/sim/stage/object_id.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/worm.hh>

#include <cstdint>

namespace wh::sim {

// The Knock-Out reaches 32 pixels ahead of its worm's middle, as far as its
// glove, and The Equaliser 40.
inline constexpr std::int32_t KNOCK_OUT_REACH = 32;
inline constexpr std::int32_t EQUALISER_REACH = 40;
// The Gravedigger digs at a gravestone this near.
inline constexpr std::int32_t GRAVE_REACH = 20;
// The sneeze reaches 80 pixels ahead, 20 up and 50 down; the poison takes 5
// health a turn.
inline constexpr std::int32_t SNEEZE_REACH = 80;
inline constexpr std::int32_t SNEEZE_UP = 20;
inline constexpr std::int32_t SNEEZE_DOWN = 50;
inline constexpr std::int32_t SNEEZE_POISON = 5;
inline constexpr std::int32_t SNEEZE_CLOUDS = 6;
// The Cracker Jack does 40 damage.
inline constexpr std::int32_t CRACKER_DAMAGE = 40;

// What the weapon does instead of the Prod's shove, none for WA's Prod.
[[nodiscard]] CloseBlow close_blow(const MatchState& match, const WeaponDef& weapon);

// The delivering worm strikes the blow.
void strike_close(MatchDelivery& delivery, CloseBlow blow);

// Whether the worm's weapon is the Gravedigger with no gravestone in reach, so
// its fire key does nothing.
[[nodiscard]] bool digs_at_nothing(const MatchState& match, const WeaponDef& weapon, ObjectId worm);

// Whether the worm, chosen for its team's turn, sleeps through it: it wakes for
// the next. The last worms standing of a team that all sleep play on. Asked by
// its team's Select Worm (`wakes` false), it sleeps on.
[[nodiscard]] bool sleeps_through(MatchState& match, std::uint32_t team, std::int32_t slot, bool wakes);

}  // namespace wh::sim
