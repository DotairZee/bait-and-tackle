// SPDX-License-Identifier: GPL-3.0-or-later
// A Bait & Tackle match's starting stock and setup choice
// (wh/sim/setup/bt_choice.hh).
#include <wh/sim/setup/bt_choice.hh>

#include <wh/ids/teams.hh>
#include <wh/ids/weapon.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace wh::sim::setup {

namespace {

using ids::Weapon;

struct StartingRow {
    Weapon weapon = Weapon::NONE;
    BtWeaponRow row;
};

// Worms 2's three are its Cluster Bomb, Air Strike and Mad Cows homing or
// cloned, stocked as WA stocks those; the later games' weapons one or a few
// each, the strongest held back a few turns. The ordinary ones come in crates
// about as often as WA's Sheep, the Boomerang and Sticky Grenade twice as often.
// Reloaded's are stocked as its Intermediate schemes stock them, and the OMG
// Strike comes in crates alone, as in Worms W.M.D.
constexpr std::array<StartingRow, BT_WEAPON_COUNT> STARTING_ROWS{{
    {.weapon = Weapon::HOMING_CLUSTER_BOMB, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::HOMING_AIR_STRIKE, .row = {.ammo = 1, .delay = 5, .crates = 1}},
    {.weapon = Weapon::CLONED_SHEEP, .row = {.ammo = 1, .delay = 3, .crates = 1}},
    {.weapon = Weapon::BOOMERANG, .row = {.ammo = 2, .delay = 0, .crates = 2}},
    {.weapon = Weapon::STICKY_GRENADE, .row = {.ammo = 3, .delay = 0, .crates = 2}},
    {.weapon = Weapon::SENTRY_GUN, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::BUFFALO_OF_LIES, .row = {.ammo = 1, .delay = 3, .crates = 1}},
    {.weapon = Weapon::BLACK_HOLE_GRENADE, .row = {.ammo = 1, .delay = 6, .crates = 1}},
    {.weapon = Weapon::BUNKER_BUSTER, .row = {.ammo = 1, .delay = 4, .crates = 2}},
    {.weapon = Weapon::SUPER_BUNKER_BUSTER, .row = {.ammo = 1, .delay = 8, .crates = 1}},
    {.weapon = Weapon::GAS_PUMP, .row = {.ammo = 1, .delay = 6, .crates = 1}},
    {.weapon = Weapon::POISON_STRIKE, .row = {.ammo = 1, .delay = 8, .crates = 1}},
    {.weapon = Weapon::FERRETS, .row = {.ammo = 1, .delay = 8, .crates = 1}},
    {.weapon = Weapon::TERMITES, .row = {.ammo = 2, .delay = 0, .crates = 1}},
    {.weapon = Weapon::GAS_GRENADE, .row = {.ammo = 1, .delay = 4, .crates = 1}},
    {.weapon = Weapon::OMG_STRIKE, .row = {.ammo = 0, .delay = 0, .crates = 1}},
    {.weapon = Weapon::WORSHIP, .row = {.ammo = 1, .delay = 5, .crates = 1}},
    {.weapon = Weapon::ELECTROMAGNET, .row = {.ammo = 2, .delay = 0, .crates = 1}},
    {.weapon = Weapon::PHONE_BATTERY, .row = {.ammo = 1, .delay = 3, .crates = 2}},
    {.weapon = Weapon::UNWANTED_PRESENT, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::MARKED_FOR_DEATH, .row = {.ammo = 1, .delay = 4, .crates = 1}},
    {.weapon = Weapon::STEAL, .row = {.ammo = 1, .delay = 5, .crates = 1}},
    {.weapon = Weapon::LIGHTNING_STRIKE, .row = {.ammo = 1, .delay = 5, .crates = 1}},
    {.weapon = Weapon::EMERGENCY_TELEPORT, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::SHEEP_ON_A_ROPE, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::MOLE_GRENADE, .row = {.ammo = 2, .delay = 0, .crates = 2}},
    {.weapon = Weapon::CHAINSAW, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::MEGA_MORTAR, .row = {.ammo = 1, .delay = 3, .crates = 1}},
    {.weapon = Weapon::WHOOPSIE_CUSHION, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::WINGED_MONKEY, .row = {.ammo = 1, .delay = 3, .crates = 1}},
    {.weapon = Weapon::BOGGY_B, .row = {.ammo = 1, .delay = 4, .crates = 1}},
    {.weapon = Weapon::BOVINE_BLITZ, .row = {.ammo = 1, .delay = 6, .crates = 1}},
    {.weapon = Weapon::TELEPORT_GUN, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::TELESWAP, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::TELESHIELD, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::KNOCK_OUT, .row = {.ammo = 1, .delay = 1, .crates = 1}},
    {.weapon = Weapon::CRATE_STRIKE, .row = {.ammo = 1, .delay = 4, .crates = 1}},
    {.weapon = Weapon::EQUALISER, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::GRAVEDIGGER, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::WORM_CHARM, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::DRONE, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::TASTY_WORM_LICK, .row = {.ammo = 1, .delay = 3, .crates = 1}},
    {.weapon = Weapon::WORM_STINGER, .row = {.ammo = 1, .delay = 4, .crates = 1}},
    {.weapon = Weapon::W1_ROCKET, .row = {.ammo = 1, .delay = 8, .crates = 1}},
    {.weapon = Weapon::NORAS_VIRUS, .row = {.ammo = 1, .delay = 4, .crates = 1}},
    {.weapon = Weapon::CANNED_HEAT, .row = {.ammo = 1, .delay = 3, .crates = 1}},
    {.weapon = Weapon::HAILEYS_COMET, .row = {.ammo = 1, .delay = 8, .crates = 1}},
    {.weapon = Weapon::DICE_BOMB, .row = {.ammo = 1, .delay = 2, .crates = 1}},
    {.weapon = Weapon::CRACKER_JACK, .row = {.ammo = 1, .delay = 1, .crates = 1}},
    {.weapon = Weapon::VOODOO_DOLL, .row = {.ammo = 1, .delay = 4, .crates = 1}},
    {.weapon = Weapon::FLARE, .row = {.ammo = 1, .delay = 0, .crates = 1}},
    {.weapon = Weapon::EMP_GRENADE, .row = {.ammo = 1, .delay = 3, .crates = 1}},
}};

}  // namespace

