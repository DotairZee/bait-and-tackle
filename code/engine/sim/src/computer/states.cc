// SPDX-License-Identifier: GPL-3.0-or-later
#include <computer/states.hh>

#include <computer/computer.hh>
#include <computer/plans.hh>
#include <match/registry.hh>
#include <weapons/traits.hh>

#include <wh/math/wrapping.hh>
#include <wh/sim/state/worm_state.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

namespace {

constexpr std::int32_t STATE_WAIT_FRAMES = 10;
constexpr std::int32_t MOST_FAILURES = 5;  // walks that may fail in a turn before it gives up

// The keys of a step (computer.cc's table).
constexpr std::int32_t KEYS_END_TURN = 100;
constexpr std::int32_t KEYS_FACE_LEFT = 102;
constexpr std::int32_t KEYS_FACE_RIGHT = 103;
constexpr std::int32_t KEYS_FIRE = 104;
constexpr std::int32_t KEYS_FIRE_RELEASED = 105;
constexpr std::int32_t KEYS_TAP_FIRE = 106;
constexpr std::int32_t KEYS_SET_FUSE = 107;
constexpr std::int32_t KEYS_SELECT_WEAPON = 108;
constexpr std::int32_t KEYS_SELECT_AND_SET_FUSE = 109;
constexpr std::int32_t KEYS_SELECT_AND_TARGET = 110;
constexpr std::int32_t KEYS_NEXT_WORM = 111;
constexpr std::int32_t KEYS_AIM_UP = 112;
constexpr std::int32_t KEYS_AIM_DOWN = 113;

// How far a shot strays: a draw's middle 16 bits, less half their range,
// times (100 - skill), over 800.
constexpr std::int32_t STRAY_CENTRE = 0x8000;
constexpr std::int32_t STRAY_DIVISOR = 800;
constexpr std::int32_t MOST_SKILL = 100;

constexpr std::int32_t HIGHEST_AIM = 0x10000;
constexpr std::int32_t LEAST_POWER = 0x1999;  // a tenth
constexpr std::int32_t MOST_POWER = 0x10000;
constexpr std::int32_t POWER_STEP = 0x369;    // the power is a whole number of these

// A strike's target strays across by (100 - skill) times a draw's middle
// 16 bits, less half their range, twice: up to (100 - skill) pixels.
constexpr std::int32_t STRIKE_STRAY_FACTOR = 2;

// A placed weapon's fuse.
constexpr std::int32_t PLACED_FUSE_SECONDS = 5;

// A fuse's frames to whole seconds, 1 to 5.
constexpr std::int32_t FRAMES_A_SECOND = 50;
constexpr std::int32_t SHORTEST_FUSE = 1;
constexpr std::int32_t LONGEST_FUSE = 5;

constexpr std::size_t WORM_STATE_WORD = 2;
constexpr std::size_t WORM_AIM_WORD = 3;
constexpr std::size_t WORM_POWER_WORD = 4;
constexpr std::size_t TEAM_WEAPON_WORD = 4;

std::int32_t state_of(ComputerState state) { return static_cast<std::int32_t>(state); }

std::int32_t draw(ComputerBlock& block) {
    return static_cast<std::int32_t>((step_computer_random(block) >> 8) & 0xFFFFU) - STRAY_CENTRE;
}

std::int32_t strayed(std::int32_t value, std::int32_t draw, std::int32_t skill) {
    return math::wrapping_add(value, draw * (MOST_SKILL - skill) / STRAY_DIVISOR);
}

// The aim rounded down to a multiple of 0x200: kept in its low 25 bits,
// shifted up by 7 and back by 16 (both wrapping), then up by 16 and down by
// 7.
std::int32_t rounded_aim(std::int32_t aim) {
    const auto raised = static_cast<std::int32_t>(static_cast<std::uint32_t>(aim) << 7U);
    const auto whole = static_cast<std::int32_t>(static_cast<std::uint32_t>(raised >> 16) << 16U);
    return whole / 128;
}

// Its worm, as it is now.
ComputerAnswer worm_now(const ComputerBlock& block, MatchState& match) {
    ComputerAnswer answer{};
    const ObjectId worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
    ask_worm(match.objects.get<Worm>(worm), answer);
    return answer;
}

// Its team, as it is now.
ComputerAnswer team_now(const ComputerBlock& block, MatchState& match) {
    ComputerAnswer answer{};
    ask_team(match.objects.get<Team>(find_team(match.objects, block.team)).block, answer);
    return answer;
}

// Whether its worm, as it is now, walks, turns and aims.
bool stands(const ComputerBlock& block, MatchState& match) {
    return worm_can_act(worm_now(block, match)[WORM_STATE_WORD]);
}

// The key that turns the worm the way the plan's word `facing_word` says,
// once: true when it is pressed.
bool turning(ComputerBlock& block, std::size_t facing_word) {
    const std::int32_t facing = block.plan[facing_word];
    if (facing == 0) {
        return false;
    }

    block.plan[facing_word] = 0;
    block.command = facing >= 0 ? KEYS_FACE_RIGHT : KEYS_FACE_LEFT;
    return true;
}

// The key that moves the worm's aim toward `angle`: true when it is
// pressed, false when the aim is there.
bool aiming(ComputerBlock& block, std::int32_t angle, std::int32_t aim) {
    if (angle == aim) {
        return false;
    }

    block.command = angle < aim ? KEYS_AIM_DOWN : KEYS_AIM_UP;
    return true;
}

// The weapon key when the team's weapon in hand is not the plan's.
void choose_weapon(ComputerBlock& block, MatchState& match) {
    if (team_now(block, match)[TEAM_WEAPON_WORD] != block.plan[PLAN_WEAPON]) {
        block.command = KEYS_SELECT_WEAPON;
    }
}

}  // namespace

