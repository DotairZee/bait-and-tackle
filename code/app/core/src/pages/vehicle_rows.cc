// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/vehicle_rows.hh>

#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace wh::app {

namespace {

constexpr std::string_view ACTION = "vehicles:";
constexpr std::string_view KIND = "kind:";
constexpr std::string_view UP = ":up";
constexpr std::string_view DOWN = ":down";
// The chances in percent, after each turn, that one comes down.
constexpr std::array<std::int32_t, 7> DROPS{0, 5, 10, 25, 50, 75, 100};
// What a match of Worms W.M.D's has.
constexpr sim::VehicleSetup USUAL{.vehicles = 3, .guns = 2, .drop_percent = 5};

std::int32_t count_after(std::int32_t count, std::int32_t by) {
    constexpr std::int32_t COUNTS = sim::MOST_VEHICLES + 1;
    return (count + by + COUNTS) % COUNTS;
}

// The chance after `percent` that way, from the nearest one below it.
std::int32_t drops_after(std::int32_t percent, std::int32_t by) {
    constexpr auto COUNT = static_cast<std::int32_t>(DROPS.size());
    const auto at = static_cast<std::int32_t>(std::ranges::upper_bound(DROPS, percent) - DROPS.begin()) - 1;
    return DROPS.at(static_cast<std::size_t>((std::max(at, 0) + by + COUNT) % COUNT));
}

std::string counted(std::int32_t count, std::string_view one) {
    return std::format("{} {}{}", count, one, count == 1 ? "" : "s");
}

std::string count_text(std::int32_t count) { return count == 0 ? std::string("None") : std::to_string(count); }

}  // namespace

std::optional<sim::VehicleSetup> vehicles_after(const sim::VehicleSetup& setup, std::string_view action) {
    if (!action.starts_with(ACTION)) {
        return std::nullopt;
    }

    const std::string_view asked = action.substr(ACTION.size());
    if (asked == "usual") {
        return USUAL;
    }

    sim::VehicleSetup after = setup;
    if (asked.starts_with(KIND)) {
        const std::string_view number = asked.substr(KIND.size());
        std::size_t kind = 0;
        const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), kind);
        if (error != std::errc{} || end != number.data() + number.size() || kind >= sim::VEHICLE_KINDS) {
            return std::nullopt;
        }

        after.left_out ^= std::uint32_t{1} << kind;
        return after;
    }

    const bool up = asked.ends_with(UP);
    if (!up && !asked.ends_with(DOWN)) {
        return std::nullopt;
    }

    const std::string_view row = asked.substr(0, asked.size() - (up ? UP : DOWN).size());
    const std::int32_t by = up ? 1 : -1;
    if (row == "count") {
        after.vehicles = count_after(setup.vehicles, by);
    } else if (row == "guns") {
        after.guns = count_after(setup.guns, by);
    } else if (row == "drops") {
        after.drop_percent = drops_after(setup.drop_percent, by);
    } else {
        return std::nullopt;
    }

    return after;
}

std::string vehicles_text(const sim::VehicleSetup& setup) {
    if (setup.vehicles > 0 && setup.guns > 0) {
        return std::format("{}, {}", counted(setup.vehicles, "vehicle"), counted(setup.guns, "gun"));
    }

    if (setup.vehicles > 0) {
        return counted(setup.vehicles, "vehicle");
    }

    if (setup.guns > 0) {
        return counted(setup.guns, "gun");
    }

    return setup.drop_percent > 0 ? "Dropped only" : "None";
}

rmlui::PageValues vehicle_values(const sim::VehicleSetup& setup) {
    rmlui::PageValues values{
        {"vehicles", vehicles_text(setup)},
        {"vehicle_count", count_text(setup.vehicles)},
        {"gun_count", count_text(setup.guns)},
        {"vehicle_drops", setup.drop_percent == 0 ? std::string("Never") : std::format("{}%", setup.drop_percent)}};
    for (std::size_t kind = 0; kind < sim::VEHICLE_KINDS; ++kind) {
        const bool on = setup.has(static_cast<sim::VehicleKind>(kind));
        values.emplace(std::format("vehicle_kind_{}", kind), std::string(on ? "On" : "Off"));
    }

    return values;
}

}  // namespace wh::app
