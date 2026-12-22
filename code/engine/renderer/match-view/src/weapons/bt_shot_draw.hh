// SPDX-License-Identifier: GPL-3.0-or-later
// How Bait & Tackle's shots that stand, swing, lash or act at once look: each
// has pictures of its own, and some are drawn elsewhere than where they are.
#pragma once

#include <wh/renderer/list/draw_list.hh>
#include <wh/renderer/match_view/weapons/projectile_draw.hh>

#include <cstdint>
#include <optional>

namespace wh::renderer::match_view {

// Draws `shot` when it is one of them; false when it draws as any other shot.
[[nodiscard]] bool draw_bt_shot(const ProjectileScene& shot, const renderer::SortKey& key, renderer::DrawList& list);

// The turns to write at a set W1 Rocket's target.
[[nodiscard]] std::optional<std::int32_t> turns_to_wait(const ProjectileScene& shot);

}  // namespace wh::renderer::match_view