bool worm_can_act(std::int32_t state) {
    switch (static_cast<WormState>(state)) {
    case WormState::IDLE:
    case WormState::WALKING:
    case WormState::AIMING:
    case WormState::STUCK:
    case WormState::IDLE_BLOCKED:
        return true;
    default:
        return false;
    }
}

void enter_state(ComputerBlock& block, ComputerState state) {
    block.state_counter = 0;
    block.wait_frames = STATE_WAIT_FRAMES;
    block.state = state_of(state);
}

// State START: the plan is forgotten, unless walks failed too often this
// turn, when it gives up.
void start_planning(ComputerBlock& block) {
    block.wait_frames = STATE_WAIT_FRAMES;
    if (block.failures > MOST_FAILURES) {
        block.state_counter = 0;
        block.state = state_of(ComputerState::GIVE_UP);
        return;
    }

    block.plan[PLAN_KIND] = 0;
    block.route_worm = 0;
    block.planning_worm = 0;
    block.state_counter = 0;
    block.state = state_of(ComputerState::PLAN);
}

// State WAIT_STILL: once the worm is idle, the state it waited for.
void wait_still(ComputerBlock& block) {
    block.command = 0;
    const auto state = static_cast<WormState>(block.worm_answer[WORM_STATE_WORD]);
    if (state != WormState::IDLE && state != WormState::IDLE_BLOCKED) {
        return;
    }

    block.state_counter = 0;
    block.wait_frames = STATE_WAIT_FRAMES;
    if (block.next_state == state_of(ComputerState::CHARGE)) {
        block.unknown_2 = 0;
    }

    block.state = block.next_state;
}

// State NEXT_WORM: the worm select key, then the state it was sent from.
void press_next_worm(ComputerBlock& block) {
    block.command = KEYS_NEXT_WORM;
    block.state_counter = 0;
    block.wait_frames = STATE_WAIT_FRAMES;
    block.state = block.next_state;
    if (block.next_state == state_of(ComputerState::CHARGE)) {
        block.unknown_2 = 0;
    }
}

// State GIVE_UP: the turn ends, and the thinking.
void give_up(ComputerBlock& block) {
    block.command = KEYS_END_TURN;
    enter_state(block, ComputerState::DONE);
}

