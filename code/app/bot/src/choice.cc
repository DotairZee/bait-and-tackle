// SPDX-License-Identifier: GPL-3.0-or-later
// The plan a drill's turn plays.
#include <wh/bot/choice.hh>

#include <wh/bot/hands.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/sim/checksum/match_checksum.hh>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace wh::bot {

Rehearsed rehearse(const Moment& from, const Plan& plan, Turn turn) {
    Rehearsed done;
    done.rehearsal = std::make_unique<Rehearsal>(from);
    Hands hands(plan, turn);
    // Until a turn starts after the gap between turns, the round's end's
    // last turn too, as the match counts one: what the match is then is
    // what the turn is meant to leave.
    // Or until the manager sees the round over, as the match is compared
    // then too. The turn's instant replay plays in the rehearsal as in the
    // match.
    bool between = false;
    for (std::int32_t frame = 1; frame <= MOST_REHEARSAL_FRAMES; ++frame) {
        done.rehearsal->frame(hands);
        ++done.frames;
        done.hung = done.hung || (turn.team != 0 && !between &&
                                  state_of(done.rehearsal->state(), turn.team, turn.worm) == WormState::BUNGEE);
        const std::uint32_t next_team = playing_team(done.rehearsal->state());
        between = between || next_team == 0;
        done.ended = round_over(done.rehearsal->state());
        if (done.ended || (between && next_team != 0)) {
            break;
        }
    }

    done.after = healths(done.rehearsal->state());
    done.checksum = wh::sim::match_checksum(done.rehearsal->state());
    // At the round's end its worms die after it begins: the turn is judged
    // once the round is over.
    if (done.ended) {
        for (std::int32_t frame = 1; frame <= ROUND_END_FRAMES && done.rehearsal->playing(); ++frame) {
            done.rehearsal->frame(hands);
            ++done.frames;
        }
    }

    done.stopped = hands.stopped();
    return done;
}

Tried choose(const Moment& from, std::span<const Plan> plans, Weapon weapon, Use use, Turn turn) {
    const Before before = before_of(from.state, weapon);
    Tried best;
    std::size_t hung_plans = 0;
    for (std::size_t index = 0; index < plans.size(); ++index) {
        const Rehearsed done = rehearse(from, plans[index], turn);
        const std::int64_t value = judge(weapon, use, before, done.rehearsal->state(), turn) +
                                   (use == Use::BUNGEE && done.hung ? BUNGEE_HUNG : 0);
        hung_plans += done.hung ? 1 : 0;
        if (value > best.value) {
            best = {.plan = index,
                    .value = value,
                    .after = done.after,
                    .checksum = done.checksum,
                    .stopped = done.stopped,
                    .hung = done.hung};
        }
    }

    best.hung_plans = hung_plans;
    return best;
}

std::vector<RopeAim> rope_catches(const Moment& from, Turn turn) {
    std::vector<RopeAim> catches;
    for (const RopeAim at : rope_aims()) {
        auto rehearsal = std::make_unique<Rehearsal>(from);
        Hands hands({.steps = rope_throw(at), .words = {}}, turn);
        for (std::int32_t frame = 1; frame <= MOST_REHEARSAL_FRAMES && !hands.done(); ++frame) {
            rehearsal->frame(hands);
        }

        if (!hands.stopped()) {
            catches.push_back(at);
        }
    }

    return catches;
}

}  // namespace wh::bot
