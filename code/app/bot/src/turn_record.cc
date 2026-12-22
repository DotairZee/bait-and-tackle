// SPDX-License-Identifier: GPL-3.0-or-later
// What a worm did in its turn.
#include <wh/bot/turn_record.hh>

#include <wh/bot/match_facts.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace wh::bot {

namespace {

// A launch's bounce with the worm's setting at its highest, in percent.
constexpr std::int32_t FULL_BOUNCE = 60;
constexpr std::int32_t FULL_GRAVITY = 100;

[[nodiscard]] Place whole_place(const sim::EntityBase& entity) {
    return {.x = entity.block.x.whole(), .y = entity.block.y.whole()};
}

// The last object `state`'s match had made: each new one's id is higher.
[[nodiscard]] sim::ObjectId newest_of(const sim::MatchState& state) {
    sim::ObjectId newest = sim::NO_OBJECT;
    for (const auto& node : state.objects) {
        newest = std::max(newest, node.id);
    }

    return newest;
}

// TurnRecord::own_way of `team`: the living worms of its side against the
// others', by the middle of each.
[[nodiscard]] std::int32_t own_way_of(const sim::MatchState& state, std::uint32_t team) {
    std::int64_t own = 0;
    std::int64_t own_count = 0;
    std::int64_t others = 0;
    std::int64_t others_count = 0;
    for (std::uint32_t other = 1; other <= state.data.teams.team_count; ++other) {
        const bool ours = side_of(state, other) == side_of(state, team);
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            const sim::Worm* const worm = worm_of(state, other, slot);
            if (worm != nullptr && health_of(state, other, slot) > 0) {
                (ours ? own : others) += place_of(*worm).x;
                ++(ours ? own_count : others_count);
            }
        }
    }

    if (own_count == 0 || others_count == 0) {
        return 0;
    }

    return own * others_count <= others * own_count ? -1 : 1;
}

}  // namespace

TurnRecord record_of(const sim::MatchState& state, Turn turn) {
    TurnRecord record;
    record.turn = turn;
    record.health = healths(state);
    if (const sim::Worm* const worm = worm_of(state, turn.team, turn.worm); worm != nullptr) {
        record.start = place_of(*worm);
        record.end = record.start;
        record.leftmost = record.start.x;
        record.rightmost = record.start.x;
        record.own_way = own_way_of(state, turn.team);
    }

    return record;
}

void TurnRecord::watch(const sim::MatchState& state, WormState from, std::span<const TurnEvent> told) {
    ++frames;
    const std::size_t before = shots.size();
    for (const TurnEvent& event : told) {
        if (const auto* const used = std::get_if<sim::WeaponUsed>(&event)) {
            if (std::cmp_equal(used->team, turn.team) && std::cmp_equal(used->worm, turn.worm)) {
                shots.push_back({.weapon = used->weapon, .from = from, .frame = frames, .flight = {}});
            }
        } else if (const auto* const taken = std::get_if<sim::CrateCollected>(&event)) {
            if (std::cmp_equal(taken->team, turn.team) && std::cmp_equal(taken->worm, turn.worm)) {
                crates.push_back({.kind = taken->kind, .frame = frames});
            }
        }
    }

    follow(state, shots.size() - before);
    // Once its turn has ended the worm goes where it is thrown, not where
    // its team takes it.
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm != nullptr && playing_team(state) == turn.team) {
        end = place_of(*worm);
        leftmost = std::min(leftmost, end.x);
        rightmost = std::max(rightmost, end.x);
    }
}

// The shots in flight, `fired` of them let go of in the last step. What a
// shot breaks into as it goes off is no shot of the worm's.
void TurnRecord::follow(const sim::MatchState& state, std::size_t fired) {
    if (fired > 0) {
        for (const auto& node : state.objects) {
            const auto* const shot = std::get_if<sim::Projectile>(&node.kind);
            if (shot == nullptr || node.removed || node.id <= newest_ ||
                !std::cmp_equal(shot->block.launch.team, turn.team) ||
                !std::cmp_equal(shot->block.launch.worm, turn.worm)) {
                continue;
            }

            const std::size_t index = shots.size() - 1;
            ShotFired& entry = shots[index];
            if (shot->block.first_shot.fuse_ms == 0) {
                entry.fuse_ms = shot->block.launch.fuse_ms;
            }

            entry.full_bounce = shot->block.first_shot.bounce_percent == 0 && shot->block.launch.bounce >= FULL_BOUNCE;
            entry.low_gravity = state.data.frame.gravity_percent < FULL_GRAVITY;
            entry.flight = {{.x = shot->block.launch.x.whole(), .y = shot->block.launch.y.whole()}};
            entry.from_enemy = nearest(entry.flight.back(), enemies(state, turn.team));
            flying_.push_back({.object = node.id, .shot = index, .x = {}, .y = {}, .rested = 0});
        }
    }

    newest_ = newest_of(state);
    if (flying_.empty()) {
        return;
    }

    const std::vector<Place> others = enemies(state, turn.team);
    std::erase_if(flying_, [this, &state, &others](Flying& flying) {
        const auto* const node = state.objects.find(flying.object);
        const auto* const shot =
            node != nullptr && !node->removed ? std::get_if<sim::Projectile>(&node->kind) : nullptr;
        if (shot == nullptr) {
            return true;
        }

        const sim::EntityBlock& at = shot->entity.block;
        flying.rested = at.x == flying.x && at.y == flying.y ? flying.rested + 1 : 0;
        flying.x = at.x;
        flying.y = at.y;
        ShotFired& entry = shots[flying.shot];
        entry.rested = std::max(entry.rested, flying.rested);
        entry.flight.push_back(whole_place(shot->entity));
        entry.from_enemy = nearest(entry.flight.back(), others);
        return false;
    });
}

std::vector<std::int32_t> lost_since(const TurnRecord& record, const sim::MatchState& state) {
    std::vector<std::int32_t> lost = healths(state);
    for (std::size_t index = 0; index < lost.size() && index < record.health.size(); ++index) {
        lost[index] = record.health[index] - lost[index];
    }

    return lost;
}

}  // namespace wh::bot
