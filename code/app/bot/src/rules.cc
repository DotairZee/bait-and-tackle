// SPDX-License-Identifier: GPL-3.0-or-later
// The rules players agree on for a scheme, kept or broken by a turn.
#include <wh/bot/rules.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/match_facts.hh>
#include <wh/ids/teams.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/match_setup.hh>
#include <wh/sim/state/weapon_def.hh>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <utility>
#include <variant>

namespace wh::bot {

namespace {

// The sides alive that make a rule of whom to hurt apply.
constexpr std::size_t TARGET_SIDES = 3;
// The sides a match has at most, one for each team of a wide match.
constexpr std::size_t MOST_SIDES = ids::TEAM_COLOURS;

// The health of each side as the turn of `record` began.
[[nodiscard]] std::array<std::int32_t, MOST_SIDES> side_healths(const TurnRecord& record,
                                                                const sim::MatchState& state) {
    std::array<std::int32_t, MOST_SIDES> sides{};
    for (std::size_t index = 0; index < record.health.size(); ++index) {
        sides.at(side_of(state, static_cast<std::uint32_t>(index + 1))) += record.health[index];
    }

    return sides;
}

// On the rope or under the parachute.
[[nodiscard]] bool hangs(WormState state) { return state == WormState::NINJA_ROPE || state == WormState::PARACHUTE; }

// The attacks among the turn's shots, in their order. The Blow Torch and the
// Pneumatic Drill move the worm unless they hurt an enemy.
[[nodiscard]] std::vector<const ShotFired*> attacks_of(const TurnRecord& record, bool hurt) {
    std::vector<const ShotFired*> attacks;
    for (const ShotFired& shot : record.shots) {
        const bool digs = shot.weapon == Weapon::BLOW_TORCH || shot.weapon == Weapon::PNEUMATIC_DRILL;
        if (is_attack(shot.weapon) || (digs && hurt)) {
            attacks.push_back(&shot);
        }
    }

    return attacks;
}

// Whether the worm crossed the middle, or went on past where it stood across
// it already.
[[nodiscard]] bool crossed(const sim::MatchState& state, const TurnRecord& record) {
    const std::int32_t middle = state.setup.map_width / 2;
    if (record.own_way == 0) {
        return false;
    }

    return record.own_way < 0 ? record.rightmost > std::max(middle, record.start.x)
                              : record.leftmost < std::min(middle, record.start.x);
}

// How far `place` is from the line through `from` and `to`, times that
// line's length.
[[nodiscard]] std::int64_t off_line(Place from, Place to, Place place) {
    const std::int64_t across = to.x - from.x;
    const std::int64_t down = to.y - from.y;
    return std::abs((across * (place.y - from.y)) - (down * (place.x - from.x)));
}

[[nodiscard]] bool flew_straight(const ShotFired& shot) {
    if (shot.flight.size() < 2 || shot.from_enemy > AIMED_AT) {
        return false;
    }

    const Place from = shot.flight.front();
    const Place to = shot.flight.back();
    const std::int64_t across = to.x - from.x;
    const std::int64_t down = to.y - from.y;
    const std::int64_t squared = (across * across) + (down * down);
    return std::ranges::all_of(shot.flight,
                               [&](Place place) { return off_line(from, to, place) * STRAIGHT_SHARE <= squared; });
}

[[nodiscard]] std::optional<Breach> shot_breach(const RuleSet& rules, const ShotFired& shot,
                                                const sim::MatchState& after) {
    const sim::WeaponDef& weapon = sim::weapon_def(after.setup, shot.weapon);
    if (rules.from_rope && !hangs(shot.from) && usable_hanging(after, shot.weapon)) {
        return Breach::NOT_FROM_ROPE;
    }

    if (weapon.aim_style != sim::AimStyle::AIMED) {
        return std::nullopt;
    }

    if (rules.no_straight_bazooka && sim::aimed_type(weapon) == sim::AimedType::BAZOOKA && flew_straight(shot)) {
        return Breach::STRAIGHT_BAZOOKA;
    }

    if (sim::aimed_type(weapon) != sim::AimedType::THROWN || !shot.fuse_ms) {
        return std::nullopt;
    }

    if (rules.no_sitters && shot.rested >= SITTER_FRAMES) {
        return Breach::SITTER;
    }

    const bool too_long =
        rules.longest_fuse_ms > 0 && *shot.fuse_ms > rules.longest_fuse_ms && !shot.low_gravity && !shot.full_bounce;
    return *shot.fuse_ms < rules.shortest_fuse_ms || too_long ? std::optional(Breach::FUSE) : std::nullopt;
}

// Whether the turn hurt enemies, but none of those the rules ask it to.
[[nodiscard]] bool missed_target(const RuleSet& rules, const TurnRecord& record, const sim::MatchState& after) {
    const std::vector<std::int32_t> lost = lost_since(record, after);
    const std::vector<std::uint32_t> fair = fair_targets(rules, record, after);
    const std::size_t own = side_of(after, record.turn.team);
    bool hurt = false;
    for (std::size_t index = 0; index < lost.size(); ++index) {
        const auto team = static_cast<std::uint32_t>(index + 1);
        if (lost[index] <= 0 || side_of(after, team) == own) {
            continue;
        }

        if (std::ranges::contains(fair, team)) {
            return false;
        }

        hurt = true;
    }

    return hurt;
}

}  // namespace

RuleSet rules_of(SchemeRules scheme) {
    // A BnG grenade's fuse: no one second, and no five without low gravity or
    // full bounce.
    constexpr std::int32_t BNG_SHORTEST_MS = 2000;
    constexpr std::int32_t BNG_LONGEST_MS = 4000;
    switch (scheme) {
    case SchemeRules::SHOPPER:
        return {.crate = CrateFirst::WEAPON, .from_rope = true, .target = Target::LEADER};
    case SchemeRules::ROPER:
        return {.crate = CrateFirst::HEALTH, .from_rope = true};
    case SchemeRules::FORT:
        return {.own_side = true};
    case SchemeRules::BNG:
        return {.own_side = true,
                .no_sitters = true,
                .no_straight_bazooka = true,
                .no_close_teleport = true,
                .shortest_fuse_ms = BNG_SHORTEST_MS,
                .longest_fuse_ms = BNG_LONGEST_MS};
    case SchemeRules::NONE:
        break;
    }

    return {};
}

bool is_attack(Weapon weapon) { return attacks_with(weapon) || weapon == Weapon::MINE; }

bool usable_hanging(const sim::MatchState& state, Weapon weapon) {
    const sim::WeaponDef& definition = sim::weapon_def(state.setup, weapon);
    switch (definition.aim_style) {
    case sim::AimStyle::AIMED:
        return sim::firing_mode(definition) == sim::FiringMode::CHARGED;
    case sim::AimStyle::PLACED:
    case sim::AimStyle::TARGETED:
        return true;
    case sim::AimStyle::IN_PLACE:
        switch (sim::in_place_type(definition)) {
        case sim::InPlaceType::NUCLEAR_BOMB:
        case sim::InPlaceType::EARTH_QUAKE:
        case sim::InPlaceType::SCALES:
        case sim::InPlaceType::ARMAGEDDON:
            return true;
        default:
            return false;
        }
    default:
        return false;
    }
}

bool asked_for(CrateFirst first, sim::CrateKind kind) {
    switch (first) {
    case CrateFirst::WEAPON:
        return kind == sim::CrateKind::WEAPON || kind == sim::CrateKind::UTILITY || kind == sim::CrateKind::WEAPONS;
    case CrateFirst::HEALTH:
        return kind == sim::CrateKind::HEALTH;
    case CrateFirst::NOT_ASKED:
        break;
    }

    return false;
}

std::vector<Place> crates_asked_for(const sim::MatchState& state, CrateFirst first) {
    std::vector<Place> places;
    for (const auto& node : state.objects) {
        if (const auto* const crate = std::get_if<sim::Crate>(&node.kind);
            crate != nullptr && !node.removed && asked_for(first, crate->block.contents.kind)) {
            places.push_back({.x = crate->entity.block.x.whole(), .y = crate->entity.block.y.whole()});
        }
    }

    return places;
}

bool owes_crate(const RuleSet& rules, const TurnRecord& record) {
    return rules.crate != CrateFirst::NOT_ASKED &&
           std::ranges::none_of(record.crates,
                                [&rules](const CrateTaken& taken) { return asked_for(rules.crate, taken.kind); });
}

bool may_attack(const RuleSet& rules, const TurnRecord& record, const sim::MatchState& state, Weapon weapon,
                bool hanging) {
    return !owes_crate(rules, record) && (!rules.from_rope || hanging || !usable_hanging(state, weapon));
}

std::vector<std::uint32_t> fair_targets(const RuleSet& rules, const TurnRecord& record, const sim::MatchState& state) {
    const std::array<std::int32_t, MOST_SIDES> sides = side_healths(record, state);
    const std::size_t own = side_of(state, record.turn.team);
    const bool ruled = rules.target != Target::ANYONE &&
                       std::cmp_greater_equal(
                           std::ranges::count_if(sides, [](std::int32_t health) { return health > 0; }), TARGET_SIDES);
    std::int32_t most = 0;
    std::int32_t least = std::numeric_limits<std::int32_t>::max();
    for (std::size_t side = 0; side < sides.size(); ++side) {
        if (sides.at(side) > 0) {
            most = side == own ? most : std::max(most, sides.at(side));
            least = std::min(least, sides.at(side));
        }
    }

    std::vector<std::uint32_t> fair;
    for (std::uint32_t team = 1; team <= record.health.size(); ++team) {
        const std::size_t side = side_of(state, team);
        const std::int32_t health = sides.at(side);
        if (side != own && health > 0 &&
            (!ruled || (rules.target == Target::LEADER ? health == most : health > least))) {
            fair.push_back(team);
        }
    }

    return fair;
}

std::vector<Place> fair_places(const RuleSet& rules, const TurnRecord& record, const sim::MatchState& state) {
    std::vector<Place> places;
    for (const std::uint32_t team : fair_targets(rules, record, state)) {
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            const sim::Worm* const worm = worm_of(state, team, slot);
            if (worm != nullptr && health_of(state, team, slot) > 0) {
                places.push_back(place_of(*worm));
            }
        }
    }

