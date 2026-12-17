// SPDX-License-Identifier: GPL-3.0-or-later
// The decision: each frame the computer asks its team, the manager and its
// worm what it needs, then runs the work of the state it is in.
#include <computer/computer.hh>
#include <computer/states.hh>
#include <computer/thinking.hh>
#include <manager/standings.hh>
#include <manager/turn.hh>
#include <match/registry.hh>
#include <teams/team_records.hh>

#include <wh/sim/state/worm_state.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

namespace {

constexpr std::int32_t GIVES_UP = -1;
constexpr std::int32_t WAITS = 0;
constexpr std::int32_t ACTED = 1;

// Where the worm's copy of its roster record starts in its block, and how
// much of it the worm's answer carries.
constexpr std::size_t ROSTER_IN_BLOCK = 0x14;
constexpr std::size_t ROSTER_BYTES = 0x28;
constexpr std::size_t ROSTER_WORD = 10;  // the answer's word it starts at

std::int32_t word(std::uint32_t value) { return static_cast<std::int32_t>(value); }

}  // namespace

// The team's answer: what its worm may still do.
void ask_team(const TeamBlock& team, ComputerAnswer& answer) {
    answer[0] = team.worm_done;
    answer[1] = team.has_turn;
    answer[2] = team.busy;
    answer[3] = team.weapon_choice_open;
    answer[4] = static_cast<std::int32_t>(team.weapon);
    answer[5] = team.ammo_owed;
}

namespace {

// The manager's answer: the turn and the round. The turn's time left is -1
// between turns and 0 while the worm retreats.
void ask_manager(const Manager& manager, const MatchState& match, ComputerAnswer& answer) {
    const ManagerTurnBlock& turn = manager.turn;
    answer[0] = turn.worm_turn_ended != 0 ? 0 : word(turn.team);
    answer[1] = word(turn.round_over);
    answer[2] = round_over(manager, match) ? 1 : 0;
    answer[3] = turn.sudden_death_turns != 0 || turn.sudden_death != 0 ? 1 : 0;
    if (turn.team == 0) {
        answer[4] = -1;
    } else {
        answer[4] = turn.retreat_time_ms != 0 ? 0 : turn.turn_time_left_ms;
    }

    answer[5] = word(turn.retreat_active);
    answer[6] = word(turn.round_time_left_ms);
    answer[7] = word(turn.team);
    answer[8] = word(turn.worm);
    answer[9] = standings_leader(match);
}

}  // namespace

// The worm's answer: its state, aim and power, its shots, and its roster
// record.
void ask_worm(const Worm& worm, ComputerAnswer& answer) {
    const WormBlock& block = worm.block;
    answer[0] = word(block.team);
    answer[1] = word(block.slot);
    answer[2] = worm.entity.block.state;
    answer[3] = block.aim_angle;
    answer[4] = block.weapon_power.raw();
    answer[5] = block.shots;
    answer[6] = block.shot_limit;
    answer[7] = block.rope_used;
    answer[8] = block.rope_flying;
    answer[9] = word(block.knocked_into_flight);

    const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof(WormBlock)>>(block);
    std::array<std::uint8_t, ROSTER_BYTES> roster{};
    std::ranges::copy_n(bytes.begin() + ROSTER_IN_BLOCK, ROSTER_BYTES, roster.begin());
    const auto words = std::bit_cast<std::array<std::int32_t, ROSTER_BYTES / 4>>(roster);
    std::ranges::copy(words, answer.begin() + ROSTER_WORD);
}

