// SPDX-License-Identifier: GPL-3.0-or-later
// The computer player: the object WA.exe gives a team with no player for
// its turn (class tag 31, registry key (team, 18)), a child of its team
// after the worms. It thinks a slice each frame and plays the turn with
// the commands a player's keys give, which go to the manager at once and
// are never recorded: a recording's computer turns are played again by
// thinking again.
#pragma once

#include <wh/sim/checksum/stream_block.hh>
#include <wh/sim/messages/message.hh>
#include <wh/sim/state/computer_thinking.hh>
#include <wh/sim/state/kind_tag.hh>
#include <wh/sim/state/landscape.hh>
#include <wh/sim/state/stream_keys.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wh::sim {

// A place the computer may stand: pixels, and where its walk from the
// search's start begins in the path.
struct ComputerSpot {
    std::int16_t x;
    std::int16_t y;
    std::int32_t walk;

    friend bool operator==(const ComputerSpot&, const ComputerSpot&) = default;
};

static_assert(sizeof(ComputerSpot) == 8);

inline constexpr std::size_t COMPUTER_SPOTS = 0x80;

// What the computer asks of its team, the game and its worm each frame:
// each answer is copied over the start of its block, the rest kept.
inline constexpr std::size_t COMPUTER_ANSWER_WORDS = 0xE5;
using ComputerAnswer = std::array<std::int32_t, COMPUTER_ANSWER_WORDS>;

// The plan the computer carries out: 0x18 words whose meaning after the
// first seven depends on its kind (word 6, 1 to 5; 0 for none).
inline constexpr std::size_t COMPUTER_PLAN_WORDS = 0x18;
using ComputerPlan = std::array<std::int32_t, COMPUTER_PLAN_WORDS>;

// The plan's words the states read.
inline constexpr std::size_t PLAN_WORM = 0;          // the turn's worm it was made for
inline constexpr std::size_t PLAN_WEAPON = 1;
inline constexpr std::size_t PLAN_RANDOM = 5;        // its generator when the plan was made
inline constexpr std::size_t PLAN_KIND = 6;
inline constexpr std::size_t PLAN_FUSE_FRAMES = 10;
inline constexpr std::size_t PLAN_ANGLE = 19;        // the aim: 0 down, 0x8000 level, 0x10000 up
inline constexpr std::size_t PLAN_POWER = 20;        // 16.16, up to 1.0
inline constexpr std::size_t PLAN_FACING = 22;       // the way to face first: below 0 left, above right

// The state the stream carries, written after class tag 31: all of it
// from the team on, as WA.exe saves it.
struct ComputerBlock {
    std::int32_t team;          // 1-based
    std::int32_t level;         // the team's computer level when the turn started, 0 to 100
    std::int32_t skill;         // the negated player byte, 0 to 100: the less, the wider its aim strays
    std::int32_t state;         // what it is doing: 100 at the start
    std::int32_t next_state;    // the state to go to once a walk or a wait is over
    std::int32_t unknown_1;
    std::int32_t command;       // the keys to press this frame (0 for none); see computer.cc
    std::array<std::uint8_t, 0x2000> path;  // the path search's work and the walk it found
    std::array<ComputerSpot, COMPUTER_SPOTS> spots;  // the places it may shoot from
    std::int32_t spot_count;
    std::array<ComputerSpot, COMPUTER_SPOTS> route;  // the second set of places
    std::int32_t search_word;   // the path search's in and out word
    std::int32_t route_count;
    std::int32_t revenge_team;  // who last hurt its worm
    std::int32_t revenge_worm;
    std::int32_t walk_start;    // two 16-bit pixels: where the walk began
    std::int32_t walk_start_index;
    std::int32_t step_sent;     // the walk step's jump keys went
    std::int32_t walk_cursor;   // the walk's next record, a byte offset into the path
    std::int32_t step_action;   // the walk step's action, 0 for none
    std::int32_t step_from_x;
    std::int32_t step_from_y;
    std::int32_t step_to_x;
    std::int32_t step_to_y;
    std::int32_t step_frames;   // frames spent on the walk step; it fails past 50
    std::int32_t failures;      // walks that failed, and restarts
    std::int32_t unknown_2;
    std::int32_t wait_frames;   // frames to wait before the next state's step: 10 after each change
    std::int32_t fuse_seconds;  // 1 to 5, sent less one
    std::int32_t target_x;      // the cursor's target for a targeted weapon
    std::int32_t target_y;
    std::int32_t target_word;
    std::int32_t state_counter;  // the state's own count or flag, cleared when the state changes
    std::int32_t planning_worm;  // the worm whose turn it was when planning began
    std::int32_t route_worm;     // the worm whose turn it was when the places were found
    std::uint32_t random;        // its own generator, seeded from the match's
    ComputerPlan plan;
    ComputerAnswer team_answer;  // its team's answer to message 0x7D5
    ComputerAnswer game_answer;  // the manager's to message 0x7D3
    ComputerAnswer worm_answer;  // its worm's to message 0x7D4
    std::int32_t worms_alive;    // its team's worms with health when the turn started
    std::int32_t restarts;       // times another worm standing on its own made it start again (5 at most)

