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
constexpr std::int64_t HUNDREDTHS = 100;

// Whether the team of number `index` + 1 is on the side of `turn`'s.
bool own_side(const Before& before, std::size_t index, Turn turn) {
    return before.sides[index] == before.sides.at(turn.team - 1);
}

// The hundredths its side's own team of number `index` + 1 counts at.
std::int64_t own_weight(const Weights& weights, std::size_t index, Turn turn) {
    return index + 1 == turn.team ? weights.own : weights.allies;
}

// What Hard adds for the enemy worms a turn hurt: HARD_KILLED for each one
// killed, and FINISH_VALUE for each in the share of its health it lost, so a
// worm nearly dead is the one to hit; and as much against for each of the
// side's own, or a worm for a worm would look a good trade. KNOCKED_POINT is
// for the enemy's alone: a worm killed with much of its health left went into
// the water or off the map, the turn Hard is after.
std::int64_t finishing_value(const Before& before, const std::vector<std::int32_t>& after, Turn turn,
                             const Weights& weights) {
    std::int64_t value = 0;
    for (std::size_t index = 0; index < after.size() && index < before.worm_health.size(); ++index) {
        const std::int64_t had = before.worm_health[index];
        if (had <= 0) {
            continue;
        }

        const std::int64_t lost = std::max<std::int64_t>(had - after[index], 0);
        const std::int64_t worth = ((FINISH_VALUE * lost) / had) + (after[index] == 0 ? HARD_KILLED : 0);
        const std::int64_t knocked = after[index] == 0 ? KNOCKED_POINT * had : 0;
        const std::size_t team = index / std::size_t{MOST_WORMS};
        value += own_side(before, team, turn) ? -worth * own_weight(weights, team, turn) / HUNDREDTHS : worth + knocked;
    }

    return value;
}

// What the taste's personality adds for the enemy worms a turn hurt.
std::int64_t fancied_value(const Before& before, const std::vector<std::int32_t>& after, Turn turn,
                           const Taste& taste) {
    std::int64_t value = 0;
    for (std::size_t index = 0; index < after.size() && index < before.worm_health.size(); ++index) {
        const std::size_t team = index / std::size_t{MOST_WORMS};
        const std::size_t worm = (index % std::size_t{MOST_WORMS}) + 1;
        const std::int64_t had = before.worm_health[index];
        if (own_side(before, team, turn) || had <= 0) {
            continue;
        }

        const std::int64_t lost = std::max<std::int64_t>(had - after[index], 0);
        if (taste.personality == Personality::VENGEFUL && team + 1 == taste.grudge.team) {
            value += lost * (worm == taste.grudge.worm ? GRUDGE_POINT : GRUDGE_TEAM_POINT);
        } else if (taste.personality == Personality::KNOCK_OFF_ARTIST && after[index] == 0) {
            value += had * ARTIST_POINT;
        }
    }

    return value;
}

// What the enemy worms near the water are worth to the taste.
std::int64_t pushed_value(const sim::MatchState& after, Turn turn, const Taste& taste) {
    if (taste.personality == Personality::KNOCK_OFF_ARTIST) {
        return ARTIST_DANGER * danger_value(after, turn.team);
    }

    return lethal(taste.difficulty) ? danger_value(after, turn.team) : 0;
}

}  // namespace

Weights weights_of(Personality personality) {
    switch (personality) {
    case Personality::RECKLESS:
        return {.damage = 120, .own = 35, .standing = 30, .crates = 50};
    case Personality::TACTICAL:
        return {.damage = 100, .own = 150, .standing = 200, .crates = 200};
    case Personality::KNOCK_OFF_ARTIST:
        return {.damage = 60, .own = 100, .standing = 100, .crates = 100};
    case Personality::BALANCED:
    case Personality::VENGEFUL:
        break;
    }

    return {};
}

