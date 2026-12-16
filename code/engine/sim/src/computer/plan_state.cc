// SPDX-License-Identifier: GPL-3.0-or-later
// State PLAN: the computer decides what to do. In turn it runs from danger,
// climbs out of rising water by teleporting, and arms its worm's position
// lock and waits. Then, for a worm whose planning has just begun, it finds
// where it can go and picks up a crate within reach, or searches for a
// shot; for the same worm again, it carries out its plan, or teleports, or
// walks somewhere better and gives up.
#include <computer/computer.hh>
#include <computer/places.hh>
#include <computer/plans.hh>
#include <computer/states.hh>
#include <computer/thinking.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <world/entities.hh>

#include <wh/ids/weapon.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/message.hh>
#include <wh/sim/state/layer.hh>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace wh::sim {

namespace {

using math::wrapping_abs;
using math::wrapping_sub;

// The decision's answer: it did its state's work.
constexpr std::int32_t ACTED = 1;

// Where the work stands after a search that pauses.
constexpr std::int32_t EVADE_SPOTS = 1;
constexpr std::int32_t CLIMB_POINT = 2;
constexpr std::int32_t SAME_POINT = 3;
constexpr std::int32_t SAME_SPOTS = 4;
constexpr std::int32_t NEW_SPOTS = 5;
constexpr std::int32_t SEARCHED = 6;

// The answers' words it reads.
constexpr std::size_t TEAM_CHOICE_OPEN_WORD = 3;   // the team may still choose its weapon
constexpr std::size_t TEAM_WEAPON_TAKEN_WORD = 5;  // the team took its weapon this turn
constexpr std::size_t GAME_SUDDEN_DEATH_WORD = 3;
constexpr std::size_t GAME_TIME_LEFT_WORD = 4;  // the turn's time left, in milliseconds

// The position lock is armed, then it waits 50 frames.
constexpr std::int32_t LOCK_WAIT_FRAMES = 50;

// It climbs when the water is within five turns' rise of its worm.
constexpr std::int32_t RISING_TURNS = 5;

// Another worm standing on its own: at most 10 pixels across from it and
// 17 above. It backflips and starts again, up to 5 times.
constexpr std::int32_t ON_TOP_ACROSS = 10 * 0x10000;
constexpr std::int32_t ON_TOP_ABOVE = 17 * 0x10000;
constexpr std::int32_t MOST_RESTARTS = 5;
constexpr std::int32_t KEYS_BACKFLIP = 101;

// With its plan made and no plan before, a draw's bit decides whether it
// teleports instead.
constexpr std::uint32_t TELEPORT_BIT = 0x10000;

// It carries out a plan at once with less than 20 seconds left or a skill
// below 50; else it selects the next worm first.
constexpr std::int32_t HURRIED_MS = 20000;
constexpr std::int32_t CARELESS_SKILL = 50;

// A logic version from which the target's third word is 1.
constexpr std::int32_t TARGET_WORD_VERSION = 0x103;

[[nodiscard]] ObjectId turn_worm(MatchState& match, const ComputerBlock& block) {
    return find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
}

[[nodiscard]] std::span<const ComputerSpot> spots_of(const ComputerBlock& block) {
    return {block.spots.data(), static_cast<std::size_t>(block.spot_count)};
}

// Whether a worm stands on its own: one in the standing worms' list, other
// than its own, close across and above it.
[[nodiscard]] bool stood_on(const MatchState& match, ObjectId worm) {
    const EntityBlock& own = entity_of(match, worm)->block;
    for (const ObjectId id : match.world.entities.slots()) {
        if (id == NO_OBJECT || id == worm) {
            continue;
        }

        const EntityBlock& other = entity_of(match, id)->block;
        if (other.layer == Layer::STANDING_WORMS &&
            wrapping_abs(wrapping_sub(own.x.raw(), other.x.raw())) <= ON_TOP_ACROSS &&
            wrapping_sub(own.y.raw(), other.y.raw()) <= ON_TOP_ABOVE && other.y.raw() < own.y.raw()) {
            return true;
        }
    }

    return false;
}

// It selects the next worm, then comes back to `then`.
void next_worm_then(ComputerBlock& block, ComputerState then) {
    block.next_state = static_cast<std::int32_t>(then);
    enter_state(block, ComputerState::NEXT_WORM);
}

// It backflips, waits for its worm to stand still and starts again.
void backflip(ComputerBlock& block) {
    block.next_state = static_cast<std::int32_t>(ComputerState::START);
    block.command = KEYS_BACKFLIP;
    enter_state(block, ComputerState::WAIT_STILL);
}

// It teleports to the 16.16 place: the Teleport, its target there.
void teleport_to(const MatchState& match, ComputerBlock& block, std::int32_t x, std::int32_t y) {
    block.target_y = y >> 16;
    block.target_x = x >> 16;
    block.plan[PLAN_WEAPON] = static_cast<std::int32_t>(std::to_underlying(Weapon::TELEPORT));
    if (match.settings.logic_version >= TARGET_WORD_VERSION) {
        block.target_word = 1;
    } else if (match.setup.team_state_rule == 0) {
        block.target_word = 0;
    }

    enter_state(block, ComputerState::TARGET);
}

// The team may choose a weapon and has not taken one this turn.
[[nodiscard]] bool may_choose(const ComputerBlock& block) {
    return block.team_answer[TEAM_WEAPON_TAKEN_WORD] == 0 && block.team_answer[TEAM_CHOICE_OPEN_WORD] != 0;
}

// A walk to the best of the spots the search found, then `then`. WA.exe
// also gives up when no spot is picked, which cannot be: the search found
// at least one.
void walk_to_best(MatchState& match, ComputerBlock& block, ComputerState then) {
    const ObjectId worm = turn_worm(match, block);
    const std::int32_t index = pick_spot(match, block, worm, spots_of(block), 0, 0, 0);
    static_cast<void>(begin_walk(block, block.spots.at(static_cast<std::size_t>(index)), then));
}

Flowed first_visit(DecideFrame& frame, Computer& computer, MatchDelivery& delivery);

// When the water is near in sudden death, a high place to teleport to.
Flowed climb(DecideFrame& frame, Computer& computer, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    const ComputerBlock& block = computer.block;
    const std::int32_t rise = static_cast<std::int32_t>(match.settings.water_rise_per_turn) * RISING_TURNS;
    if (may_choose(block) && block.game_answer[GAME_SUDDEN_DEATH_WORD] != 0 &&
        wrapping_sub(match.data.frame.water_level, rise) <= (frame.y >> 16)) {
        frame.at = CLIMB_POINT;
        return call(computer, HighPointFrame{});
    }

    return first_visit(frame, computer, delivery);
}

// For a worm whose planning has just begun: once nothing moves, where it
// can go, then a crate within reach or the shot search.
Flowed new_worm(DecideFrame& frame, Computer& computer, MatchDelivery& delivery, std::int32_t current) {
    const MatchState& match = delivery.context();
    computer.block.route_worm = current;
    if (match.data.frame.physics_countdown != 0) {
        return give(ACTED);
    }

    frame.at = NEW_SPOTS;
    return call(computer, FindSpotsFrame{.x = frame.x, .y = frame.y});
}

// The position lock armed first. Then a new worm is planned for; the same
// worm carries out its plan, or teleports, or walks to its best spot.
Flowed first_visit(DecideFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;
    const ObjectId worm = turn_worm(match, block);
    if (block.state_counter == 0) {
        delivery.send(worm, Message{.id = MessageId::ARM_POSITION_LOCK, .sender = delivery.self()});
        block.wait_frames = LOCK_WAIT_FRAMES;
        block.state_counter = 1;
        return give(ACTED);
    }

    const EntityBlock& at = match.objects.get<Worm>(worm).entity.block;
    frame.x = at.x.raw();
    frame.y = at.y.raw();
    const std::int32_t current = computer_turn_worm(match, block.team);
    if (block.planning_worm == 0) {
        block.planning_worm = current;
        return new_worm(frame, computer, delivery, current);
    }

    if (block.planning_worm != current) {
        return new_worm(frame, computer, delivery, current);
    }

    if (block.plan[PLAN_KIND] == 0) {
        if (block.worms_alive == 1) {
            if (stood_on(match, worm) && block.restarts < MOST_RESTARTS) {
                backflip(block);
                ++block.restarts;
                return give(ACTED);
            }
        } else {
            static_cast<void>(draw_match_random(match));
        }
    }

    if (block.plan[PLAN_KIND] != 0) {
        // WA.exe draws and drops a number for a plan that hurts no enemy.
        if (block.plan[PLAN_ENEMY_DAMAGE] == 0 && may_choose(block)) {
            static_cast<void>(step_computer_random(block));
        }

        enter_state(block, ComputerState::CARRY_OUT);
        return give(ACTED);
    }

    if (may_choose(block)) {
        frame.at = SAME_POINT;
        return call(computer, HighPointFrame{});
    }

    frame.at = SAME_SPOTS;
    return call(computer, FindSpotsFrame{.x = frame.x, .y = frame.y});
}

}  // namespace

