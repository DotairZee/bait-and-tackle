// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot::Player -- the bot as a player in the app's match: on the turns of
// the teams it plays it thinks the turn through on a copy of the match, away
// from the app's frames, then its hands press the plan's keys on devices of
// its own, which the app gives the match in place of its player's for those
// turns. The match takes the keys as any player's, so its recording is a
// plain recording of players.
//
// The match runs on while the bot thinks, and nothing presses a key in it
// then, so the bot first plays the copy on idle for as long as it gives
// itself to think, and plans from there: its hands start at that very step
// of the match, which is the one its rehearsals start from.
//
// An offline match waits while its player's Escape menu shows. A network
// match goes on: a player may leave it while the bot thinks, and the menu
// takes the keys of the player the bot plays beside. So in a network match
// the bot looks, as its hands start, whether the match stands as the thought
// said it would, and after a while without its keys whether its plan still
// holds, and thinks again while the turn has the time. It plays the plan it
// has otherwise. Either way its keys go in as any player's, so the machines
// stay in step whatever it foresaw.
#pragma once

#include <wh/bot/arsenal.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/lull.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/ids/teams.hh>
#include <wh/sim/state/match_state.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace wh::bot {

// The most teams a match has, numbered from 1.
inline constexpr std::size_t MOST_TEAMS = ids::MOST_TEAMS;

// `difficulty` for each team.
[[nodiscard]] constexpr std::array<Difficulty, MOST_TEAMS> every_team(Difficulty difficulty) {
    std::array<Difficulty, MOST_TEAMS> all{};
    all.fill(difficulty);
    return all;
}

// The most rehearsed frames the player thinks a turn through in: about
// every plan a turn offers. Its clock (STOP_MARGIN_STEPS) stops it sooner
// on a machine that cannot rehearse them all in the hot seat's wait before
// an offline turn's time starts.
inline constexpr std::int64_t PLAYER_THINK_FRAMES = 1'000'000;
// The match's steps the bot gives itself to think a turn through: 5
// seconds of the match.
inline constexpr std::uint32_t PLAYER_THINK_STEPS = 250;
// The steps before its hands start at which a thought still going is
// stopped, so that the best plan so far is ready in time on a slow machine.
inline constexpr std::uint32_t STOP_MARGIN_STEPS = 25;
// In a network match, the times the bot thinks a turn through again, at
// most, and the time the turn must have left for it past the thought's own,
// in milliseconds: enough to play a plan in.
inline constexpr std::int32_t MOST_RETHINKS = 2;
inline constexpr std::int32_t RETHINK_PLAY_MS = 5'000;
// The steps its hands may miss once they started before their plan no longer
// holds.
inline constexpr std::uint32_t MOST_MISSED_STEPS = 25;
// The most threads a thought takes, however many the machine has.
inline constexpr std::size_t MOST_WORKERS = 12;

struct PlayerOptions {
    // The teams the bot plays, by their number less one.
    std::array<bool, MOST_TEAMS> teams{};
    std::int64_t think_frames = PLAYER_THINK_FRAMES;
    // More than STOP_MARGIN_STEPS, or the thought stops as it starts.
    std::uint32_t think_steps = PLAYER_THINK_STEPS;
    // Whether the bot tries rope turns too (ThinkOptions::rope). On by
    // default: over the expert replays it hurt the enemy more in rope
    // fights and no less in weapon fights.
    bool rope = true;
    // Whether the hands take a player's time (ThinkOptions::paced).
    bool paced = true;
    // Whether the bot sees what chance will decide (Moment::luck 0). Off, it
    // guesses with luck of its own each turn, as a player must; on only
    // where a turn is to play as it was rehearsed.
    bool foresees = false;
    // Whether each thought keeps to the time the app's frames give it
    // before its hands are due (ThinkOptions::clock), on whatever machine.
    // Off, the frames alone bound it, the same on every machine: for the
    // tests that compare thoughts.
    bool timed = true;
    // The threads each thought rehearses plans on (ThinkOptions::workers):
    // 0 for all the machine's but one, which the game keeps, at most
    // MOST_WORKERS.
    std::size_t workers = 0;
    // How lethal each team's worms are, by the team's number less one.
    std::array<Difficulty, MOST_TEAMS> difficulties = every_team(Difficulty::MEDIUM);
    // What each team's worms care about most, in the same order.
    std::array<Personality, MOST_TEAMS> personalities{};
    // Whether the hands miss as each team's difficulty has them
    // (ThinkOptions::misses).
    bool misses = true;
    // The community scheme whose rules every team keeps to
    // (ThinkOptions::rules).
    SchemeRules rules = SchemeRules::NONE;
};

