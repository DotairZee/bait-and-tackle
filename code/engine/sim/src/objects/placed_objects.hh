// SPDX-License-Identifier: GPL-3.0-or-later
// Before the teams are built, the
// scheme's mines and oil drums take spawn keys, and the keys are then
// thinned to one per worm.
#pragma once

#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/settings_block.hh>

#include <cstdint>
#include <vector>

namespace wh::sim {

// With fewer spawn keys than worms, the players place the worms by hand, unless
// the setup has ruled that out (MatchSetup::worm_placement SPAWN_KEYS_ONLY), and
// nothing is placed. Otherwise, while more keys than worms are left, each of the
// scheme's placed objects takes one: drawn by weight with the placement generator,
// or, with the keys in order, by turns the last, the first and one drawn. A mine
// there gets its fuse (whole seconds, or drawn up to three seconds, or drawn when
// it is set off), an oil drum nothing; the scheme says which, or both by turns.
// The keys are then thinned to one per worm: by turns the last, the first and
// three drawn by weight, each leaving the list, until a draw finds none. Both
// loops count the same turns.
//
// In a Bait & Tackle match, after the placed objects and before the thinning,
// `extras` keys drawn by weight are taken, while more keys than worms are left,
// and returned: for the setup's Sentry Guns on land, its vehicles and its
// mounted guns, which are set down once the match can deliver messages.
[[nodiscard]] std::vector<std::int32_t> seed_spawns(MatchState& match, const SettingsBlock& settings,
                                                    std::int32_t extras);
void seed_spawns(MatchState& match, const SettingsBlock& settings);

}  // namespace wh::sim
