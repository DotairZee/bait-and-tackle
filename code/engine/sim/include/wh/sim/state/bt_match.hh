// SPDX-License-Identifier: GPL-3.0-or-later
// A Bait & Tackle match: what a match that holds weapons WA.exe never had
// keeps beside WA's own setup and state. Off, it is empty and nothing reads
// it, so a match is WA's to the byte; on, the match is Bait & Tackle's alone,
// and its checksum covers this too (bt_checksum()).
#pragma once

#include <wh/ids/teams.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/vehicle_kind.hh>
#include <wh/sim/state/weapon_def.hh>

#include <array>
#include <cstddef>
#include <cstdint>

namespace wh::sim {

using ids::ALL_WEAPON_COUNT;
using ids::BT_KIND_COUNT;
using ids::BT_WEAPON_COUNT;

// The alliances a match keeps inventories for, as its TeamRegion does.
inline constexpr std::size_t BT_ALLIANCES = ids::MOST_TEAMS;
// The teams of a match and the worms of a team.
inline constexpr std::size_t BT_TEAMS = ids::MOST_TEAMS;
inline constexpr std::size_t BT_WORMS = ids::TEAM_WORMS;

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

// Which game's version of a weapon a match plays: ARMAGEDDON for a weapon as WA
// has it, and a Bait & Tackle kind as it was made.
enum class WeaponVersion : std::uint8_t {
    ARMAGEDDON,
    WORMS2,
    WMD,  // Worms W.M.D's
};

// A weapon another game had in another version, and which that is.
struct VersionedWeapon {
    ids::Weapon weapon = ids::Weapon::NONE;
    WeaponVersion other = WeaponVersion::WORMS2;
};

// The weapons a match can play in another version. Worms 2's come first: every
// other weapon it shares with WA plays the same in both. W.M.D's are the
// stronger ones its players make: the Luzi, the Holy Mine Grenade, the Homing
// Clustile, the Electric Sheep, the Poisoned Dynamite and the Triple Bunker
// Buster.
inline constexpr std::array VERSIONED_WEAPONS{
    VersionedWeapon{.weapon = ids::Weapon::MORTAR},
    VersionedWeapon{.weapon = ids::Weapon::BLOW_TORCH},
    VersionedWeapon{.weapon = ids::Weapon::POSTAL_STRIKE},
    VersionedWeapon{.weapon = ids::Weapon::SUPER_BANANA},
    VersionedWeapon{.weapon = ids::Weapon::MING_VASE},
    VersionedWeapon{.weapon = ids::Weapon::SHEEP_STRIKE},
    VersionedWeapon{.weapon = ids::Weapon::NUCLEAR_BOMB},
    VersionedWeapon{.weapon = ids::Weapon::UZI, .other = WeaponVersion::WMD},
    VersionedWeapon{.weapon = ids::Weapon::HOLY_GRENADE, .other = WeaponVersion::WMD},
    VersionedWeapon{.weapon = ids::Weapon::HOMING_MISSILE, .other = WeaponVersion::WMD},
    VersionedWeapon{.weapon = ids::Weapon::SHEEP, .other = WeaponVersion::WMD},
    VersionedWeapon{.weapon = ids::Weapon::DYNAMITE, .other = WeaponVersion::WMD},
    VersionedWeapon{.weapon = ids::Weapon::BUNKER_BUSTER, .other = WeaponVersion::WMD},
};

// How many of them are Worms 2's.
inline constexpr std::size_t WORMS2_VERSIONS = 7;

// Each one's version, in that order.
using BtVersions = std::array<WeaponVersion, VERSIONED_WEAPONS.size()>;

// WA's weapons that Worms 2's modes let a worm use a different number of times:
// how often one use of the first three fires in a turn, and the bullets in the
// guns' burst.
inline constexpr std::array COUNTED_WEAPONS{
    ids::Weapon::CLUSTER_BOMB, ids::Weapon::PETROL_BOMB, ids::Weapon::BLOW_TORCH,
    ids::Weapon::HANDGUN,      ids::Weapon::MINIGUN,
};

// Each one's count, in that order: 0 for WA's.
using BtCounts = std::array<std::uint8_t, COUNTED_WEAPONS.size()>;

// Whether a match plays a weapon in its other version.
[[nodiscard]] constexpr bool plays_other_version(const BtVersions& versions, ids::Weapon weapon) {
    for (std::size_t index = 0; index < versions.size(); ++index) {
        if (VERSIONED_WEAPONS[index].weapon == weapon) {
            return versions[index] == VERSIONED_WEAPONS[index].other;
        }
    }

    return false;
}

// When a round's sudden death starts. WA counts the scheme's round time on the
// clock, however many worms play; each other way gives a round of many worms
// longer, and none starts sudden death before the scheme would.
enum class SuddenDeathStart : std::uint8_t {
    // As WA does: the scheme's round time.
    ROUND_TIME,
    // The round time for each PACED_WORMS worms that started, in proportion.
    WORM_TIME,
    // Once each worm that started could have played so many turns.
    WORM_TURNS,
    // Once each team that started could have played so many turns.
    TEAM_TURNS,
    // The round time by the square root of what WORM_TIME makes of it.
    SOFT_TIME,
    // Once no worm died for so many rounds of the teams still playing.
    STALEMATE,
};

inline constexpr std::size_t SUDDEN_DEATH_STARTS = 6;

// The worms WA's round times are made for: two teams of four.
inline constexpr std::int32_t PACED_WORMS = 8;

struct SuddenDeathRule {
    SuddenDeathStart start = SuddenDeathStart::ROUND_TIME;
    // The turns of WORM_TURNS and TEAM_TURNS, and STALEMATE's rounds.
    std::int32_t turns = 0;
    // The water rises once in a round of the teams still playing, not after
    // every turn, so it rises as much between two turns of a team whether two
    // teams play or ten.
    bool water_by_round = false;

