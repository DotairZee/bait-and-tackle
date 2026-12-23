// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's vehicles and mounted guns by kind, and how many of them a
// match has. They are Worms W.M.D's, with its health, damage and shots; the
// Rocket Car stands in for its licensed one.
#pragma once

#include <wh/ids/weapon.hh>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim {

enum class VehicleKind : std::int32_t {
    TANK = 0,
    HELICOPTER = 1,
    MECH = 2,
    DRILL_BOAT = 3,
    ROCKET_CAR = 4,
    // The guns, which stand where they are put; their worm stands beside them.
    MACHINE_GUN = 5,
    SNIPER_RIFLE = 6,
    MORTAR = 7,
    FLAMETHROWER = 8,
    DUBSTEP_GUN = 9,
};

inline constexpr std::size_t VEHICLE_KINDS = 10;
// The first of the mounted guns; the kinds before it drive.
inline constexpr std::size_t FIRST_MOUNTED_GUN = 5;
static_assert(VEHICLE_KINDS == ids::MOUNTED_WEAPON_COUNT);

// Whether the kind is a gun that stands on the land.
[[nodiscard]] constexpr bool mounted_gun(VehicleKind kind) {
    return static_cast<std::size_t>(std::to_underlying(kind)) >= FIRST_MOUNTED_GUN;
}

// The weapon a worm has while it is in or at one.
[[nodiscard]] constexpr ids::Weapon weapon_of(VehicleKind kind) {
    return static_cast<ids::Weapon>(std::to_underlying(ids::Weapon::TANK_GUN) + std::to_underlying(kind));
}

// The most of each a match may start with.
inline constexpr std::int32_t MOST_VEHICLES = 10;

struct VehicleSetup {
    // How many vehicles and mounted guns stand on the map at the start.
    std::int32_t vehicles = 0;
    std::int32_t guns = 0;
    // The chance in percent, after each turn, that a vehicle comes down by
    // parachute.
    std::int32_t drop_percent = 0;
    // A bit for each kind (by VehicleKind) that is left out.
    std::uint32_t left_out = 0;

    // Whether the match has any at all.
    [[nodiscard]] constexpr bool any() const { return vehicles > 0 || guns > 0 || drop_percent > 0; }

    [[nodiscard]] constexpr bool has(VehicleKind kind) const {
        return ((left_out >> static_cast<std::uint32_t>(std::to_underlying(kind))) & 1U) == 0;
    }

    friend bool operator==(const VehicleSetup&, const VehicleSetup&) = default;
};

}  // namespace wh::sim
