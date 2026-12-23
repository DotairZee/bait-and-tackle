// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sim/setup/match_objects.hh>

#include <effects/decor_construct.hh>
#include <manager/event_listener_construct.hh>
#include <manager/manager_construct.hh>
#include <match/handlers.hh>
#include <match/registry.hh>
#include <objects/placed_objects.hh>
#include <objects/vehicle_places.hh>
#include <teams/team_construct.hh>
#include <weapons/sentry_gun.hh>
#include <world/landscape_entity_construct.hh>

#include <wh/math/fixed.hh>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

namespace wh::sim::setup {

namespace {

std::expected<void, SetupStop> refusal(const BuiltMatch& built) {
    const SettingsBlock& settings = built.settings;

    // The rules' legacy manager is built over a shim.
    if (Rules{settings.logic_version}.legacy_manager()) {
        return std::unexpected(
            SetupStop{.blocker = SetupBlocker::LEGACY_MANAGER, .detail = "logic version -2's derived manager"});
    }

    if (!Rules{settings.logic_version}.current_stream_layouts()) {
        return std::unexpected(SetupStop{.blocker = SetupBlocker::STREAM_LAYOUT,
                                         .detail = "a logic version older than the stream layouts wh-sim reads"});
    }

    return {};
}

// How many of the `places` the map has for vehicles and mounted guns go to the
// guns: with too few for all, the kind with more to come goes without first.
std::int32_t guns_among(const VehicleSetup& setup, std::ptrdiff_t places) {
    std::int32_t vehicles = setup.vehicles;
    std::int32_t guns = setup.guns;
    while (vehicles + guns > places) {
        --(guns >= vehicles ? guns : vehicles);
    }

    return guns;
}

}  // namespace

std::expected<void, SetupStop> construct_objects(BuiltMatch& built) {
    if (auto refused = refusal(built); !refused) {
        return refused;
    }

    MatchState& match = built.state;
    const SettingsBlock& settings = built.settings;
    assert(match.objects.size() == 0);
    assert(settings.team_count <= settings.roster.size());
    MatchStage stage(match.objects, match);

    // The manager's construction, in its order.
    const ObjectId manager = construct_manager_base(match, settings);
    construct_landscape_entity(match, manager);
    construct_projectile_listener(match, manager);
    const VehicleSetup vehicles = match.setup.bt.on ? match.setup.bt.vehicles : VehicleSetup{};
    const std::int32_t sentry_guns = match.setup.bt.on ? match.setup.bt.sentry_guns_on_land : 0;
    std::vector<std::int32_t> sentry_keys =
        seed_spawns(match, settings, sentry_guns + vehicles.vehicles + vehicles.guns);
    std::vector<std::int32_t> vehicle_keys;
    if (std::cmp_greater(sentry_keys.size(), sentry_guns)) {
        vehicle_keys.assign(sentry_keys.begin() + sentry_guns, sentry_keys.end());
        sentry_keys.resize(static_cast<std::size_t>(sentry_guns));
    }

    set_down_vehicles(match, vehicle_keys, guns_among(vehicles, std::ssize(vehicle_keys)));
    if (!sentry_keys.empty()) {
        const ObjectId launcher = find_registered(match.objects, 0, RegistryKind::LAUNCHER);
        stage.call(manager, [&](auto&, MatchDelivery& delivery) {
            for (const std::int32_t key : sentry_keys) {
                set_down_sentry_gun(delivery, launcher, math::Fixed::from_int(key >> 16),
                                    math::Fixed::from_int(key & 0xFFFF));
            }
        });
    }

    if (auto teams = construct_teams(stage, manager, settings); !teams) {
        return teams;
    }

    construct_effect_listener(match, manager);
    construct_fire_listener(match, manager);

    if (!match.setup.has_border) {
        construct_decor(match, manager);
    }

    measure_team_health(match, match.objects.get<Manager>(manager));

    // The manager's construction.
    construct_manager(match, manager, settings);

    // The start state's writer ends the hashed record with the scheme's frame-time
    // scale, which the state keeps; the tracked-object table it writes to the
    // other record lives in a global that nothing fills before the
    // first turn.
    match.frame_time_scale = settings.frame_time_scale;

    if (match.settings.tracked_objects) {
        match.tracked = std::array<TrackedPair, TRACKED_PAIR_COUNT>{};
    }

    return {};
}

}  // namespace wh::sim::setup
