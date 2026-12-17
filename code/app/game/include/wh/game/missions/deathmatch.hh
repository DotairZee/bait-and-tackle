// SPDX-License-Identifier: GPL-3.0-or-later
// WA.exe's Deathmatch screen: one of the player's teams against the computer
// teams its rank calls for, on the built-in Intermediate with one win
// needed and a random map, and what the team keeps of it: its rank, which a
// win raises and a loss or a quit lowers, the unlock the top rank grants,
// and its deathmatch statistics.
#pragma once

#include <wh/assets/game_files/builtin_schemes.hh>
#include <wh/assets/game_files/team.hh>
#include <wh/assets/text/language_ids.hh>
#include <wh/game/match/match.hh>
#include <wh/sim/match/round_results.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace wh::game {

// The top rank, which a team keeps once it has it; a win raises the rank by
// two, a loss or a quit lowers it by one, down to 0.
inline constexpr std::int8_t TOP_DEATHMATCH_RANK = 40;
// The line-ups, and the ranks' names, one for every two ranks (a rank's
// step is its half): Private (step 0) to the top rank's (step 20).
inline constexpr std::size_t DEATHMATCH_STEPS = 21;

// A computer team the player's team meets: WA's computer at `cpu_level`, 1
// to 5, with `worms` worms.
struct DeathmatchOpponent {
    std::int8_t cpu_level = 1;
    std::int8_t worms = 1;

    friend bool operator==(const DeathmatchOpponent&, const DeathmatchOpponent&) = default;
};

// The match a rank calls for: the player's team's worms and the computer
// teams it meets, one to five, all of them allied.
struct DeathmatchLineUp {
    std::int8_t team_worms = 1;
    std::vector<DeathmatchOpponent> opponents;

    friend bool operator==(const DeathmatchLineUp&, const DeathmatchLineUp&) = default;
};

// The rank's step: half the rank, 0 for a rank below 0 and the last step for
// one past the top.
[[nodiscard]] std::size_t deathmatch_step(std::int8_t rank);

// The match `rank` calls for, as WA's table has it: from eight worms against
// three level 1 teams of one worm at step 0 to two worms against five level
// 5 teams at the last.
[[nodiscard]] DeathmatchLineUp deathmatch_line_up(std::int8_t rank);

// The name of `rank` in the game's words: TEAMRANK_0 to TEAMRANK_20, by its
// step.
[[nodiscard]] assets::LanguageString deathmatch_rank_name(std::int8_t rank);

// The ranks' names in the game's words, by step, as the game's files in
// `game_folder` have them; without the files each is its key.
[[nodiscard]] std::vector<std::string> deathmatch_rank_names(const std::filesystem::path& game_folder);

// The seed of a Deathmatch match, its map's and its rolling seed, from
// `random`, as WA makes it from the time: (random mod 210516) * 10201 + 10200.
[[nodiscard]] std::uint32_t deathmatch_seed(std::uint32_t random);

// How a Deathmatch match ended for the player's team, the match's first.
enum class DeathmatchOutcome : std::uint8_t {
    // The round didn't end, or the player quit it: no statistics are kept,
    // and the rank goes down as for a loss.
    QUIT,
    LOST,
    WON,
};

// What WA's screen makes of the match. A round that hasn't ended, or that the
// player quit, is QUIT. The player's team won when it leads the standings
// (the round's top team is the first), the round ended neither drawn nor in
// a fault, and, under a snapshot rule, the match lasted 15 seconds or more
// and its last turn 5 or more; any other end is LOST.
[[nodiscard]] DeathmatchOutcome deathmatch_outcome(const sim::RoundResults& results);

// A Deathmatch match counted.
struct DeathmatchCounted {
    DeathmatchOutcome outcome = DeathmatchOutcome::QUIT;
    std::int8_t rank_before = 0;
    std::int8_t rank = 0;
    // God Worms, granted as the team reaches the top rank, when the team
    // file didn't have it.
    std::optional<assets::TeamUnlock> unlocked;

    friend bool operator==(const DeathmatchCounted&, const DeathmatchCounted&) = default;
};

// The rank of the team at `place` in `file` after the match: two up for a
// win, to the top rank, which grants God Worms past rank 39; one down for a
// loss or a quit, to 0. A team `file` doesn't have keeps nothing.
[[nodiscard]] DeathmatchCounted count_deathmatch(assets::TeamFile& file, std::size_t place, DeathmatchOutcome outcome);

// The match WA's Deathmatch screen starts for `team`, the saved team at
// `store_index`, from the game's files in `game_folder` and its built-in
// schemes `builtins`: built-in Intermediate with one win needed; the team in
// alliance 0 with the worms its rank calls for; the computer teams in
// alliance 1, named and their worms named in the game's words (computer
// teams 1 to 5), speaking the base language from the game's own folder,
// with the computer teams' fanfare; a random map from deathmatch_seed() of
// `random`, the match's rolling seed too. The Escape menu leaves out the draw,
// sudden death and the wins.
[[nodiscard]] std::expected<LocalChoices, std::string> deathmatch_choices(const std::filesystem::path& game_folder,
                                                                          const assets::BuiltinSchemes& builtins,
                                                                          const assets::Team& team,
                                                                          std::int8_t store_index,
                                                                          std::uint32_t random);

}  // namespace wh::game