    friend bool operator==(const SuddenDeathRule&, const SuddenDeathRule&) = default;
};

// The match's setup for Bait & Tackle's kinds and rules, never changed once
// set up.
struct BtSetup {
    // The match is a Bait & Tackle match.
    bool on = false;
    // The definitions of kinds 71 on, by bt_weapon_index().
    std::array<WeaponDef, BT_KIND_COUNT> weapons{};
    std::array<BtWeaponRow, BT_WEAPON_COUNT> rows{};
    // Sentry Guns set down on the land at the start, by no team (Worms 3's
    // "sentry guns on land"), each at a spawn point as the scheme's mines are.
    std::int32_t sentry_guns_on_land = 0;
    // The weapons that play as another game's.
    BtVersions versions{};
    // And how often some of them fire.
    BtCounts counts{};
    SuddenDeathRule sudden_death{};
    // Weapons and utilities are made from parts.
    CraftingSetup crafting{};
    // The vehicles and mounted guns on the map.
    VehicleSetup vehicles{};

    friend bool operator==(const BtSetup&, const BtSetup&) = default;
};

// One alliance's counts and delays of Bait & Tackle's kinds, kept as WA's
// AllianceInventory keeps its own.
struct BtInventory {
    std::array<std::int32_t, BT_KIND_COUNT> counts{};
    std::array<std::int32_t, BT_KIND_COUNT> delays{};

    friend bool operator==(const BtInventory&, const BtInventory&) = default;
};

// What a SuddenDeathRule counts. All 0 under WA's.
struct SuddenDeathCount {
    // The worms and teams that started the round.
    std::int32_t worms = 0;
    std::int32_t teams = 0;
    // The turns started, but for those that place a worm.
    std::int32_t turns = 0;
    // The worms alive as the last turn started, and the turns since one died.
    std::int32_t alive = 0;
    std::int32_t quiet_turns = 0;
    // The turns started since the water rose last.
    std::int32_t dry_turns = 0;

    friend bool operator==(const SuddenDeathCount&, const SuddenDeathCount&) = default;
};

// What a Bait & Tackle match keeps that changes as it plays.
struct BtState {
    std::array<BtInventory, BT_ALLIANCES> inventories{};
    // Per team and worm, for Marked for Death: 0, or one more than the turn it
    // was marked in, or, once hit, that of the hit's turn, negative.
    std::array<std::array<std::int32_t, BT_WORMS>, BT_TEAMS> marks{};
    // Per team and worm, for the Lightning Strike: the id of the gravestone it
    // lies under, 0 for none.
    std::array<std::array<std::uint32_t, BT_WORMS>, BT_TEAMS> graves{};
    // Per team and worm: 1 for a worm in a Teleshield, until its own next turn
    // starts, and 1 for one asleep from a Knock-Out, until the turn it misses.
    std::array<std::array<std::uint8_t, BT_WORMS>, BT_TEAMS> shields{};
    std::array<std::array<std::uint8_t, BT_WORMS>, BT_TEAMS> asleep{};
    // Per team and worm: what the last Tasty Worm Lick's blobs took of it. And
    // whether one of them is going off.
    std::array<std::array<std::uint8_t, BT_WORMS>, BT_TEAMS> licked{};
    bool lick_bursts = false;
    // The most one use of a vehicle's gun does to a worm while a shot of it is
    // under way, 0 at any other time, and per team and worm what it did.
    std::int32_t mounted_most = 0;
    std::array<std::array<std::uint8_t, BT_WORMS>, BT_TEAMS> mounted_hurt{};
    SuddenDeathCount sudden_death{};
    CraftingState<BT_ALLIANCES> crafting{};

    friend bool operator==(const BtState&, const BtState&) = default;
};

}  // namespace wh::sim
