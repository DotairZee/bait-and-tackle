// SPDX-License-Identifier: GPL-3.0-or-later
// Where Bait & Tackle's vehicles and mounted guns stand at the start of a
// match, how many of each, and those that come down by parachute.
#include <objects/vehicle.hh>
#include <objects/vehicle_places.hh>

#include <wh/sim/setup/built_match.hh>
#include <wh/sim/setup/match_objects.hh>
#include <wh/sim/setup/weapon_table.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/vehicles.hh>

#include <support/garage.hh>
#include <support/match_checks.hh>
#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <set>
#include <utility>
#include <variant>
#include <vector>

using namespace wh::sim;
using testing::Garage;
using testing::MEADOW;
using testing::px;

namespace {

std::vector<VehicleKind> kinds_in(const MatchState& state) {
    std::vector<VehicleKind> kinds;
    for (const auto& node : state.objects) {
        if (const auto* const vehicle = std::get_if<Vehicle>(&node.kind); vehicle != nullptr && !node.removed) {
            kinds.push_back(vehicle->block.kind);
        }
    }

    return kinds;
}

constexpr std::int32_t key(std::int32_t x, std::int32_t y) { return (x << 16) | y; }

bool drop(Garage& garage) {
    bool dropped = false;
    garage.with_delivery([&](MatchDelivery& delivery) { dropped = drop_vehicle(delivery); });
    return dropped;
}

}  // namespace

TEST_CASE("a match starts with the vehicles and guns its set-up asks for, each on the land", "[vehicles][setup]") {
    for (const bool bt : {true, false}) {
        CAPTURE(bt);
        setup::BuiltMatch built = wh::testing::synthetic_before_tree({});
        built.state.setup.bt.on = bt;
        built.state.setup.bt.sentry_guns_on_land = 1;
        built.state.setup.bt.vehicles = {.vehicles = 1, .guns = 1};
        REQUIRE(setup::build_weapon_table(built.settings, built.state).has_value());
        REQUIRE(setup::construct_objects(built).has_value());
        const std::vector<VehicleKind> kinds = kinds_in(built.state);
        CHECK(kinds.size() == (bt ? 2U : 0U));
        CHECK(std::ranges::count_if(kinds, mounted_gun) == (bt ? 1 : 0));
        // Their shapes: a block without its lower corners, and the tunnel's disc.
        const CollisionShape& tank = built.state.setup.shapes.at(FIRST_VEHICLE_SHAPE).value();
        CHECK(tank.mask.width == traits_of(VehicleKind::TANK).width);
        CHECK((tank.mask.rows.at(0) & 1U) == 1U);
        CHECK((tank.mask.rows.at(tank.mask.stride * static_cast<std::size_t>(tank.mask.height - 1)) & 1U) == 0U);
        const CollisionShape& tunnel = built.state.setup.shapes.at(BORING_SHAPE).value();
        CHECK(tunnel.mask.width == tunnel.mask.height);
        CHECK((tunnel.mask.rows.at(0) & 1U) == 0U);
    }
}

TEST_CASE("with too few places for all the guns and vehicles share them", "[vehicles][setup]") {
    setup::BuiltMatch built = wh::testing::synthetic_before_tree({});
    built.state.setup.bt.on = true;
    built.state.setup.bt.vehicles = {.vehicles = 10, .guns = 10};
    REQUIRE(setup::build_weapon_table(built.settings, built.state).has_value());
    REQUIRE(setup::construct_objects(built).has_value());
    const std::vector<VehicleKind> kinds = kinds_in(built.state);
    REQUIRE(kinds.size() >= 2);
    REQUIRE(kinds.size() < 20);
    const auto guns = std::ranges::count_if(kinds, mounted_gun);
    const auto vehicles = std::ssize(kinds) - guns;
    CHECK(vehicles - guns >= 0);
    CHECK(vehicles - guns <= 1);
}

TEST_CASE("no kind comes twice before each has come, and those left out never", "[vehicles][setup]") {
    Garage garage;
    garage.state.setup.bt.vehicles.left_out = 1U << std::to_underlying(VehicleKind::HELICOPTER);
    const std::vector<std::int32_t> places{key(100, MEADOW), key(280, MEADOW), key(460, MEADOW), key(640, MEADOW)};

    set_down_vehicles(garage.state, places, 0);
    const std::vector<VehicleKind> kinds = kinds_in(garage.state);
    CHECK(std::set(kinds.begin(), kinds.end()) ==
          std::set{VehicleKind::TANK, VehicleKind::MECH, VehicleKind::DRILL_BOAT, VehicleKind::ROCKET_CAR});

    // More places than kinds deals them round again; a sort with none stays out.
    Garage only;
    only.state.setup.bt.vehicles.left_out = 0x3FE;
    set_down_vehicles(only.state, {key(100, MEADOW), key(300, MEADOW), key(500, MEADOW)}, 1);
    CHECK(kinds_in(only.state) == std::vector{VehicleKind::TANK, VehicleKind::TANK});
}

