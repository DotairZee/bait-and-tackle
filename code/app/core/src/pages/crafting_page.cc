// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/crafting_page.hh>

#include <wh/ids/weapon.hh>
#include <wh/renderer/match_view/hud/board_text.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace wh::app {

namespace {

using ids::Weapon;

constexpr std::string_view PICTURE_SOURCE = "picture:";
constexpr std::string_view INFINITY_SIGN = "\u221E";

// What each crafted kind does that the weapon it is made after doesn't.
std::string_view about(Weapon kind) {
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

std::string craft_note(sim::CraftRefusal refusal) {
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

std::string dismantle_note(sim::CraftRefusal refusal) {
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

std::string part_name(std::size_t part) {
    return std::string(renderer::match_view::crafting_part_name(static_cast<sim::CraftingPart>(part)));
}

std::string icon_of(Weapon kind) {
    return kind == Weapon::NONE ? std::string() : std::format("{}{}", PICTURE_SOURCE, bench_tile_id(kind));
}

// The parts of `counts` there are any of, `short` where `have` has fewer.
rmlui::PageRows part_rows(const sim::PartCounts& counts, const sim::PartCounts& have) {
    rmlui::PageRows rows;
    for (std::size_t part = 0; part < counts.size(); ++part) {
        if (counts.at(part) > 0) {
            rows.push_back({{"name", part_name(part)},
                            {"icon", std::format("{}{}", PICTURE_SOURCE, PART_PICTURES.at(part))},
                            {"count", std::to_string(counts.at(part))},
                            {"short", have.at(part) < counts.at(part)}});
        }
    }

    return rows;
}

std::string_view name_of(const BenchShown& shown, Weapon kind) {
    const std::size_t at = ids::weapon_index(kind);
    return at < shown.names.size() ? std::string_view(shown.names[at]) : std::string_view();
}

std::size_t alliance_of(const sim::MatchState& match, std::int32_t team) {
    return static_cast<std::size_t>(
        static_cast<std::uint8_t>(match.settings.roster.at(static_cast<std::size_t>(team - 1)).alliance));
}

std::string status(const BenchShown& shown, const sim::CraftingBench& bench) {
    if (shown.match.setup.bt.crafting.pace == sim::CraftingPace::SAME_TURN) {
        return "The bench makes or dismantles as often as your parts allow.";
    }

    if (bench.making != Weapon::NONE) {
        return std::format("Making: {}. You have it when your next turn starts.", name_of(shown, bench.making));
    }

    return bench.used != 0 || shown.waiting ? "The bench is free again when your next turn starts."
                                            : "The bench makes or dismantles one thing a turn.";
}

}  // namespace

std::string bench_tile_id(Weapon kind) { return std::format("{}{}", KIND_PICTURE, std::to_underlying(kind)); }

std::optional<Weapon> bench_tile_kind(std::string_view id) {
    if (!id.starts_with(KIND_PICTURE)) {
        return std::nullopt;
    }

    const std::string_view number = id.substr(KIND_PICTURE.size());
    std::size_t kind = 0;
    const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), kind);
    if (error != std::errc() || end != number.data() + number.size() || kind == 0 || kind >= ids::ALL_WEAPON_COUNT) {
        return std::nullopt;
    }

    return static_cast<Weapon>(kind);
}

std::vector<Weapon> bench_kinds(const sim::MatchState& match, std::int32_t team) {
    std::vector<Weapon> kinds;
    if (!match.setup.bt.crafting.on || sim::bench_of(match, team) == nullptr) {
        return kinds;
    }

    const std::size_t alliance = alliance_of(match, team);
    const auto add = [&](std::size_t first, std::size_t past) {
        for (std::size_t index = first; index < past; ++index) {
            const auto kind = static_cast<Weapon>(index);
            if (sim::craftable(match, kind) || (sim::recipe_of(kind) && sim::stock_count(match, alliance, kind) != 0)) {
                kinds.push_back(kind);
            }
        }
    };
    add(ids::WEAPON_COUNT + ids::BT_WEAPON_COUNT, ids::ALL_WEAPON_COUNT);
    add(1, ids::WEAPON_COUNT + ids::BT_WEAPON_COUNT);
    return kinds;
}

rmlui::PageValues crafting_page_values(const BenchShown& shown) {
    const sim::CraftingBench* bench = sim::bench_of(shown.match, shown.team);
    if (!shown.match.setup.bt.crafting.on || bench == nullptr) {
        return empty_crafting_values();
    }

    const std::size_t alliance = alliance_of(shown.match, shown.team);
    const auto refusal = [&shown](sim::CraftAction action, Weapon kind) {
        return sim::craft_refusal(shown.match, {.team = shown.team, .action = action, .weapon = kind});
    };
    const auto can = [&shown, &refusal](sim::CraftAction action, Weapon kind) {
        return !shown.waiting && refusal(action, kind) == sim::CraftRefusal::NONE;
    };
    const auto have = [&shown, alliance](Weapon kind) {
        const std::int32_t count = sim::stock_count(shown.match, alliance, kind);
        return count < 0 ? std::string(INFINITY_SIGN) : count == 0 ? std::string() : std::to_string(count);
    };

    rmlui::PageRows parts;
    for (std::size_t part = 0; part < bench->parts.size(); ++part) {
        parts.push_back({{"name", part_name(part)},
                         {"icon", std::format("{}{}", PICTURE_SOURCE, PART_PICTURES.at(part))},
                         {"have", std::to_string(bench->parts.at(part))}});
    }

    rmlui::PageRows crafted;
    rmlui::PageRows weapons;
    rmlui::PageRows utilities;
    for (const Weapon kind : bench_kinds(shown.match, shown.team)) {
        const bool makes = can(sim::CraftAction::MAKE, kind);
        rmlui::PageFields tile{{"id", bench_tile_id(kind)},
                               {"name", std::string(name_of(shown, kind))},
                               {"icon", icon_of(kind)},
                               {"have", have(kind)},
                               {"ready", makes},
                               {"off", !makes && !can(sim::CraftAction::BREAK_DOWN, kind)}};
        const bool utility = kind >= Weapon::JET_PACK && kind <= Weapon::CRATE_SHOWER;
        (ids::crafted_weapon(kind) ? crafted : utility ? utilities : weapons).push_back(std::move(tile));
    }

    const Weapon lit = shown.lit;
    const std::string stock = lit == Weapon::NONE ? std::string() : have(lit);
    const sim::PartCounts gives = sim::parts_from(lit).value_or(sim::PartCounts{});
    return {
        {"parts", std::move(parts)},
        {"crafted", std::move(crafted)},
        {"weapons", std::move(weapons)},
        {"utilities", std::move(utilities)},
        {"lit_name", std::string(name_of(shown, lit))},
        {"lit_icon", icon_of(lit)},
        {"lit_have", stock.empty() ? "You have none" : std::format("You have {}", stock)},
        {"lit_about", std::string(about(lit))},
        {"needs", part_rows(sim::recipe_of(lit).value_or(sim::PartCounts{}), bench->parts)},
        {"gives", part_rows(gives, gives)},
        {"can_craft", can(sim::CraftAction::MAKE, lit)},
        {"can_dismantle", can(sim::CraftAction::BREAK_DOWN, lit)},
        {"craft_note", craft_note(refusal(sim::CraftAction::MAKE, lit))},
        {"dismantle_note", dismantle_note(refusal(sim::CraftAction::BREAK_DOWN, lit))},
        {"back_to", std::format("#{}", bench_tile_id(lit))},
        {"status", status(shown, *bench)},
    };
}

rmlui::PageValues empty_crafting_values() {
    rmlui::PageValues values;
    for (const std::string_view list : {"parts", "crafted", "weapons", "utilities", "needs", "gives"}) {
        values.emplace(list, rmlui::PageRows{});
    }

    for (const std::string_view text :
         {"lit_name", "lit_icon", "lit_have", "lit_about", "craft_note", "dismantle_note", "status"}) {
        values.emplace(text, std::string());
    }

    values.emplace("back_to", std::string("none"));
    values.emplace("can_craft", false);
    values.emplace("can_dismantle", false);
    return values;
}

}  // namespace wh::app