// State TARGET: the weapon and the cursor's target.
void choose_target(ComputerBlock& block) {
    block.command = KEYS_SELECT_AND_TARGET;
    enter_state(block, ComputerState::TARGET_CHOSEN);
}

// State PREPARE_SHOT: the planned aim and power stray by the computer's
// skill, two draws of its generator; the aim is then a multiple of 0x200
// from straight down to straight up, the power a multiple of 0x369 from a
// tenth to full. The weapon is chosen unless it is in hand, and a weapon
// with a fuse has its fuse set, in whole seconds.
void prepare_shot(ComputerBlock& block, MatchState& match) {
    ComputerPlan& plan = block.plan;
    const WeaponDef& weapon = match.setup.weapons.at(static_cast<std::size_t>(plan[PLAN_WEAPON]));

    plan[PLAN_ANGLE] = strayed(plan[PLAN_ANGLE], draw(block), block.skill);
    plan[PLAN_ANGLE] = std::clamp(rounded_aim(plan[PLAN_ANGLE]), 0, HIGHEST_AIM);
    plan[PLAN_POWER] = strayed(plan[PLAN_POWER], draw(block), block.skill);
    plan[PLAN_POWER] = std::clamp(plan[PLAN_POWER], LEAST_POWER, MOST_POWER) / POWER_STEP * POWER_STEP;

    const ComputerAnswer team = team_now(block, match);
    const bool fused = weapon_traits(weapon).shows_fuse != 0;
    if (fused) {
        block.fuse_seconds =
            std::clamp((plan[PLAN_FUSE_FRAMES] + FRAMES_A_SECOND / 2) / FRAMES_A_SECOND, SHORTEST_FUSE, LONGEST_FUSE);
    }

    if (team[TEAM_WEAPON_WORD] == plan[PLAN_WEAPON]) {
        if (fused) {
            block.command = KEYS_SET_FUSE;
        }
    } else {
        block.command = fused ? KEYS_SELECT_AND_SET_FUSE : KEYS_SELECT_WEAPON;
    }

    enter_state(block, ComputerState::AIM);
}

// State AIM: while the worm can aim, it turns to the planned way first,
// then moves its aim a key a frame until it is the planned aim exactly.
void aim(ComputerBlock& block, MatchState& match) {
    const ComputerAnswer worm = worm_now(block, match);
    if (!worm_can_act(worm[WORM_STATE_WORD])) {
        return;
    }

    if (turning(block, PLAN_FACING) || aiming(block, block.plan[PLAN_ANGLE], worm[WORM_AIM_WORD])) {
        return;
    }

    enter_state(block, ComputerState::CHARGE);
    block.unknown_2 = 0;
}

// State CHARGE: fire is pressed while the worm aims, and let go once its
// power reaches the plan's. A worm neither aiming nor charging starts the
// planning again, unless its power is reached in the same frame.
void charge(ComputerBlock& block, MatchState& match) {
    const ComputerAnswer worm = worm_now(block, match);
    const auto state = static_cast<WormState>(worm[WORM_STATE_WORD]);
    if (state == WormState::AIMING) {
        block.command = KEYS_FIRE;
        return;
    }

    if (state != WormState::CHARGING) {
        enter_state(block, ComputerState::START);
    }

    if (worm[WORM_POWER_WORD] >= block.plan[PLAN_POWER]) {
        block.command = KEYS_FIRE_RELEASED;
        enter_state(block, ComputerState::SHOT);
    }
}

// State AIM_LINE: the weapon is chosen unless it is in hand, and the
// straight shot's aim strays by the computer's skill, a draw of its
// generator, to a multiple of 0x200 from straight down to straight up.
void aim_line(ComputerBlock& block, MatchState& match) {
    choose_weapon(block, match);
    ComputerPlan& plan = block.plan;
    plan[LINE_ANGLE] = strayed(plan[LINE_ANGLE], draw(block), block.skill);
    plan[LINE_ANGLE] = std::clamp(rounded_aim(plan[LINE_ANGLE]), 0, HIGHEST_AIM);
    enter_state(block, ComputerState::LINE_AIMING);
}

