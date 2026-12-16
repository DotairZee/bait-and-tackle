// SPDX-License-Identifier: GPL-3.0-or-later
// The picture the computer's shot search traces its shots against: the
// landscape with every other entity its worm collides with drawn on, taken
// as the search starts and kept, unchanged, until it ends.
#pragma once

#include <match/handlers.hh>

#include <wh/sim/state/landscape.hh>

#include <cstdint>

namespace wh::sim {

// The map's size, starting clear; the landscape copied over it (its layer,
// when the worm collides with it), then the other targetable entities of
// the layers the worm collides with drawn on, each at its whole-pixel
// position less its shape's hot spot. WA.exe draws into a picture the world
// keeps and nothing else reads without drawing it again first.
[[nodiscard]] CollisionMask shot_picture(const MatchState& match, ObjectId worm);

// Whether the picture is solid at the pixel; nothing is outside it.
[[nodiscard]] bool picture_solid(const CollisionMask& picture, std::int32_t x, std::int32_t y);

// Whether the picture is solid at any of 8 pixels around pixel (x, y),
// `reach` apart: WA.exe tests the one left of it twice and never the one
// right of it.
[[nodiscard]] bool picture_solid_around(const CollisionMask& picture, std::int32_t x, std::int32_t y,
                                        std::int32_t reach);

// Traces a shot's step from (x, y) to (to_x, to_y), 16.16, a point every
// 6 pixels or less, both ends included; around each point it tests 8 pixels
// 4 apart (not the one right of it). At the first that is solid it gives
// true with (x, y) the point; otherwise false with (x, y) the end.
[[nodiscard]] bool trace_hits(const CollisionMask& picture, std::int32_t& x, std::int32_t& y, std::int32_t to_x,
                              std::int32_t to_y);

}  // namespace wh::sim