    return places;
}

std::optional<Breach> breach(const RuleSet& rules, const TurnRecord& record, const sim::MatchState& after) {
    const std::vector<std::int32_t> lost = lost_since(record, after);
    bool hurt = false;
    for (std::size_t index = 0; index < lost.size(); ++index) {
        hurt = hurt || (index + 1 != record.turn.team && lost[index] > 0);
    }

    const std::vector<const ShotFired*> attacks = attacks_of(record, hurt);
    if (rules.crate != CrateFirst::NOT_ASKED && !attacks.empty() &&
        std::ranges::none_of(record.crates, [&](const CrateTaken& taken) {
            return asked_for(rules.crate, taken.kind) && taken.frame < attacks.front()->frame;
        })) {
        return Breach::NO_CRATE;
    }

    if (rules.own_side && crossed(after, record)) {
        return Breach::OVER_THE_MIDDLE;
    }

    const std::vector<Place> others = enemies(after, record.turn.team);
    if (rules.no_close_teleport && nearest(record.end, others) <= CLOSE_TELEPORT &&
        std::ranges::contains(record.shots, Weapon::TELEPORT, &ShotFired::weapon)) {
        return Breach::CLOSE_TELEPORT;
    }

    for (const ShotFired* const attack : attacks) {
        if (const std::optional<Breach> broken = shot_breach(rules, *attack, after)) {
            return broken;
        }
    }

    if (!attacks.empty() && rules.target != Target::ANYONE && missed_target(rules, record, after)) {
        return rules.target == Target::LEADER ? Breach::NOT_THE_LEADER : Breach::ONLY_THE_LAST;
    }

    return std::nullopt;
}

}  // namespace wh::bot
