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
#pragma once

#include <wh/bot/arsenal.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <vector>

namespace wh::bot {

// The most teams a match has, numbered from 1.
inline constexpr std::size_t MOST_TEAMS = 6;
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
    std::array<Difficulty, MOST_TEAMS> difficulties{Difficulty::MEDIUM, Difficulty::MEDIUM, Difficulty::MEDIUM,
                                                    Difficulty::MEDIUM, Difficulty::MEDIUM, Difficulty::MEDIUM};
    // What each team's worms care about most, in the same order.
    std::array<Personality, MOST_TEAMS> personalities{};
    // Whether the hands miss as each team's difficulty has them
    // (ThinkOptions::misses).
    bool misses = true;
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

    // The bot's keys, buttons and pointer.
    [[nodiscard]] controls::Devices& devices() { return devices_; }

    // The match's step the hands start at on this turn.
    [[nodiscard]] std::uint32_t start_step() const { return start_step_; }

    // The bot is thinking a turn through.
    [[nodiscard]] bool thinking() const { return thinking_.valid(); }

    // The thought the bot plays this turn, its plan and what its rehearsal
    // left, if it has one.
    [[nodiscard]] const Thought* thought() const { return playing_ ? &thought_ : nullptr; }

    // The worm `team` (from 1) is after when it is VENGEFUL: the last to hurt
    // it in another team's turn; team 0 for none.
    [[nodiscard]] Turn grudge(std::uint32_t team) const { return grudges_.at(team - 1); }

private:
    struct Copy;

    void stop_thinking();

    // As a turn starts, who hurt each team since the turn before did: the
    // worm that had that turn, which a VENGEFUL team is after.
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
    std::unique_ptr<Copy> copy_;
    std::atomic<bool> stop_{false};
    std::future<Thought> thinking_;
    Thought thought_;
    std::optional<Hands> playing_;
    // The match's step the hands start at, and the one they last moved at.
    std::uint32_t start_step_ = 0;
    std::optional<std::uint32_t> moved_at_;
};

}  // namespace wh::bot
