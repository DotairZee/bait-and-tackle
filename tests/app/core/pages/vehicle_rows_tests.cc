// SPDX-License-Identifier: GPL-3.0-or-later
// The steps and words of the rows for vehicles and mounted guns
// (pages/vehicle_rows.hh).
#include <pages/vehicle_rows.hh>

#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

using wh::app::vehicle_values;
using wh::app::vehicles_after;
using wh::app::vehicles_text;
using wh::rmlui::PageValue;
using wh::sim::MOST_VEHICLES;
using wh::sim::VehicleKind;
using wh::sim::VehicleSetup;

namespace {

PageValue text(std::string_view words) { return std::string(words); }

VehicleSetup after(VehicleSetup setup, std::initializer_list<std::string_view> actions) {
    for (const std::string_view action : actions) {
        const auto changed = vehicles_after(setup, action);
        REQUIRE(changed.has_value());
        setup = changed.value();
    }

    return setup;
}

}  // namespace

TEST_CASE("each vehicle row's step changes its own number, going round at the ends", "[app][vehicles]") {
    CHECK(after({}, {"vehicles:count:up", "vehicles:count:up"}) == VehicleSetup{.vehicles = 2});
    CHECK(after({}, {"vehicles:count:down"}) == VehicleSetup{.vehicles = MOST_VEHICLES});
    CHECK(after({.vehicles = MOST_VEHICLES}, {"vehicles:count:up"}) == VehicleSetup{});
    CHECK(after({.vehicles = 1}, {"vehicles:guns:up"}) == VehicleSetup{.vehicles = 1, .guns = 1});
    CHECK(after({}, {"vehicles:guns:down"}) == VehicleSetup{.guns = MOST_VEHICLES});

    std::vector<std::int32_t> drops;
    VehicleSetup setup;
    do {
        drops.push_back(setup.drop_percent);
        setup = after(setup, {"vehicles:drops:up"});
    } while (setup.drop_percent != 0 && drops.size() < 100);
    CHECK(drops == std::vector<std::int32_t>{0, 5, 10, 25, 50, 75, 100});
    CHECK(after({}, {"vehicles:drops:down"}).drop_percent == 100);
    // A chance no step gives goes on from the one below it.
    CHECK(after({.drop_percent = 30}, {"vehicles:drops:up"}).drop_percent == 50);
}

TEST_CASE("a kind's switch leaves it out and takes it back", "[app][vehicles]") {
    const VehicleSetup without = after({.vehicles = 1}, {"vehicles:kind:2", "vehicles:kind:9"});
    CHECK_FALSE(without.has(VehicleKind::MECH));
    CHECK_FALSE(without.has(VehicleKind::DUBSTEP_GUN));
    CHECK(without.has(VehicleKind::TANK));
    CHECK(vehicle_values(without).at("vehicle_kind_2") == text("Off"));
    CHECK(vehicle_values(without).at("vehicle_kind_0") == text("On"));
    CHECK(after(without, {"vehicles:kind:2", "vehicles:kind:9"}) == VehicleSetup{.vehicles = 1});
}

TEST_CASE("W.M.D's usual has every kind, some at the start and some dropped", "[app][vehicles]") {
    CHECK(after({.vehicles = 9, .left_out = 3}, {"vehicles:usual"}) ==
          VehicleSetup{.vehicles = 3, .guns = 2, .drop_percent = 5});
}

TEST_CASE("an action that is no step of the vehicle rows changes nothing", "[app][vehicles]") {
    for (const std::string_view other :
         {"vehicles:open", "vehicles:close", "vehicles:", "vehicles:count", "vehicles:count:on", "vehicles:wheels:up",
          "vehicles:kind:", "vehicles:kind:10", "vehicles:kind:1x", "map:new", "count:up"}) {
        CAPTURE(other);
        CHECK_FALSE(vehicles_after({}, other).has_value());
    }
}

TEST_CASE("the vehicles in a row's few words", "[app][vehicles]") {
    CHECK(vehicles_text({}) == "None");
    CHECK(vehicles_text({.vehicles = 1}) == "1 vehicle");
    CHECK(vehicles_text({.guns = 2}) == "2 guns");
    CHECK(vehicles_text({.vehicles = 3, .guns = 1, .drop_percent = 5}) == "3 vehicles, 1 gun");
    CHECK(vehicles_text({.drop_percent = 5}) == "Dropped only");

    const auto none = vehicle_values({});
    CHECK(none.at("vehicles") == text("None"));
    CHECK(none.at("vehicle_count") == text("None"));
    CHECK(none.at("gun_count") == text("None"));
    CHECK(none.at("vehicle_drops") == text("Never"));
    const auto some = vehicle_values({.vehicles = 3, .guns = 2, .drop_percent = 25});
    CHECK(some.at("vehicle_count") == text("3"));
    CHECK(some.at("gun_count") == text("2"));
    CHECK(some.at("vehicle_drops") == text("25%"));
}
