// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot::Plan -- what the bot means to do in a turn: a list of steps, each
// a key, a button or a pointer's move a player makes, which the hands
// (hands.hh) carry out a frame at a time.
#pragma once

#include <wh/controls/events/key.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/worm_state.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace wh::bot {

using controls::Key;
using ids::Weapon;
using sim::WormState;

// Frames between two of the hands' key changes, so each is read on its own.
inline constexpr std::int32_t KEY_GAP = 2;
// The arrow keys of a KEYS step's mask.
inline constexpr std::int32_t ARROW_LEFT = 1;
inline constexpr std::int32_t ARROW_RIGHT = 2;
inline constexpr std::int32_t ARROW_UP = 4;
inline constexpr std::int32_t ARROW_DOWN = 8;
// The aim, as the worm keeps it: 0 straight down, a quarter turn level, a
// half turn straight up; one frame of an aim key moves it this much.
inline constexpr std::int32_t AIM_LEVEL = 0x8000;
inline constexpr std::int32_t AIM_STEP = 0x200;
inline constexpr std::int32_t AIM_DEGREE = 0x10000 / 180;
// The function keys by weapon group, the console key's group 0 first.
inline constexpr std::array GROUP_KEYS{Key::GRAVE, Key::F1, Key::F2, Key::F3,  Key::F4,  Key::F5, Key::F6,
                                       Key::F7,    Key::F8, Key::F9, Key::F10, Key::F11, Key::F12};
inline constexpr std::array DIGIT_KEYS{Key::DIGIT_0, Key::DIGIT_1, Key::DIGIT_2, Key::DIGIT_3, Key::DIGIT_4,
                                       Key::DIGIT_5, Key::DIGIT_6, Key::DIGIT_7, Key::DIGIT_8, Key::DIGIT_9};
// The first kind no function key cycles to: the rest are picked from the
// weapon panel (wh-controls's weapon keys).
inline constexpr std::size_t FIRST_UNGROUPED_KIND = 67;
// The frames the hands give the panel to open, and the most they try to
// pick from it.
inline constexpr std::int32_t PANEL_GAP = 8;
inline constexpr std::int32_t MOST_PANEL_TRIES = 60;
// The most taps of Page Up the hands give an open chat line in a turn.
inline constexpr std::int32_t MOST_CHAT_CLOSES = 3;

// Whether `weapon`'s group key cycles to it.
[[nodiscard]] bool grouped(Weapon weapon, std::int32_t group);

// What one step of a plan does.
enum class Do : std::uint8_t {
    SELECT,       // press the item's function key until it is in hand
    FACE,         // a tap of an arrow until the worm faces `a` (-1 left, 1 right)
    AIM,          // an aim key held until the aim is within half a step of `a`
    TAP,          // `key` down for a frame
    HOLD,         // `key` held for `a` frames
    HOLD_TWO,     // `key` and `other` held together for `a` frames
    POINT,        // the pointer moved until the cursor is at (`a`, `b`)
    POINT_CRATE,  // the cursor moved to `a`, `b` from the nearest crate holding `weapon`, where it is now
    CLICK,        // the left button down for a frame
    WAIT_STATE,   // until the worm is in state `a`; the plan ends if `b` frames pass first
    WAIT_SHOT,    // until the worm stands again and its last shot is over; the plan ends if `a` frames pass first
    WAIT,         // `a` frames
    KEYS,         // the arrow keys in mask `b` (ARROW_LEFT...) down for `a` frames: a key the next KEYS step
                  // wants too stays down, and the next step starts at once; `key`, if any, is tapped as the
                  // step starts (down its first frame, up its second)
    WATCH,        // the team's walkers watched from now on, through the steps after this one and once they are done,
                  // with the fire key ready (walkers.hh): it sets them off as what that would do, once worth `a`
                  // or more, starts to fall, `b` frames late; the next step starts at once
    DRIVE,        // the vehicle the worm is in driven or flown to (`a`, `b`), or its drill steered there as it
                  // bores: until it is within `within` pixels, and the plan ends if `frames` pass first; with
                  // `within` 0, for all of `frames`, or until the drill stops
};

struct Step {
    Do what = Do::WAIT;
    Key key = Key::NONE;
    std::int32_t a = 0;
    std::int32_t b = 0;
    Weapon weapon = Weapon::NONE;
    Key other = Key::NONE;
    std::int32_t frames = 0;
    std::int32_t within = 0;
};

// A plan: its steps, and a few words for the log.
struct Plan {
    std::vector<Step> steps;
    std::string words;
};

// The worm whose turn it is.
struct Turn {
    std::uint32_t team = 0;
    std::uint32_t worm = 0;
};

// A place on the map, in whole pixels.
struct Place {
    std::int32_t x = 0;
    std::int32_t y = 0;
};

// The steps plans are made of.
[[nodiscard]] Step select(Weapon weapon);
[[nodiscard]] Step face(std::int32_t way);
[[nodiscard]] Step aim(std::int32_t angle);
[[nodiscard]] Step tap(Key key);
[[nodiscard]] Step hold(Key key, std::int32_t frames);
[[nodiscard]] Step point(Place place);
[[nodiscard]] Step click();
[[nodiscard]] Step wait(std::int32_t frames);
[[nodiscard]] Step keys(std::int32_t arrows, std::int32_t frames, Key tapped = Key::NONE);
[[nodiscard]] Step wait_for(WormState state, std::int32_t frames);
[[nodiscard]] Step wait_for_shot(std::int32_t frames);
[[nodiscard]] Step watch(std::int32_t least);

// The frames given a weapon's next shot of the turn, at most: a worm the last
// one knocked away has come to rest by then.
inline constexpr std::int32_t NEXT_SHOT_FRAMES = 1000;

// "left" for a way below 0, else "right".
[[nodiscard]] std::string_view way_name(std::int32_t way);

}  // namespace wh::bot
