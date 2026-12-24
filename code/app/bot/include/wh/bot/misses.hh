// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- hands that miss as a player's do. A plan's aims, powers and
// clicks each go a little off, by more on an easier level, so that a shot
// misses the more the harder it is: a degree matters little across a gap and
// a lot across the map, and a frame of power more the farther the shot flies.
#pragma once

#include <wh/bot/judge.hh>
#include <wh/bot/plan.hh>

#include <cstdint>

namespace wh::bot {

// How far off a level's hands go: the spread of a bell curve, in units of the
// aim (AIM_STEP is a frame of an aim key), hundredths of a frame of the fire
// key, hundredths of a pixel of the pointer, and hundredths of a frame a
// watched walker is set off late.
struct Spread {
    std::int32_t aim = 0;
    std::int32_t power = 0;
    std::int32_t point = 0;
    std::int32_t late = 0;
};

// Expert's hands never go off; Hard's only so little that a far shot misses
// now and then.
[[nodiscard]] Spread spread_of(Difficulty difficulty);

// `plan` as hands of `spread` play it, `draw` deciding how far each goes off:
// the same for the same draw. The rope's aims, the walks and the places a
// worm teleports to stay as they are: the plan rests on them.
[[nodiscard]] Plan missed(const Plan& plan, const Spread& spread, std::uint32_t draw);

}  // namespace wh::bot
