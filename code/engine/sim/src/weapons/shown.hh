// SPDX-License-Identifier: GPL-3.0-or-later
// A picture one of Bait & Tackle's weapons shows for a moment, never in a WA
// match: The Equaliser's beam, the E.M.P. Grenade's pulse, a Luzi's bolt on its
// way. It is a shot of no team that touches nothing.
#pragma once

#include <match/handlers.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/state/bt_shot_poses.hh>
#include <wh/sim/state/projectile.hh>

#include <cstdint>

namespace wh::sim {

struct ShownAt {
    math::Fixed x;
    math::Fixed y;
};

struct ShownFor {
    std::int32_t frames = SHOWN_FRAMES;
    std::int32_t after = 0;  // it waits this many frames first
};

// Shows `sprite` from one point to the other, or at the one place when they
// are the same.
void show_for_a_moment(MatchDelivery& delivery, ids::BtSprite sprite, const ShownAt& from, const ShownAt& to,
                       const ShownFor& how_long = {});

// Its frame. False once it is over.
[[nodiscard]] bool shown_frame(Projectile& projectile);

}  // namespace wh::sim
