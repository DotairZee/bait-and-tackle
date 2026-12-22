// SPDX-License-Identifier: GPL-3.0-or-later
// The rows of Bait & Tackle's sudden death: what starts it, how many turns
// that waits for, and how often the water rises. The scheme's Sudden death tab
// has them for an offline match, and the lobby's Sudden death window for the
// game a player hosts.
#pragma once

#include <wh/match_setup/quick_options.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/sim/state/bt_match.hh>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace wh::app {

enum class SuddenDeathRow : std::uint8_t {
    START,
    TURNS,
    WATER,
};

// A step of one of the rows.
struct SuddenDeathStep {
    SuddenDeathRow row;
    match_setup::StepWay way;

    bool operator==(const SuddenDeathStep&) const = default;
};

// The step an action asks for: "sudden-death:", "start", "turns" or "water",
// then ":up" or ":down". None for any other action.
[[nodiscard]] std::optional<SuddenDeathStep> sudden_death_step(std::string_view action);

// The rule with the step made, going round at the ends. A start that counts
// turns comes with a count to begin from, and a step of the turns changes
// nothing under one that doesn't.
[[nodiscard]] sim::SuddenDeathRule stepped(sim::SuddenDeathRule rule, const SuddenDeathStep& step);

// The rule in a few words, for a row that shows all of it.
[[nodiscard]] std::string sudden_death_text(const sim::SuddenDeathRule& rule);

// What the rows show: `sudden_death_start`; `sudden_death_counts`, whether the
// start counts turns, so that their row shows, and its `sudden_death_turns`;
// and `water_timing`; each with what it does, as `sudden_death_start_help`.
[[nodiscard]] rmlui::PageValues sudden_death_values(const sim::SuddenDeathRule& rule);

// The rows' cards, as the scheme's rules' (scheme_rules_values).
[[nodiscard]] rmlui::PageRows sudden_death_cards(const sim::SuddenDeathRule& rule, std::string_view group);

}  // namespace wh::app
