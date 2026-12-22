// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sim/crafting/recipes.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>

namespace wh::sim {

namespace {

struct Recipe {
    Weapon weapon = Weapon::NONE;
    PartCounts parts{};
};

// Scrap, tape, fuses and cogs. First what Worms W.M.D has a recipe for.
constexpr std::array RECIPES{
    Recipe{.weapon = Weapon::BAZOOKA, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::GRENADE, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::MINE, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::SHOTGUN, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::UZI, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::BLOW_TORCH, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::KAMIKAZE, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::CLUSTER_BOMB, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::FIRE_PUNCH, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::PROD, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::GIRDER, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::PARACHUTE, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::MINIGUN, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::HOMING_MISSILE, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::BASEBALL_BAT, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::DYNAMITE, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::SHEEP, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::NINJA_ROPE, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::TELEPORT, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::SELECT_WORM, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::SHEEP_LAUNCHER, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::JET_PACK, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::AIR_STRIKE, .parts = {8, 2, 1, 0}},
    Recipe{.weapon = Weapon::MINE_STRIKE, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::HOLY_GRENADE, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::OLD_WOMAN, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::BANANA_BOMB, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::SUPER_SHEEP, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::MING_VASE, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::CARPET_BOMB, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::SUPER_BANANA, .parts = {8, 6, 2, 1}},
    Recipe{.weapon = Weapon::DONKEY, .parts = {8, 4, 4, 2}},
    Recipe{.weapon = Weapon::ARMAGEDDON, .parts = {8, 4, 4, 2}},
    Recipe{.weapon = Weapon::STICKY_GRENADE, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::SENTRY_GUN, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::ELECTROMAGNET, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::GAS_GRENADE, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::PHONE_BATTERY, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::UNWANTED_PRESENT, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::DRONE, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::TASTY_WORM_LICK, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::WORM_STINGER, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::W1_ROCKET, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::BUNKER_BUSTER, .parts = {8, 2, 1, 0}},
    Recipe{.weapon = Weapon::OMG_STRIKE, .parts = {8, 4, 4, 2}},
    // The crafted kinds.
    Recipe{.weapon = Weapon::DOUBLE_PROD, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::FURIOUS_PROD, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::MEGA_PUNCH, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::DELAYED_CLUSTERS, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::FULL_BLOW_TORCH, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::TRIPLE_BARREL_SHOTGUN, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::LASER_SHOTGUN, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::BAZOOKA_PIE, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::CLUSTER_BOMB_MK2, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::ALLOY_BAT, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::HOMING_CLUSTILE, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::POISONED_DYNAMITE, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::BARBECUED_SHEEP, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::SAFE_TELEPORT, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::AGILE_OLD_LADY, .parts = {8, 6, 1, 0}},
    Recipe{.weapon = Weapon::DEMON_STRIKE, .parts = {8, 6, 1, 0}},
    Recipe{.weapon = Weapon::HOLY_MINE_GRENADE, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::SUPER_FLATULENCE_SHEEP, .parts = {8, 6, 2, 1}},
    Recipe{.weapon = Weapon::STINKING_CARPET_BOMB, .parts = {8, 6, 2, 1}},
    Recipe{.weapon = Weapon::WORMAGEDDON, .parts = {8, 6, 4, 2}},
    // Then WA's that Worms W.M.D never had, priced as its weapons of about
    // the same worth.
    Recipe{.weapon = Weapon::HANDGUN, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::MORTAR, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::LONGBOW, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::DRAGON_BALL, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::PNEUMATIC_DRILL, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::BUNGEE, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::SUICIDE_BOMBER, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::BRIDGEKIT, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::AXE, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::PETROL_BOMB, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::HOMING_PIGEON, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::FLAME_THROWER, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::MOLE_BOMB, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::SKUNK, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::FREEZE, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::NAPALM_STRIKE, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::MAD_COW, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::SALLY_ARMY, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::POSTAL_STRIKE, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::MOLE_SQUADRON, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::SHEEP_STRIKE, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::MB_BOMB, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::SCALES, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::AQUA_SHEEP, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::MAGIC_BULLET, .parts = {8, 6, 2, 1}},
    Recipe{.weapon = Weapon::EARTH_QUAKE, .parts = {8, 4, 4, 2}},
    Recipe{.weapon = Weapon::NUCLEAR_BOMB, .parts = {8, 4, 4, 2}},
    // Its utilities.
    Recipe{.weapon = Weapon::LOWGRAVITY, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::FASTWALK, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::LASERSIGHT, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::CRATESPY, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::INVISIBILITY, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::DOUBLE_TIME, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::DAMAGEX2, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::CRATE_SHOWER, .parts = {8, 4, 2, 1}},
    // And Bait & Tackle's from the other games.
    Recipe{.weapon = Weapon::BOOMERANG, .parts = {2, 2, 0, 0}},
    Recipe{.weapon = Weapon::HOMING_CLUSTER_BOMB, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::BUFFALO_OF_LIES, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::HOMING_AIR_STRIKE, .parts = {8, 6, 1, 0}},
    Recipe{.weapon = Weapon::CLONED_SHEEP, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::BLACK_HOLE_GRENADE, .parts = {8, 4, 4, 2}},
    Recipe{.weapon = Weapon::EMERGENCY_TELEPORT, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::TERMITES, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::MARKED_FOR_DEATH, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::GAS_PUMP, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::FERRETS, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::POISON_STRIKE, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::WORSHIP, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::STEAL, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::SUPER_BUNKER_BUSTER, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::LIGHTNING_STRIKE, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::WHOOPSIE_CUSHION, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::CRACKER_JACK, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::FLARE, .parts = {2, 1, 0, 0}},
    Recipe{.weapon = Weapon::TELEPORT_GUN, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::TELESWAP, .parts = {4, 2, 0, 0}},
    Recipe{.weapon = Weapon::NORAS_VIRUS, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::DICE_BOMB, .parts = {4, 4, 0, 0}},
    Recipe{.weapon = Weapon::CHAINSAW, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::KNOCK_OUT, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::WINGED_MONKEY, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::GRAVEDIGGER, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::EMP_GRENADE, .parts = {4, 2, 1, 0}},
    Recipe{.weapon = Weapon::BOGGY_B, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::TELESHIELD, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::WORM_CHARM, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::CANNED_HEAT, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::VOODOO_DOLL, .parts = {4, 4, 1, 0}},
    Recipe{.weapon = Weapon::SHEEP_ON_A_ROPE, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::MOLE_GRENADE, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::MEGA_MORTAR, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::EQUALISER, .parts = {8, 4, 1, 0}},
    Recipe{.weapon = Weapon::CRATE_STRIKE, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::HAILEYS_COMET, .parts = {8, 4, 2, 1}},
    Recipe{.weapon = Weapon::BOVINE_BLITZ, .parts = {8, 4, 4, 2}},
};

// By PartSupply.
constexpr std::array<PartCounts, PART_SUPPLIES> STARTING_PARTS{
    {{0, 0, 0, 0}, {4, 2, 1, 1}, {8, 6, 2, 2}, {12, 10, 6, 3}}};

}  // namespace

std::optional<PartCounts> recipe_of(Weapon weapon) {
    const auto* const found = std::ranges::find(RECIPES, weapon, &Recipe::weapon);
    return found != RECIPES.end() ? std::optional(found->parts) : std::nullopt;
}

std::optional<PartCounts> parts_from(Weapon weapon) {
    std::optional<PartCounts> parts = recipe_of(weapon);
    if (parts) {
        // Every recipe has some part.
        *std::ranges::find_if(parts->rbegin(), parts->rend(), [](std::int32_t count) { return count != 0; }) = 0;
    }

    return parts;
}

PartCounts starting_parts(PartSupply supply) { return STARTING_PARTS.at(static_cast<std::size_t>(supply)); }

}  // namespace wh::sim
