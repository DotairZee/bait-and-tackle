// SPDX-License-Identifier: GPL-3.0-or-later
// What the crafting page (pages/crafting.rml) shows of an alliance's bench.
#pragma once

#include <wh/ids/weapon.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wh::app {

// The data model the page reads.
inline constexpr std::string_view CRAFTING_MODEL = "crafting";

// The pictures the page shows ("picture:" and one of these): each part's, by
// sim::CraftingPart, and before a kind's number, its icon's.
inline constexpr std::array<std::string_view, sim::CRAFTING_PARTS> PART_PICTURES{"part-scrap", "part-tape", "part-fuse",
                                                                                 "part-cog"};
inline constexpr std::string_view KIND_PICTURE = "craft-";

// The ids of the card's two buttons, which are what a press of them asks for
// too.
inline constexpr std::string_view CRAFT_ID = "craft-make";
inline constexpr std::string_view DISMANTLE_ID = "craft-dismantle";
// What closes the page.
inline constexpr std::string_view CLOSE_BENCH_ACTION = "crafting:close";

struct BenchShown {
    const sim::MatchState& match;
    // The team the page orders for, 1-based, whose alliance's bench it is.
    std::int32_t team = 0;
    // The tile the card tells about.
    ids::Weapon lit = ids::Weapon::NONE;
    // An order given isn't in the match yet.
    bool waiting = false;
    // Each kind's name.
    std::span<const std::string> names;
};

// The page's values: `parts`, a row for each part with its `name`, `icon` and
// `have`; the tiles, `crafted`, the kinds only a bench makes, `weapons` and
// `utilities`, a row each with its `id` ("craft-88"), `name`, `icon`, `have`,
// how many the alliance has, empty for none, `ready`, whether the bench can
// make it now, and `off`, whether it can neither make nor dismantle it. The
// card's: `lit_name`, `lit_icon`, `lit_have`, `lit_about`, what a crafted kind
// does, empty for the others, `needs` and `gives`, a row for each part it
// takes and it breaks down to with `name`, `icon`, `count` and `short`,
// whether the alliance has fewer, `can_craft` and `can_dismantle`,
// `craft_note` and `dismantle_note`, why not, and `back_to`, where Left goes
// from the buttons. And `status`, what the bench is doing.
[[nodiscard]] rmlui::PageValues crafting_page_values(const BenchShown& shown);
// The same with nothing in it, as the model is made.
[[nodiscard]] rmlui::PageValues empty_crafting_values();

// The kinds the page has a tile for, in its order: those the match's bench
// makes, and any other the alliance has to dismantle.
[[nodiscard]] std::vector<ids::Weapon> bench_kinds(const sim::MatchState& match, std::int32_t team);

// The tile's id, and the kind a tile's id names.
[[nodiscard]] std::string bench_tile_id(ids::Weapon kind);
[[nodiscard]] std::optional<ids::Weapon> bench_tile_kind(std::string_view id);

}  // namespace wh::app
