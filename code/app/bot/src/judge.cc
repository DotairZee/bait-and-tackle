// SPDX-License-Identifier: GPL-3.0-or-later
// What a plan did, judged by the match it left.
#include <wh/bot/judge.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/position.hh>
#include <wh/sim/checksum/match_checksum.hh>
#include <wh/sim/state/bt_hazards.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace wh::bot {

namespace {

constexpr std::int64_t ENEMY_POINT = 10;
constexpr std::int64_t ENEMY_KILLED = 400;
constexpr std::int64_t SIDE_GONE = 3000;
constexpr std::int64_t PIXELS_A_POINT = 10;

// What Hard adds for the enemy worms a turn hurt: HARD_KILLED for each one
// killed, and FINISH_VALUE for each in the share of its health it lost, so a
// worm nearly dead is the one to hit.
std::int64_t finishing_value(const Before& before, const std::vector<std::int32_t>& after, Turn turn) {
    std::int64_t value = 0;
    for (std::size_t index = 0; index < after.size() && index < before.worm_health.size(); ++index) {
        const std::int64_t had = before.worm_health[index];
        if ((index / std::size_t{MOST_WORMS}) + 1 == turn.team || had <= 0) {
            continue;
        }

        const std::int64_t lost = std::max<std::int64_t>(had - after[index], 0);
        value += (FINISH_VALUE * lost) / had;
        value += after[index] == 0 ? HARD_KILLED : 0;
    }

    return value;
}

}  // namespace

[[nodiscard]] Before before_of(const wh::sim::MatchState& state, Weapon weapon) {
    return {.health = healths(state),
            .alive = alive_worms(state),
            .worm_health = worm_healths(state),
            .landscape = wh::sim::landscape_checksum(state.landscape),
            .mines = mines(state).size(),
            .ammo = ammo_of(state, weapon),
            .crates = crate_ids(state),
            .crates_taken = crates_taken(state)};
}

[[nodiscard]] std::int64_t judge(Weapon weapon, Use use, const Before& before, const wh::sim::MatchState& after,
                                 Turn turn) {
    const std::vector<std::int32_t> now = healths(after);
    std::int64_t value = ammo_of(after, weapon) < before.ammo ? USED_VALUE : 0;
    for (std::size_t index = 0; index < now.size(); ++index) {
        const std::int32_t lost = before.health[index] - now[index];
        value += index + 1 == turn.team ? -20 * lost : 10 * lost;
    }

    const std::vector<Place> others = enemies(after, turn.team);
    switch (use) {
    case Use::TELEPORT:
    case Use::ROPE:
    case Use::BLOWTORCH:
    case Use::JET_PACK:
    case Use::BUNGEE:
    case Use::PARACHUTE:
        if (const wh::sim::Worm* const worm = worm_of(after, turn.team, turn.worm);
            worm != nullptr && health_of(after, turn.team, turn.worm) > 0) {
            value -= nearest({.x = worm->entity.block.x.whole(), .y = worm->entity.block.y.whole()}, others);
        }

        break;
    case Use::MINE: {
        const std::vector<Place> laid = mines(after);
        std::int32_t best = 100'000;
        for (const Place mine : laid) {
            best = std::min(best, nearest(mine, others));
        }

        // A mine laid and still lying counts by how near it lies to an
        // enemy worm; one that went off is counted by its damage alone.
        value -= laid.size() > before.mines ? best : 1000;
        break;
    }
    case Use::GIRDER:
        value += wh::sim::landscape_checksum(after.landscape) != before.landscape ? 500 : 0;
        break;
    case Use::FROM_CRATE: {
        // A crate taken is worth something; one known to hold the item, a
        // good deal more.
        const auto left = crate_ids(after);
        for (const CrateId& crate : before.crates) {
            if (std::ranges::find(left, crate) == left.end()) {
                value += crate.weapon == weapon ? 2000 : 500;
            }
        }

        break;
    }
    case Use::CHARGED:
    case Use::DOUBLED:
    case Use::HOMING:
    case Use::SHOT:
    case Use::PLACED:
    case Use::FLIER:
    case Use::TARGETED:
    case Use::IN_PLACE:
        break;
    }

    return value;
}

bool reasonable_attack(std::span<const std::int32_t> before, std::span<const std::int32_t> after, Turn turn) {
    std::int64_t enemies_lost = 0;
    std::int64_t own_lost = 0;
    for (std::size_t index = 0; index < before.size() && index < after.size(); ++index) {
        (index + 1 == turn.team ? own_lost : enemies_lost) += before[index] - after[index];
    }

    return enemies_lost >= REASONABLE_DAMAGE && enemies_lost > own_lost;
}

std::int64_t near_miss_value(std::int32_t closest) {
    return std::max<std::int64_t>(NEAR_MISS_VALUE - (std::max(closest, 0) / NEAR_MISS_PIXELS), 0);
}

std::int64_t judge_turn(Weapon weapon, const Before& before, const sim::MatchState& after, Turn turn, Judging judging,
                        Difficulty difficulty) {
    const std::vector<std::int32_t> health = healths(after);
    const std::vector<std::int32_t> alive = alive_worms(after);
    std::int64_t value = ammo_of(after, weapon) < before.ammo ? -SPENT_VALUE : 0;
    std::int32_t enemies_left = 0;
    std::int32_t own_left = 0;
    bool hurt = false;
    for (std::size_t index = 0; index < health.size() && index < before.health.size(); ++index) {
        const bool own = index + 1 == turn.team;
        const std::int64_t lost = before.health[index] - health[index];
        const std::int64_t killed = before.alive[index] - alive[index];
        value += own ? -(OWN_POINT * lost) - (OWN_KILLED * killed) : (ENEMY_POINT * lost) + (ENEMY_KILLED * killed);
        hurt = hurt || (!own && (lost > 0 || killed > 0));
        (own ? own_left : enemies_left) += alive[index];
    }

    // During the team's turn only its worms take crates.
    value += CRATE_VALUE * std::max(crates_taken(after) - before.crates_taken, 0);

    value += enemies_left == 0 ? SIDE_GONE : 0;
    value -= own_left == 0 ? SIDE_GONE : 0;
    const bool hard = difficulty == Difficulty::HARD;
    if (hard) {
        value += finishing_value(before, worm_healths(after), turn) + danger_value(after, turn.team);
    }

    // What Bait & Tackle's weapons left on the land will do: a Sentry Gun
    // or a Black Hole set where the enemy stands is no wasted attack.
    const std::vector<sim::BtHazard> hazards = sim::bt_hazards(after);
    const std::int64_t hazard = hazard_value(after, hazards, turn.team);
    value += hazard;
    hurt = hurt || ((weapon == Weapon::SENTRY_GUN || weapon == Weapon::BLACK_HOLE_GRENADE) && hazard > 0);

    if (judging == Judging::POSITION) {
        // Hard cares half as much where its worm stands, but not less about
        // getting within reach of the enemy.
        const std::int64_t approach = approach_value(after, turn);
        value += hard ? ((position_value(after, turn) - approach) / 2) + approach : position_value(after, turn);
        value -= attacks_with(weapon) && !hurt ? WASTED_VALUE : 0;
        return value;
    }

    if (const sim::Worm* const worm = worm_of(after, turn.team, turn.worm);
        worm != nullptr && health_of(after, turn.team, turn.worm) > 0 && enemies_left > 0) {
        value -= nearest(place_of(*worm), enemies(after, turn.team)) / PIXELS_A_POINT;
    }

    return value;
}

}  // namespace wh::bot