class Player {
public:
    explicit Player(const PlayerOptions& options);
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;
    Player(Player&&) = delete;
    Player& operator=(Player&&) = delete;

    // Whether the bot plays `team` (from 1).
    [[nodiscard]] bool plays(std::uint32_t team) const;

    // The frame's keys, before the match's frame reads them, from the match
    // as it stands (`input` is the match's own, which `now` reads too).
    // Whether the turn is a team's the bot plays: the match then takes its
    // keys from devices(). The hands move once a step of the match, as in
    // their rehearsal, however often the app shows a frame.
    bool act(const Moment& now, controls::MatchInput& input);

    // The match goes on without the bot's keys, while an online match's
    // player has the Escape menu open. Once another turn starts the bot
    // drops the one it was at, and plays the next it comes back to anew.
    void sit_out(const sim::MatchState& state);

    // The bot's keys, buttons and pointer.
    [[nodiscard]] controls::Devices& devices() { return devices_; }

    // The match's step the hands start at on this turn.
    [[nodiscard]] std::uint32_t start_step() const { return start_step_; }

    // The bot is thinking a turn through.
    [[nodiscard]] bool thinking() const { return thinking_ != nullptr; }

    // The times the bot has thought this turn through again.
    [[nodiscard]] std::int32_t rethinks() const { return rethinks_; }

    // The thought the bot plays this turn, its plan and what its rehearsal
    // left, if it has one.
    [[nodiscard]] const Thought* thought() const { return playing_ ? &thought_ : nullptr; }

    // The worm `team` (from 1) is after when it is VENGEFUL: the last to hurt
    // it in an enemy team's turn; team 0 for none.
    [[nodiscard]] Turn grudge(std::uint32_t team) const { return grudges_.at(team - 1); }

    // The turns of `team` (from 1) that got nowhere up to now.
    [[nodiscard]] Lull lull(std::uint32_t team) const { return lulls_.of(team); }

private:
    // A thought under way, on a thread of its own, and what it reads.
    struct Thinking;

    // Thinks `turn` through from the match as it stands.
    void start_thinking(const Moment& now, const Turn& turn);
    // Lets the thought go without waiting for it: the match goes on, and a
    // network match's other players with it. Its thread ends soon after.
    void stop_thinking();
    // The bot thinks a network match's turn again: its plan no longer
    // holds at `now`, and the turn has the time.
    [[nodiscard]] bool thinks_again(const Moment& now) const;

    // As a turn starts, who hurt each team since the turn before did: the
    // worm that had that turn, which a VENGEFUL team is after; and whether
    // that turn hurt nobody.
    void note_grudges(const sim::MatchState& state, Turn turn);

    PlayerOptions options_;
    controls::Devices devices_;
    std::uint32_t last_team_ = 0;
    Turn turn_;
    // The match's last turn, each team's health as it started, and the worm
    // each team is after, by its number less one.
    Turn before_;
    std::vector<std::int32_t> health_before_;
    std::array<Turn, MOST_TEAMS> grudges_{};
    Lulls lulls_;
    std::unique_ptr<Thinking> thinking_;
    // The thoughts let go whose threads have not ended yet.
    std::vector<std::unique_ptr<Thinking>> let_go_;
    Thought thought_;
    // The worms as the thought said they would stand at its hands' start.
    std::vector<std::int32_t> foreseen_;
    std::int32_t rethinks_ = 0;
    std::optional<Hands> playing_;
    // The match's step the hands start at, and the one they last moved at.
    std::uint32_t start_step_ = 0;
    std::optional<std::uint32_t> moved_at_;
};

}  // namespace wh::bot