    friend bool operator==(const ComputerBlock&, const ComputerBlock&) = default;
};

static_assert(sizeof(ComputerBlock) == 0x33A8);
static_assert(offsetof(ComputerBlock, path) == 0xE4 - 0xC8);
static_assert(offsetof(ComputerBlock, spots) == 0x20E4 - 0xC8);
static_assert(offsetof(ComputerBlock, route) == 0x24E8 - 0xC8);
static_assert(offsetof(ComputerBlock, revenge_team) == 0x28F0 - 0xC8);
static_assert(offsetof(ComputerBlock, wait_frames) == 0x2928 - 0xC8);
static_assert(offsetof(ComputerBlock, random) == 0x2948 - 0xC8);
static_assert(offsetof(ComputerBlock, plan) == 0x294C - 0xC8);
static_assert(offsetof(ComputerBlock, team_answer) == 0x29AC - 0xC8);
static_assert(offsetof(ComputerBlock, game_answer) == 0x2D40 - 0xC8);
static_assert(offsetof(ComputerBlock, worm_answer) == 0x30D4 - 0xC8);
static_assert(offsetof(ComputerBlock, worms_alive) == 0x3468 - 0xC8);
static_assert(StreamBlock<ComputerBlock>);

// Whether it thinks. WA.exe never saves where its thinking stands: a
// computer read back from a stream starts thinking again.
enum class ComputerThinking : std::uint8_t {
    NOT_STARTED,
    RUNNING,   // between slices
    FINISHED,  // it gave up the turn; it goes at its next frame
};

// One command it pressed: the manager gets them in order, at once.
struct ComputerCommand {
    MessageId id{};
    std::array<std::int32_t, 5> words{};
    std::int32_t size = 0;

    friend bool operator==(const ComputerCommand&, const ComputerCommand&) = default;
};

// A weapon a list may draw, and its weight in the draw.
struct WeaponDraw {
    std::int32_t weapon = 0;
    std::int32_t weight = 0;

    friend bool operator==(const WeaponDraw&, const WeaponDraw&) = default;
};

// Its running state, which the stream does not carry.
struct ComputerRun {
    ComputerThinking thinking = ComputerThinking::NOT_STARTED;
    std::int32_t counted = 0;   // its slice is counted in the match's thinking count
    // -1 while a command of its own is with the manager; the team's turn
    // ending then sets 1, and it goes after the slice.
    std::int32_t going = 0;
    ThinkStack stack;
    PathSearch search;
    std::vector<ComputerCommand> commands;
    // The shot search's: the picture its shots are traced against, the
    // weapons a list may still draw, and the plan a weapon's search made.
    CollisionMask picture;
    std::vector<WeaponDraw> choices;
    ComputerPlan candidate{};

    friend bool operator==(const ComputerRun&, const ComputerRun&) = default;
};

struct Computer {
    static constexpr KindTag KIND_TAG = KindTag::COMPUTER;
    StreamKeys keys;
    ComputerBlock block{};
    ComputerRun run;
};

}  // namespace wh::sim
