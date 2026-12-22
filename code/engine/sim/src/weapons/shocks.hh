// SPDX-License-Identifier: GPL-3.0-or-later
// The shocks an Electric Sheep's blast gives off (Worms W.M.D's version of the
// Sheep), never in a WA match: one to each of the three worms nearest it, each
// weaker than the last.
#pragma once

#include <match/handlers.hh>

#include <wh/math/fixed.hh>

#include <array>
#include <cstdint>

namespace wh::sim {

inline constexpr std::int32_t SHEEP_SHOCK_REACH = 80;
inline constexpr std::array SHEEP_SHOCKS{15, 10, 5};

// Shocks the worms nearest (x, y) for `team`.
void shock_near(MatchDelivery& delivery, math::Fixed x, math::Fixed y, std::int32_t team);

}  // namespace wh::sim