// State LINE_AIMING: while the worm can aim, it turns, aims a key a frame,
// then fires.
void line_aiming(ComputerBlock& block, MatchState& match) {
    const ComputerAnswer worm = worm_now(block, match);
    if (!worm_can_act(worm[WORM_STATE_WORD])) {
        return;
    }

    if (turning(block, LINE_FACING) || aiming(block, block.plan[LINE_ANGLE], worm[WORM_AIM_WORD])) {
        return;
    }

    block.command = KEYS_TAP_FIRE;
    enter_state(block, ComputerState::LINE_FIRED);
}

// State PLACE_WEAPON: the weapon chosen and its fuse set to 5 seconds,
// whether or not it is in hand.
void place_weapon(ComputerBlock& block) {
    block.command = KEYS_SELECT_AND_SET_FUSE;
    block.fuse_seconds = PLACED_FUSE_SECONDS;
    enter_state(block, ComputerState::PLACE_FACING);
}

// State PLACE_FACING: while the worm can act, it turns toward the enemy,
// then sets the weapon down.
void place_facing(ComputerBlock& block, MatchState& match) {
    if (!stands(block, match) || turning(block, PLACED_FACING)) {
        return;
    }

    block.command = KEYS_TAP_FIRE;
    enter_state(block, ComputerState::PLACED);
}

// State PLACED: once the worm can act, it runs to the place on its route
// the plan chose, then starts again.
void run_from_placed(ComputerBlock& block, MatchState& match) {
    if (!stands(block, match)) {
        return;
    }

    const auto place = static_cast<std::size_t>(block.plan[PLACED_ROUTE]);
    static_cast<void>(begin_walk(block, block.route.at(place), ComputerState::START));
}

// State AIM_STRIKE: where the strike's drops start strays across by the
// computer's skill, a draw of its generator; the cursor's target is there,
// at the enemy's height, the way the plane flies.
void aim_strike(ComputerBlock& block) {
    ComputerPlan& plan = block.plan;
    const std::int32_t stray =
        math::wrapping_mul(math::wrapping_mul(MOST_SKILL - block.skill, draw(block)), STRIKE_STRAY_FACTOR);
    plan[TARGETED_RELEASE_X] = math::wrapping_add(plan[TARGETED_RELEASE_X], stray);
    block.target_x = plan[TARGETED_RELEASE_X] >> 16;
    block.target_y = plan[TARGETED_AIM_Y] >> 16;
    block.target_word = plan[TARGETED_DIRECTION];
    block.command = KEYS_SELECT_AND_TARGET;
    enter_state(block, ComputerState::STRIKE_FIRE);
}

// States STRIKE_FIRE and TARGET_CHOSEN: once the worm can act, it fires.
void fire_when_standing(ComputerBlock& block, MatchState& match, ComputerState then) {
    if (!stands(block, match)) {
        return;
    }

    block.command = KEYS_TAP_FIRE;
    enter_state(block, then);
}

// State TARGET_FIRED: once the worm can act, it starts again.
void target_fired(ComputerBlock& block, MatchState& match) {
    if (stands(block, match)) {
        enter_state(block, ComputerState::START);
    }
}

// State CLOSE_BLOW: the weapon is chosen unless it is in hand.
void close_blow(ComputerBlock& block, MatchState& match) {
    choose_weapon(block, match);
    enter_state(block, ComputerState::CLOSE_FACING);
}

// State CLOSE_FACING: while the worm can act, it turns toward the enemy,
// then strikes.
void close_facing(ComputerBlock& block, MatchState& match) {
    if (!stands(block, match) || turning(block, CLOSE_FACING_WAY)) {
        return;
    }

    block.command = KEYS_TAP_FIRE;
    enter_state(block, ComputerState::CLOSE_STRUCK);
}

}  // namespace wh::sim