std::array<BtWeaponRow, BT_WEAPON_COUNT> bt_starting_rows() {
    std::array<BtWeaponRow, BT_WEAPON_COUNT> rows{};
    for (const StartingRow& start : STARTING_ROWS) {
        rows[ids::bt_weapon_index(start.weapon)] = start.row;
    }

    return rows;
}

bool past_wa(std::span<const std::optional<TeamChoice>> teams) {
    const auto in_match = [](const auto& team) { return team.has_value(); };
    return std::ranges::any_of(teams.subspan(std::min(teams.size(), ids::WA_TEAMS)), in_match) ||
           std::ranges::any_of(teams, [](const auto& team) {
               return team && std::cmp_greater_equal(team->alliance, ids::WA_TEAM_COLOURS);
           });
}

BtChoice bt_for_teams(const BtChoice& choice, std::span<const std::optional<TeamChoice>> teams) {
    if (choice.on || !past_wa(teams)) {
        return choice;
    }

    return {.on = true, .weapons = false};
}

void apply_bt_choice(MatchSetup& setup, const BtChoice& choice) {
    if (!choice.on) {
        return;
    }

    setup.bt.on = true;
    setup.bt.sudden_death = choice.sudden_death;
    setup.bt.crafting = choice.crafting;
    setup.bt.vehicles = choice.vehicles;
    if (!choice.weapons) {
        setup.bt.rows = {};
        setup.bt.sentry_guns_on_land = 0;
        setup.bt.versions = {};
        return;
    }

    setup.bt.rows = choice.rows.value_or(bt_starting_rows());
    setup.bt.sentry_guns_on_land = choice.sentry_guns_on_land;
    setup.bt.versions = choice.versions;
    setup.bt.counts = choice.counts;
}

}  // namespace wh::sim::setup
