// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sim/setup/match_world.hh>

#include <wh/sim/setup/landscape_setup.hh>
#include <wh/sim/setup/participant_rules.hh>
#include <wh/sim/state/vehicle.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace wh::sim::setup {

namespace {

// The local player of a recording played back.
constexpr std::int8_t PLAYBACK_LOCAL_PLAYER = 12;

// The block's only store.
void open_landscape_or_recording(SettingsBlock& settings) {
    if (settings.plays_recording != 0) {
        settings.local_player = PLAYBACK_LOCAL_PLAYER;
    }
}

// The landscape's own shape (the landscape's construction, fetched back): not
// shifted, its hotspot at 0, the landscape's mask.
CollisionShape landscape_own_shape() {
    CollisionShape shape;
    shape.landscape = true;
    return shape;
}

// A vehicle's body, or a mounted gun's stand: a block with its lower corners
// off, so that it rides up onto what it meets.
CollisionShape vehicle_shape(VehicleKind kind) {
    const VehicleTraits& traits = traits_of(kind);
    CollisionShape shape;
    shape.hot_x = traits.width / 2;
    shape.hot_y = traits.height / 2;
    CollisionMask& mask = shape.mask;
    mask.width = traits.width;
    mask.height = traits.height;
    mask.stride = ((static_cast<std::size_t>(mask.width) + 7) / 8 + 3) & ~std::size_t{3};
    mask.rows.assign(mask.stride * static_cast<std::size_t>(mask.height), 0);
    for (std::int32_t y = 0; y < traits.height; ++y) {
        const std::int32_t up = traits.height - 1 - y;
        const std::int32_t off = std::max((traits.corner_y - up) * traits.corner_x / traits.corner_y, 0);
        for (std::int32_t x = off; x < traits.width - off; ++x) {
            mask.rows[(static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x / 8)] |=
                static_cast<std::uint8_t>(1U << (x % 8));
        }
    }

    return shape;
}

// A Drillboat in its tunnel: a disc as tall as the boat, which fits however
// the tunnel climbs or falls.
CollisionShape boring_shape() {
    const std::int32_t side = traits_of(VehicleKind::DRILL_BOAT).height;
    CollisionShape shape;
    shape.hot_x = side / 2;
    shape.hot_y = side / 2;
    CollisionMask& mask = shape.mask;
    mask.width = side;
    mask.height = side;
    mask.stride = ((static_cast<std::size_t>(side) + 7) / 8 + 3) & ~std::size_t{3};
    mask.rows.assign(mask.stride * static_cast<std::size_t>(side), 0);
    for (std::int32_t y = 0; y < side; ++y) {
        for (std::int32_t x = 0; x < side; ++x) {
            // Twice its pixels' middles from the disc's.
            const std::int32_t across = 2 * x + 1 - side;
            const std::int32_t down = 2 * y + 1 - side;
            if (across * across + down * down <= side * side) {
                mask.rows[(static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x / 8)] |=
                    static_cast<std::uint8_t>(1U << (x % 8));
            }
        }
    }

    return shape;
}

}  // namespace

std::expected<BuiltMatch, SetupStop> init_match_world(const SettingsBlock& launch, const LandFacts& land,
                                                      const GameData& data, const HostSwitches& host) {
    // The match's start gives the rules' legacy manager a legacy object
    // (logic version -2).
    if (Rules{launch.logic_version}.legacy_manager()) {
        return std::unexpected(
            SetupStop{.blocker = SetupBlocker::LEGACY_MANAGER, .detail = "logic version -2's legacy object"});
    }

    BuiltMatch built;
    built.settings = launch;
    open_landscape_or_recording(built.settings);

    MatchState& state = built.state;
    state.settings = settings_of(built.settings);
    MatchSetup& setup = state.setup;
    setup.has_display = host.has_display;
    setup.network = host.network;
    apply_version_compat_flags(built.settings, setup);
    state.landscape = landscape_from_land(land);

    if (state.settings.pixel_bug) {
        state.landscape.built_mask = state.landscape.mask;
    }

    setup.has_border = land.border != 0;
    setup.map_width = land.width;
    setup.map_height = land.height;
    setup.water_bottom_percent = land.water_bottom_percent;
    setup.glyphs = data.glyphs;
    setup.shapes = data.shapes;
    setup.landscape_cuts = data.landscape_cuts;
    setup.target_images = data.target_images;
    setup.arrow_images = data.arrow_images;
    setup.shapes[LANDSCAPE_SHAPE] = landscape_own_shape();
    for (std::size_t kind = 0; kind < VEHICLE_KINDS; ++kind) {
        setup.shapes[FIRST_VEHICLE_SHAPE + kind] = vehicle_shape(static_cast<VehicleKind>(kind));
    }

    setup.shapes[BORING_SHAPE] = boring_shape();

    state.spawn_keys = spawn_keys_from_land(land.spawn_points);
    return built;
}

}  // namespace wh::sim::setup
