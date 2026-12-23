// SPDX-License-Identifier: GPL-3.0-or-later
// How Bait & Tackle's vehicles and mounted guns look: the body, its gun or
// drill over it, the parachute it comes down on, the fire on a wreck, where its
// gun points while its worm may fire, its health, and the key that climbs in
// over the one the turn's worm stands by.
#pragma once

#include <wh/math/fixed.hh>
#include <wh/renderer/list/draw_list.hh>
#include <wh/renderer/match_view/hud/hud_binding.hh>
#include <wh/renderer/match_view/objects/object_view.hh>
#include <wh/sim/state/entity_base.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/vehicle.hh>

#include <cstdint>
#include <expected>
#include <string_view>

namespace wh::renderer::match_view {

struct VehicleScene {
    math::Fixed x{};
    math::Fixed y{};
    std::int32_t handle = 0;
    sim::VehicleBlock block{};
    bool airborne = false;
    bool rising = false;
    bool drowned = false;
    std::uint32_t frame = 0;       // the match's, for what loops
    // Its worm has the turn and may fire: where the gun points is shown, by a
    // crosshair of the team's colour or the Sniper Rifle's laser.
    bool aiming = false;
    std::int32_t colour = 0;       // the team's, for its crosshair and its label
    std::int32_t water_level = 0;
    std::int32_t dot_fill = 0;
    std::int32_t dot_outline = 0;
    // The key that climbs in, while the turn's worm stands by it.
    std::string_view climb_key{};
    ObjectLabels labels{};
};

// What a vehicle's drawing reads. `climb_key` is the key's name on this
// machine, empty where no player here has the turn.
[[nodiscard]] VehicleScene vehicle_scene(const sim::MatchState& match, sim::ObjectId id, const sim::Vehicle& vehicle,
                                         const sim::EntityBlock& drawn, const HudLook& look, const ObjectLabels& labels,
                                         std::string_view climb_key);

[[nodiscard]] std::expected<void, ObjectDrawError> draw_vehicle(const VehicleScene& vehicle, ObjectPictures& texts,
                                                                renderer::DrawList& list);

}  // namespace wh::renderer::match_view
