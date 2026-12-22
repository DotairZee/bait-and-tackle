// SPDX-License-Identifier: GPL-3.0-or-later
// The turns that got nowhere, counted as the next one starts.
#include <wh/bot/lull.hh>

#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace wh::bot {

void Lulls::note(const sim::MatchState& state, Turn next) {
    std::vector<std::int32_t> health = healths(state);
    lulls_.resize(std::max(lulls_.size(), health.size()));
    const std::size_t played = std::size_t{before_.team} - 1;
    if (before_.team != 0 && played < lulls_.size() && health_.size() == health.size()) {
        const std::vector<std::size_t> sides = sides_of(state);
        std::int32_t lost = 0;
        for (std::size_t team = 0; team < health.size(); ++team) {
            lost += sides[team] == sides[played] ? 0 : std::max(health_[team] - health[team], 0);
        }

        Lull& lull = lulls_[played];
        if (lost >= REASONABLE_DAMAGE) {
            lull = {};
        } else {
            ++lull.turns;
            const sim::Worm* const worm = worm_of(state, before_.team, before_.worm);
            if (worm != nullptr && health_of(state, before_.team, before_.worm) > 0 &&
                setup_value(state, before_) == 0) {
                lull.stood.push_back(place_of(*worm));
            }

            if (lull.stood.size() > MOST_STOOD) {
                lull.stood.erase(lull.stood.begin());
            }
        }
    }

    before_ = next;
    health_ = std::move(health);
}

Lull Lulls::of(std::uint32_t team) const { return team >= 1 && team <= lulls_.size() ? lulls_[team - 1] : Lull{}; }

}  // namespace wh::bot
