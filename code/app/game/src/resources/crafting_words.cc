// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/crafting_words.hh>

#include <format>

namespace wh::game {

using ids::Weapon;

std::string_view crafted_about(Weapon kind) {
    switch (kind) {
    case Weapon::TRIPLE_BARREL_SHOTGUN:
        return "A Shotgun with three shots, 20 damage each, that push harder.";
    case Weapon::LASER_SHOTGUN:
        return "A Shotgun with a laser to aim by. Its shots push harder.";
    case Weapon::MEGA_PUNCH:
        return "A Fire Punch for 35 damage that throws worms farther.";
    case Weapon::ALLOY_BAT:
        return "A Baseball Bat for 40 damage that hits worms farther.";
    case Weapon::DOUBLE_PROD:
        return "Two Prods in one turn.";
    case Weapon::FURIOUS_PROD:
        return "A Prod that hurts a little and pushes much harder.";
    case Weapon::BAZOOKA_PIE:
        return "A Bazooka shell that sets fire to where it lands.";
    case Weapon::HOMING_CLUSTILE:
        return "A Homing Missile that throws clusters back off what it hits.";
    case Weapon::CLUSTER_BOMB_MK2:
        return "A Cluster Bomb with ten clusters.";
    case Weapon::DELAYED_CLUSTERS:
        return "A Cluster Bomb whose clusters lie two seconds before they go off.";
    case Weapon::HOLY_MINE_GRENADE:
        return "A Holy Hand Grenade that throws three mines.";
    case Weapon::POISONED_DYNAMITE:
        return "Dynamite that leaves a cloud of poison gas.";
    case Weapon::BARBECUED_SHEEP:
        return "A Sheep that sets fire to where it goes off.";
    case Weapon::SUPER_FLATULENCE_SHEEP:
        return "A Super Sheep that trails poison gas as it flies.";
    case Weapon::AGILE_OLD_LADY:
        return "An Old Woman who hurries.";
    case Weapon::DEMON_STRIKE:
        return "An Air Strike whose bombs set fire to the land.";
    case Weapon::STINKING_CARPET_BOMB:
        return "A Carpet Bomb that leaves poison gas at every bounce.";
    case Weapon::FULL_BLOW_TORCH:
        return "A Blow Torch that burns longer and hurts more.";
    case Weapon::SAFE_TELEPORT:
        return "A Teleport with ten seconds to walk away after it.";
    case Weapon::WORMAGEDDON:
        return "An Armageddon whose meteors leave fire and poison gas.";
    default:
        return {};
    }
}

std::string_view craft_note(sim::CraftRefusal refusal) {
    switch (refusal) {
    case sim::CraftRefusal::TOO_FEW_PARTS:
        return "Not enough parts";
    case sim::CraftRefusal::ENDLESS:
        return "It never runs out";
    case sim::CraftRefusal::NO_RECIPE:
        return "It can't be used on this map";
    case sim::CraftRefusal::OFF:
        return "The team is out of the match";
    // The status line says when it is free again.
    case sim::CraftRefusal::BENCH_USED:
    case sim::CraftRefusal::ORDER_WAITS:
    case sim::CraftRefusal::NONE_LEFT:
    case sim::CraftRefusal::NONE:
        break;
    }

    return {};
}

std::string_view dismantle_note(sim::CraftRefusal refusal) {
    switch (refusal) {
    case sim::CraftRefusal::ENDLESS:
        return "It never runs out, so it gives no parts";
    case sim::CraftRefusal::NONE_LEFT:
        return "You have none";
    case sim::CraftRefusal::OFF:
    case sim::CraftRefusal::NO_RECIPE:
    case sim::CraftRefusal::BENCH_USED:
    case sim::CraftRefusal::ORDER_WAITS:
    case sim::CraftRefusal::TOO_FEW_PARTS:
    case sim::CraftRefusal::NONE:
        break;
    }

    return {};
}

std::string bench_status(sim::CraftingPace pace, const sim::CraftingBench& bench, std::string_view making,
                         bool waiting) {
    if (pace == sim::CraftingPace::SAME_TURN) {
        return waiting ? "On its way to the bench." : "Craft and dismantle as often as your parts allow.";
    }

    if (bench.making != Weapon::NONE) {
        return std::format("Making: {}. You have it when your next turn starts.", making);
    }

    return bench.used != 0 || waiting ? "The bench is free again when your next turn starts."
                                      : "The bench makes or dismantles one thing a turn.";
}

}  // namespace wh::game