namespace {

// The answers, as far as the computer gets this frame: -1 when its team
// has no worm in its turn or that worm is gone or waits to come into the
// match, 0 while the team's worm is done (the manager's and the worm's
// answers keep last frame's), else 1.
std::int32_t refresh(Computer& computer, MatchState& match) {
    ComputerBlock& block = computer.block;
    const std::int32_t worm_number = computer_turn_worm(match, block.team);
    if (worm_number == 0) {
        return GIVES_UP;
    }

    ask_team(match.objects.get<Team>(find_team(match.objects, block.team)).block, block.team_answer);
    if (block.team_answer[0] != 0) {
        return WAITS;
    }

    const ObjectId manager = find_registered(match.objects, 0, RegistryKind::MANAGER);
    ask_manager(match.objects.get<Manager>(manager), match, block.game_answer);
    const ObjectId worm = find_worm(match.objects, block.team, worm_number);
    if (worm == NO_OBJECT) {
        return GIVES_UP;
    }

    ask_worm(match.objects.get<Worm>(worm), block.worm_answer);
    const WormRecord& record =
        worm_record(match, static_cast<std::uint32_t>(block.team), static_cast<std::uint32_t>(worm_number));
    block.revenge_team = word(record.killer_team);
    block.revenge_worm = word(record.killer_slot);
    if (block.worm_answer[2] == static_cast<std::int32_t>(WormState::AWAITING_SPAWN)) {
        return GIVES_UP;
    }

    return ACTED;
}

}  // namespace

// The decision gives -1 when the computer gives up, 0 when it waits this
// frame, else 1. After each change of state it waits ten frames. The work
// of states PLAN and CARRY_OUT, and of those that walk away after firing,
// may pause in their searches, and goes on from there.
Flowed step(DecideFrame& frame, Computer& computer, MatchDelivery& delivery) {
    if (frame.at != 0) {
        switch (static_cast<ComputerState>(computer.block.state)) {
        case ComputerState::PLAN:
            return plan_step(frame, computer, delivery);
        case ComputerState::CARRY_OUT:
            return carry_out_step(frame, computer, delivery);
        default:
            return walk_away_step(frame, computer, delivery);
        }
    }

    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;
    block.command = 0;
    const std::int32_t known = refresh(computer, match);
    if (known != ACTED) {
        return give(known);
    }

    if (block.wait_frames > 0) {
        --block.wait_frames;
        return give(WAITS);
    }

    switch (static_cast<ComputerState>(block.state)) {
    case ComputerState::START:
        start_planning(block);
        break;
    case ComputerState::DONE:
        return give(GIVES_UP);
    case ComputerState::WALK:
        follow_walk(block, match);
        break;
    case ComputerState::PREPARE_SHOT:
        prepare_shot(block, match);
        break;
    case ComputerState::AIM:
        aim(block, match);
        break;
    case ComputerState::CHARGE:
        charge(block, match);
        break;
    case ComputerState::SHOT:
    case ComputerState::LINE_FIRED:
    case ComputerState::STRIKE_FIRED:
    case ComputerState::CLOSE_STRUCK:
        return walk_away_step(frame, computer, delivery);
    case ComputerState::WAIT_STILL:
        wait_still(block);
        break;
    case ComputerState::AIM_LINE:
        aim_line(block, match);
        break;
    case ComputerState::LINE_AIMING:
        line_aiming(block, match);
        break;
    case ComputerState::PLACE_WEAPON:
        place_weapon(block);
        break;
    case ComputerState::PLACE_FACING:
        place_facing(block, match);
        break;
    case ComputerState::PLACED:
        run_from_placed(block, match);
        break;
    case ComputerState::AIM_STRIKE:
        aim_strike(block);
        break;
    case ComputerState::STRIKE_FIRE:
        fire_when_standing(block, match, ComputerState::STRIKE_FIRED);
        break;
    case ComputerState::TARGET:
        choose_target(block);
        break;
    case ComputerState::TARGET_CHOSEN:
        fire_when_standing(block, match, ComputerState::TARGET_FIRED);
        break;
    case ComputerState::TARGET_FIRED:
        target_fired(block, match);
        break;
    case ComputerState::CLOSE_BLOW:
        close_blow(block, match);
        break;
    case ComputerState::CLOSE_FACING:
        close_facing(block, match);
        break;
    case ComputerState::PLAN:
        return plan_step(frame, computer, delivery);
    case ComputerState::CARRY_OUT:
        return carry_out_step(frame, computer, delivery);
    case ComputerState::NEXT_WORM:
        press_next_worm(block);
        break;
    case ComputerState::GIVE_UP:
        give_up(block);
        break;
    default:
        // WA.exe does nothing in a state outside its list.
        break;
    }

    return give(ACTED);
}

}  // namespace wh::sim