TEST_CASE("a vehicle finds room beside a wall, above a bump and away from the worms to come", "[vehicles][setup]") {
    Garage garage;
    garage.state.setup.bt.vehicles.left_out = 0x3FE;
    garage.solid(280, 0, 320, MEADOW);
    set_down_vehicles(garage.state, {key(300, MEADOW)}, 0);
    const auto tank_x = [](Garage& in) {
        for (const auto& node : in.state.objects) {
            if (const auto* const vehicle = std::get_if<Vehicle>(&node.kind)) {
                return vehicle->entity.block.x.whole();
            }
        }

        return std::int32_t{0};
    };
    CHECK(tank_x(garage) >= 372);

    Garage crowded;
    crowded.state.setup.bt.vehicles.left_out = 0x3FE;
    crowded.state.spawn_keys.entries.push_back({.key = key(300, MEADOW - 14)});
    set_down_vehicles(crowded.state, {key(300, MEADOW)}, 0);
    CHECK(std::abs(tank_x(crowded) - 300) >= 52 + 14);

    // With no room anywhere it stands where it was to.
    Garage solid;
    solid.state.setup.bt.vehicles.left_out = 0x3FE;
    solid.solid(0, 0, testing::FIELD_WIDTH, MEADOW);
    set_down_vehicles(solid.state, {key(500, MEADOW)}, 0);
    CHECK(tank_x(solid) == 500);
}

TEST_CASE("a vehicle comes down by parachute as often as the set-up says", "[vehicles]") {
    Garage garage;
    CHECK_FALSE(drop(garage));

    garage.state.setup.bt.vehicles = {.vehicles = 1, .drop_percent = 100};
    REQUIRE(drop(garage));
    const std::vector<VehicleKind> first = kinds_in(garage.state);
    REQUIRE(first.size() == 1);
    CHECK_FALSE(mounted_gun(first.front()));
    CHECK(garage.manager().turn.drop_announced == 1);

    // Guns alone on the map, guns from the sky; neither, either.
    Garage guns;
    guns.state.setup.bt.vehicles = {.guns = 1, .drop_percent = 100};
    REQUIRE(drop(guns));
    CHECK(mounted_gun(kinds_in(guns.state).front()));
    Garage either;
    either.state.setup.bt.vehicles = {.drop_percent = 100};
    for (std::int32_t at = 0; at < 30; ++at) {
        static_cast<void>(drop(either));
    }

    const std::vector<VehicleKind> kinds = kinds_in(either.state);
    CHECK(std::ranges::any_of(kinds, mounted_gun));
    CHECK_FALSE(std::ranges::all_of(kinds, mounted_gun));
    // Twenty in play are enough.
    CHECK(kinds.size() == 20);

    Garage rarely;
    rarely.state.setup.bt.vehicles = {.vehicles = 1, .drop_percent = 5};
    std::int32_t dropped = 0;
    for (std::int32_t at = 0; at < 200; ++at) {
        dropped += drop(rarely) ? 1 : 0;
    }

    CHECK(dropped >= 2);
    CHECK(dropped <= 25);

    // Every kind left out, or no place to come down on: none.
    Garage none;
    none.state.setup.bt.vehicles = {.vehicles = 1, .drop_percent = 100, .left_out = 0x3FF};
    CHECK_FALSE(drop(none));
}

TEST_CASE("with the water over the whole map no vehicle comes down", "[vehicles]") {
    Garage garage;
    garage.state.setup.bt.vehicles = {.vehicles = 1, .drop_percent = 100};
    garage.state.data.frame.water_level = 10;
    CHECK_FALSE(drop(garage));
}

TEST_CASE("under a roof a vehicle appears where it is to stand", "[vehicles]") {
    Garage garage;
    garage.state.setup.has_border = true;
    garage.state.setup.bt.vehicles = {.vehicles = 1, .drop_percent = 100};
    if (drop(garage)) {
        for (const auto& node : garage.state.objects) {
            if (const auto* const vehicle = std::get_if<Vehicle>(&node.kind)) {
                CHECK(vehicle->block.parachute == 0);
                CHECK(vehicle->entity.block.y > px(0));
            }
        }
    }
}
