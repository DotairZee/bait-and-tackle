// SPDX-License-Identifier: GPL-3.0-or-later
// The community schemes whose rules the app's bot can keep to, and which of
// them a scheme's settings are plainly those of.
#pragma once

#include <wh/game/schemes/match_scheme.hh>

#include <cstdint>
#include <optional>

namespace wh::game {

// The rules players agree on for a community scheme, which the game knows
// nothing of, that the bot's teams keep to (wh::bot::SchemeRules).
enum class BotRules : std::uint8_t {
    NONE,
    SHOPPER,
    ROPER,
    FORT,
    BNG
};

// The community scheme whose settings `scheme` has, for the two no other
// scheme shares: a Roper's and a BnG's as the leagues play them. A
// Shopper's settings are those of many schemes and a Fort is told by its
// map, so neither is ever named. Nothing is chosen by it: the player does.
[[nodiscard]] std::optional<BotRules> bot_rules_like(const MatchScheme& scheme);

}  // namespace wh::game