[[nodiscard]] Before before_of(const wh::sim::MatchState& state, Weapon weapon) {
    return {.sides = sides_of(state),
            .health = healths(state),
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
        value += own_side(before, index, turn) ? -20 * lost : 10 * lost;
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

bool reasonable_attack(std::span<const std::int32_t> before, std::span<const std::int32_t> after,
                       std::span<const std::size_t> sides, Turn turn) {
    std::int64_t enemies_lost = 0;
    std::int64_t own_lost = 0;
    bool own_left = false;
    bool enemy_left = false;
    for (std::size_t index = 0; index < before.size() && index < after.size(); ++index) {
        const bool own = sides[index] == sides[turn.team - 1];
        (own ? own_lost : enemies_lost) += before[index] - after[index];
        (own ? own_left : enemy_left) |= after[index] > 0;
    }

    return enemies_lost >= REASONABLE_DAMAGE && enemies_lost > own_lost && (own_left || !enemy_left);
}

std::int64_t near_miss_value(std::int32_t closest) {
    return std::max<std::int64_t>(NEAR_MISS_VALUE - (std::max(closest, 0) / NEAR_MISS_PIXELS), 0);
}

std::int64_t judge_turn(Weapon weapon, const Before& before, const sim::MatchState& after, Turn turn,
                        const Taste& taste) {
    const Weights weights = weights_of(taste.personality);
    const std::vector<std::int32_t> health = healths(after);
    const std::vector<std::int32_t> alive = alive_worms(after);
    std::int64_t value = ammo_of(after, weapon) < before.ammo ? -SPENT_VALUE : 0;
    std::int32_t enemies_left = 0;
    std::int32_t own_left = 0;
    bool hurt = false;
    for (std::size_t index = 0; index < health.size() && index < before.health.size(); ++index) {
        const bool own = own_side(before, index, turn);
        const std::int64_t lost = before.health[index] - health[index];
        const std::int64_t killed = before.alive[index] - alive[index];
        value += own ? -((OWN_POINT * lost) + (OWN_KILLED * killed)) * own_weight(weights, index, turn) / HUNDREDTHS
                     : (ENEMY_POINT * lost * weights.damage / HUNDREDTHS) + (ENEMY_KILLED * killed);
        hurt = hurt || (!own && (lost > 0 || killed > 0));
        (own ? own_left : enemies_left) += alive[index];
    }

    // During the team's turn only its worms take crates.
    value += CRATE_VALUE * std::max(crates_taken(after) - before.crates_taken, 0) * weights.crates / HUNDREDTHS;

    value += enemies_left == 0 ? SIDE_GONE : 0;
    value -= own_left == 0 ? SIDE_GONE : 0;
    const bool hard = lethal(taste.difficulty);
    const std::vector<std::int32_t> worms = worm_healths(after);
    value += hard ? finishing_value(before, worms, turn, weights) : 0;
    value += fancied_value(before, worms, turn, taste) + pushed_value(after, turn, taste);

    // What Bait & Tackle's weapons left on the land will do: a Sentry Gun
    // or a Black Hole set where the enemy stands is no wasted attack.
    const std::vector<sim::BtHazard> hazards = sim::bt_hazards(after);
    const std::int64_t hazard = hazard_value(after, hazards, turn.team);
    value += hazard;
    hurt = hurt || ((weapon == Weapon::SENTRY_GUN || weapon == Weapon::BLACK_HOLE_GRENADE) && hazard > 0);

    // A turn that attacked is over for its worm: it stands where the enemy
    // sees it least. One that did not wants a shot next turn, and so does one
    // that hurt nobody once the team's turns get nowhere.
    const bool wants_shot = !hurt && (taste.lull.turns > 1 || !attacks_with(weapon));
    // Hard cares half as much where its worm stands after a turn that hurt the
    // enemy, but not less about getting within reach of it.
    const std::int64_t weighed =
        (shelter_value(after, turn) + (wants_shot ? setup_value(after, turn) : 0)) * weights.standing / HUNDREDTHS;
    value += hard && hurt ? weighed / 2 : weighed;
    value += hurt ? distance_value(after, turn) : way_value(after, turn, taste.lull);
    value -= attacks_with(weapon) && !hurt ? WASTED_VALUE : 0;
    return value;
}

std::int64_t way_value(const sim::MatchState& after, Turn turn, const Lull& lull) {
    const std::int64_t approach = approach_value(after, turn);
    // One turn that hurt nobody is no lull yet.
    const std::int64_t turns = std::clamp(lull.turns - 1, 0, PATIENCE_TURNS);
    const sim::Worm* const worm = worm_of(after, turn.team, turn.worm);
    if (lull.turns == 0 || worm == nullptr || health_of(after, turn.team, turn.worm) <= 0) {
        return approach;
    }

    const bool stood = std::ranges::any_of(
        lull.stood, [at = place_of(*worm)](Place place) { return distance(at, place) < STOOD_NEAR; });
    const std::int64_t place = setup_value(after, turn) > 0 ? turns * PATIENCE_SHOT : stood ? -STOOD_VALUE : 0;
    return approach + (approach * turns / 2) + place;
}

}  // namespace wh::bot