Flowed plan_step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    switch (frame.at) {
    case 0: {
        const ObjectId worm = turn_worm(match, block);
        const EntityBlock& at = match.objects.get<Worm>(worm).entity.block;
        frame.x = at.x.raw();
        frame.y = at.y.raw();
        if (danger_present(match, worm)) {
            frame.at = EVADE_SPOTS;
            return call(computer, FindSpotsFrame{.x = frame.x, .y = frame.y});
        }

        return climb(frame, computer, delivery);
    }
    case EVADE_SPOTS:
        if (returned(computer) != 0) {
            walk_to_best(match, block, ComputerState::START);
            return give(ACTED);
        }

        return climb(frame, computer, delivery);
    case CLIMB_POINT:
        if (returned(computer) != 0 && computer.run.high_y < frame.y) {
            teleport_to(match, block, computer.run.high_x, computer.run.high_y);
            return give(ACTED);
        }

        return first_visit(frame, computer, delivery);
    case SAME_POINT:
        if (returned(computer) != 0 && (step_computer_random(block) & TELEPORT_BIT) != 0) {
            teleport_to(match, block, computer.run.high_x, computer.run.high_y);
            return give(ACTED);
        }

        frame.at = SAME_SPOTS;
        return call(computer, FindSpotsFrame{.x = frame.x, .y = frame.y});
    case SAME_SPOTS:
        if (returned(computer) != 0) {
            walk_to_best(match, block, ComputerState::GIVE_UP);
        } else {
            enter_state(block, ComputerState::GIVE_UP);
        }

        return give(ACTED);
    case NEW_SPOTS: {
        if (returned(computer) == 0) {
            next_worm_then(block, ComputerState::PLAN);
            return give(ACTED);
        }

        if (const std::optional<std::int32_t> crate = spot_near_crate(match, block); crate.has_value()) {
            if (!begin_walk(block, block.spots.at(static_cast<std::size_t>(crate.value())), ComputerState::START)) {
                backflip(block);
            }

            return give(ACTED);
        }

        if (block.team_answer[TEAM_CHOICE_OPEN_WORD] == 0) {
            next_worm_then(block, ComputerState::PLAN);
            return give(ACTED);
        }

        frame.at = SEARCHED;
        return call(computer, ShotSearchFrame{});
    }
    default:
        if (block.plan[PLAN_KIND] != 0 &&
            (block.game_answer[GAME_TIME_LEFT_WORD] < HURRIED_MS || block.skill < CARELESS_SKILL)) {
            enter_state(block, ComputerState::CARRY_OUT);
        } else {
            next_worm_then(block, ComputerState::PLAN);
        }

        return give(ACTED);
    }
}

}  // namespace wh::sim
