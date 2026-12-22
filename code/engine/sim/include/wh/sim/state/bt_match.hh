// SPDX-License-Identifier: GPL-3.0-or-later
// A Bait & Tackle match: what a match that holds weapons WA.exe never had
// keeps beside WA's own setup and state. Off, it is empty and nothing reads
// it, so a match is WA's to the byte; on, the match is Bait & Tackle's alone,
// and its checksum covers this too (bt_checksum()).
#pragma once

#include <wh/sim/state/weapon_def.hh>

#include <array>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

using ids::ALL_WEAPON_COUNT;
using ids::BT_WEAPON_COUNT;

// The alliances a match keeps inventories for, as WA's TeamRegion does.
inline constexpr std::size_t BT_ALLIANCES = 6;

// A Bait & Tackle kind's ammunition and delay as the match starts, the same
// for every alliance; as in WA's rows, a negative count is endless. Its
// crates are the scheme's Crates bar for the kind, 0 to 5: how likely a
// weapon crate is to hold it, as the bar does for WA's kinds (0 never).
struct BtWeaponRow {
    std::int32_t ammo = 0;
    std::int32_t delay = 0;
    std::int32_t crates = 0;

    friend bool operator==(const BtWeaponRow&, const BtWeaponRow&) = default;
};

// The match's setup for Bait & Tackle's kinds, never changed once set up.
struct BtSetup {
    // The match is a Bait & Tackle match.
    bool on = false;
    // The definitions of kinds 71 on, by bt_weapon_index().
    std::array<WeaponDef, BT_WEAPON_COUNT> weapons{};
    std::array<BtWeaponRow, BT_WEAPON_COUNT> rows{};
    // Sentry Guns set down on the land at the start, by no team (Worms 3's
    // "sentry guns on land"), each at a spawn point as the scheme's mines are.
    std::int32_t sentry_guns_on_land = 0;

    friend bool operator==(const BtSetup&, const BtSetup&) = default;
};

// One alliance's counts and delays of Bait & Tackle's kinds, kept as WA's
// AllianceInventory keeps its own.
struct BtInventory {
    std::array<std::int32_t, BT_WEAPON_COUNT> counts{};
    std::array<std::int32_t, BT_WEAPON_COUNT> delays{};

    friend bool operator==(const BtInventory&, const BtInventory&) = default;
};

// What a Bait & Tackle match keeps that changes as it plays.
struct BtState {
    std::array<BtInventory, BT_ALLIANCES> inventories{};

    friend bool operator==(const BtState&, const BtState&) = default;
};

}  // namespace wh::sim
