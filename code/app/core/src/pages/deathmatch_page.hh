// SPDX-License-Identifier: GPL-3.0-or-later
// The Deathmatch page (pages/deathmatch.rml): the saved teams the player
// plays, a row each with its rank, and a card with the lit team's rank, its
// deathmatch record and the match its rank calls for next, which a press
// plays, as WA's Deathmatch screen offers a team its next match.
#pragma once

#include <overlays/toast.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/game/missions/deathmatch.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace wh::app {

// The data model the Deathmatch page reads.
inline constexpr std::string_view DEATHMATCH_MODEL = "deathmatch";

// A saved team the page lists, and its place in the store.
struct DeathmatchTeam {
    std::int8_t place = 0;
    assets::Team team;
};

// What the page shows.
struct DeathmatchShown {
    // Whether the game's folder is set and holds the game's files.
    bool has_game = false;
    // The saved teams the player plays (no computer team), in the store's
    // order.
    std::span<const DeathmatchTeam> teams;
    // The ranks' names in the game's words, by step
    // (game::deathmatch_rank_names); a rank without one is named by its
    // number.
    std::span<const std::string> rank_names;
};

// The page's values: `rows`, a row a team with its `title`, the team's name,
// its `rank`, the rank's name, and its `number`, the rank out of the top
// rank, and the `action` that plays its next match; `listed`, whether there
// is a row; `no_game`, whether the game's folder is to be set first;
// `no_team`, whether no saved team is the player's; `lit`, which the lit
// row's `focus-shows` sets to its action; and the card's values with no
// team lit (deathmatch_card_values).
[[nodiscard]] rmlui::PageValues deathmatch_values(const DeathmatchShown& shown);

// The card's values for row `row`: `card`, whether it shows a team;
// `card_title`, its name; `card_rank`, its rank in words; `card_record`, its
// deathmatch games won and lost and its kills; `card_next`, the match its
// rank calls for; `card_action`, the action that plays it. Without such a
// row, no card.
[[nodiscard]] rmlui::PageValues deathmatch_card_values(const DeathmatchShown& shown, std::optional<std::size_t> row);

// The id of the page's row `row`, counted from 0 from the top.
[[nodiscard]] std::string deathmatch_row_id(std::size_t row);

// The page's model, with nothing listed. Made once, before the page shows.
[[nodiscard]] std::expected<void, std::string> add_deathmatch_model(rmlui::UI& ui);

// The page shows `shown`, and the card the team of row `row`.
void show_deathmatch(rmlui::UI& ui, const DeathmatchShown& shown, std::optional<std::size_t> row);

// The card shows the team of row `row`, the list as it was.
void show_deathmatch_card(rmlui::UI& ui, const DeathmatchShown& shown, std::size_t row);

// What the toast says after a Deathmatch match: won, lost or quit, the
// team's name, and its rank now, named as `rank_names` names it, with the
// unlock it gave.
[[nodiscard]] Toast::Words deathmatch_result_words(std::string_view team, const game::DeathmatchCounted& counted,
                                                   std::span<const std::string> rank_names);

// The row whose team's match a page's action asks to play, counted from 0;
// none for any other action.
[[nodiscard]] std::optional<std::size_t> deathmatch_chosen(std::string_view action);

}  // namespace wh::app
