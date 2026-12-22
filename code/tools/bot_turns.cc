// SPDX-License-Identifier: GPL-3.0-or-later
// wh-bot-turns: the bot in players' places. The tool plays each replay
// through wh-match-engine, as wh-sim-replay does, and at the start of every
// turn (the worms' placing left out) lets wh-bot think the turn through from
// the match as it stands, for the team whose turn it is: its plans
// rehearsed on copies of the match, the player's keys pressed by the bot's
// hands. The replay then plays on as its player played it. Each turn is
// written as one line of JSON beside what the player did:
//
//   wh-bot-turns [--game-dir DIR] [--think N] [--most-turns N] [--rope] [--difficulty LEVEL]
//                [--personality NAME] [--deadline-ms N] [--workers N] [--as-app]
//                OUT-DIR FILE.WAgame|FILE.BTgame|DIRECTORY...
//
// OUT-DIR/NAME.jsonl gets a line for each turn: the turn's number (counted
// as wh-sim-replay --facts counts them), its team and worm, the teams'
// health as it starts, as the player left it by the next turn's start, what
// the player's turn changed for its worm (wh::tools::turn_use()), and the
// bot's choice: its item (the game's weapon id), its plan in words, what
// it was worth, and the teams' health its rehearsal left. --think is the
// rehearsed frames a turn's thought takes, in thousands: 250 (the app's
// budget) by default. With --rope the bot tries rope turns built a move at
// a time too (wh::bot::ThinkOptions::rope). --difficulty is easy, medium
// (the default), hard or expert (wh::bot::Difficulty), and --personality is
// balanced (the default), reckless, tactical, vengeful or knock-off
// (wh::bot::Personality). --deadline-ms stops each
// thought after that many milliseconds of the clock on the wall, as the
// app's player stops it when its turn's keys are due, and paces the plan as
// the app's does; each line then also says how long the thought took.
// --workers is the threads each thought rehearses on (1 by default). With
// --as-app each turn is thought through as the app's player thinks it: from
// the match wh::bot::PLAYER_THINK_STEPS after the turn starts, where its
// hands will find it, with the luck it guesses (not foreseen), so that a
// turn of a match against the app's bot is thought again as it was. The
// game's folder is --game-dir's, else the current folder.
#include <wh/bot/arsenal.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/judge.hh>
#include <wh/bot/lull.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/player.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/match_engine/playback.hh>
#include <wh/match_setup/game_schemes.hh>
#include <wh/match_setup/match_setup.hh>
#include <wh/match_setup/replay_map.hh>
#include <wh/match_setup/replay_request.hh>
#include <wh/protocol/wagame.hh>
#include <wh/protocol/wagame_header.hh>
#include <wh/sim/match.hh>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>  // NOLINT: --deadline-ms times a thought by the clock on the wall
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>  // NOLINT: --deadline-ms stops a thought from a timer of its own
#include <utility>
#include <vector>

#include "bot_tastes.hh"
#include "bot_turn_use.hh"

namespace {

namespace fs = std::filesystem;
namespace wagame = wh::protocol::wagame;

// The app's thought: wh::bot::PLAYER_THINK_FRAMES.
constexpr std::int64_t DEFAULT_THINK_THOUSANDS = 250;
constexpr std::int64_t THOUSAND = 1000;

std::vector<std::uint8_t> file_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> bytes;
    std::ranges::transform(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>(),
                           std::back_inserter(bytes), [](char byte) { return static_cast<std::uint8_t>(byte); });
    return bytes;
}

std::string list(std::span<const std::int32_t> values) {
    std::string out = "[";
    for (std::size_t index = 0; index < values.size(); ++index) {
        out += std::format("{}{}", index == 0 ? "" : ",", values[index]);
    }

    return out + "]";
}

// A plan's words as a JSON string.
std::string json_text(std::string_view text) {
    std::string out = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\') {
            out += '\\';
        }

        out += letter;
    }

    return out + "\"";
}

// The keys of each of the replay's players, each a player at its own
// machine's keyboard: it hears the match from its start, as the match's own
// input does, so its team's turn takes the keyboard as the turn starts.
class Players final : public wh::sim::MatchObserver {
public:
    explicit Players(const wh::sim::MatchState& state) {
        const std::size_t teams = std::min<std::size_t>(state.settings.team_count, state.settings.roster.size());
        for (std::size_t team = 0; team < teams; ++team) {
            const std::int32_t player = state.settings.roster.at(team).player;
            if (std::ranges::find(players_, player, &Keys::player) == players_.end()) {
                Keys& keys = players_.emplace_back(player);
                keys.input.set_own_panel(true);
                keys.input.set_mouse_bound(true);
                keys.input.set_player(player);
            }
        }
    }

    void on_event(const wh::sim::MatchEvent& event) noexcept override {
        for (Keys& keys : players_) {
            keys.input.on_event(event);
        }
    }

    // After each step, as the match's input settles.
    void settle(const wh::sim::MatchState& state) {
        for (Keys& keys : players_) {
            keys.input.settle(state, keys.devices);
        }
    }

    // The keys of the player of `team` (from 1).
    [[nodiscard]] const wh::controls::MatchInput& of(const wh::sim::MatchState& state, std::uint32_t team) const {
        const std::int32_t player = state.settings.roster.at(team - 1).player;
        return std::ranges::find(players_, player, &Keys::player)->input;
    }

private:
    struct Keys {
        explicit Keys(std::int32_t whose)
            : player(whose)
            , input(wh::controls::ActionReader(wh::controls::EdgeModel::WA, wh::controls::default_bindings())) {}

        std::int32_t player;
        wh::controls::MatchInput input;
        wh::controls::Devices devices;
    };

    // A deque: an input is never moved once made, as it holds its places.
    std::deque<Keys> players_;
};

// The turns of one replay, each thought through by the bot as it starts and
// written once the next turn starts, with what the player left.
class TurnThinker {
public:
    TurnThinker(std::ofstream& out, std::int64_t think_frames, std::size_t most_turns, bool rope,
                wh::bot::Difficulty difficulty, wh::bot::Personality personality, std::int64_t deadline_ms,
                std::size_t workers, bool as_app)
        : out_(out)
        , think_frames_(think_frames)
        , most_turns_(most_turns)
        , rope_(rope)
        , difficulty_(difficulty)
        , personality_(personality)
        , deadline_ms_(deadline_ms)
        , workers_(workers)
        , as_app_(as_app) {}

    void after_step(const wh::sim::MatchState& state, const Players& players) {
        ++step_;
        const auto& manager = state.objects.get<wh::sim::Manager>(state.objects.root());
        const std::uint32_t team = manager.turn.team;
        if (team == 0 || (team == turn_.team && manager.turn.worm == turn_.worm)) {
            return;
        }

        finish(state);
        ++number_;
        if (team != turn_.team) {
            lulls_.note(state, {.team = team, .worm = manager.turn.worm});
        }

        turn_ = {.team = team, .worm = manager.turn.worm};
        // A computer team's turn is WA's computer's: the bot plays only a
        // player's team.
        if (manager.turn.cursors.placing_worms != 0 || thought_turns_ >= most_turns_ || wh::bot::replay_due(state) ||
            state.settings.roster.at(team - 1).player < 0) {
            return;
        }

        think(state, players.of(state, team));
    }

    // The last turn, at the replay's end.
    void close(const wh::sim::MatchState& state) { finish(state); }

    [[nodiscard]] std::size_t thought_turns() const { return thought_turns_; }

private:
    void think(const wh::sim::MatchState& state, const wh::controls::MatchInput& input) {
        const wh::controls::Devices devices;
        const wh::bot::Moment moment{.state = state,
                                     .input = input,
                                     .devices = devices,
                                     .now_ms = step_ * wh::bot::FRAME_MS,
                                     .timing = {},
                                     .online = state.setup.network,
                                     .luck = as_app_ ? wh::bot::luck_after(state.data.frame.frame, turn_.team) : 0};
        // As the app's player thinks: from the match as its hands will find
        // it, PLAYER_THINK_STEPS on, with luck of its own.
        std::unique_ptr<wh::bot::Rehearsal> ahead;
        std::optional<wh::bot::Moment> later;
        if (as_app_) {
            ahead = std::make_unique<wh::bot::Rehearsal>(moment);
            wh::bot::Hands idle({}, turn_);
            for (std::uint32_t step = 0; step < wh::bot::PLAYER_THINK_STEPS; ++step) {
                ahead->frame(idle);
            }

            later.emplace(ahead->moment());
            later->luck = wh::bot::luck_after(moment.luck, 1);
        }

        const wh::bot::Moment& from = later ? *later : moment;
        std::atomic<bool> stop = false;
        std::mutex lock;
        std::condition_variable_any woken;
        const auto started = std::chrono::steady_clock::now();
        std::jthread timer;
        if (deadline_ms_ > 0) {
            timer = std::jthread([&](const std::stop_token& done) {
                std::unique_lock held(lock);
                static_cast<void>(
                    woken.wait_for(held, done, std::chrono::milliseconds(deadline_ms_), [] { return false; }));
                // The thought ended first: nothing to stop.
                if (!done.stop_requested()) {
                    stop = true;
                }
            });
        }

        // The thought's clock, as the app's player gives it one.
        class Deadline final : public wh::bot::ThinkClock {
        public:
            Deadline(std::chrono::steady_clock::time_point started, std::int64_t ms) : started_(started), ms_(ms) {}

            [[nodiscard]] std::int64_t ms_left() const override {
                return ms_ - std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                                   started_)
                                 .count();
            }

        private:
            std::chrono::steady_clock::time_point started_;
            std::int64_t ms_;
        };

        const Deadline deadline(started, deadline_ms_);
        const wh::bot::Thought thought = wh::bot::think(
            from, turn_,
            {.most_frames = think_frames_,
             .stop = deadline_ms_ > 0 ? &stop : nullptr,
             .clock = deadline_ms_ > 0 ? &deadline : nullptr,
             .taste = {.difficulty = difficulty_, .personality = personality_, .lull = lulls_.of(turn_.team)},
             .rope = rope_,
             .misses = as_app_,
             .workers = workers_,
             .paced = deadline_ms_ > 0});
        timer.request_stop();
        const auto took =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
        pending_ = std::format(
            R"({{"turn":{},"team":{},"worm":{},"step":{},"before":{},"bot":{{"weapon":{},"plan":{},"value":{},"after":{},"plans":{},"frames":{},"ms":{},"stopped":{}}})",
            number_, turn_.team, turn_.worm, step_, list(wh::bot::healths(state)), std::to_underlying(thought.weapon),
            json_text(thought.plan.words), thought.value, list(thought.after), thought.plans_tried, thought.frames,
            took.count(), stop.load());
        stood_ = wh::tools::standing(state, turn_);
        ++thought_turns_;
    }

    void finish(const wh::sim::MatchState& state) {
        if (pending_.empty()) {
            return;
        }

        std::println(out_, R"({},"player_after":{},"player":{}}})", pending_, list(wh::bot::healths(state)),
                     json_text(wh::tools::turn_use(stood_, wh::tools::standing(state, turn_))));
        out_.flush();
        pending_.clear();
    }

    std::ofstream& out_;
    std::int64_t think_frames_;
    std::size_t most_turns_;
    bool rope_;
    wh::bot::Difficulty difficulty_;
    wh::bot::Personality personality_;
    std::int64_t deadline_ms_;
    std::size_t workers_;
    bool as_app_;
    std::uint64_t step_ = 0;
    std::size_t number_ = 0;
    std::size_t thought_turns_ = 0;
    wh::bot::Turn turn_;
    wh::bot::Lulls lulls_;
    std::string pending_;
    wh::tools::Standing stood_;  // the turn's worm as the turn starts
};

// Plays `path` with the bot thinking each turn; the line said of it.
std::string play(const fs::path& path, const wh::filesystem::GameFolder& folder, TurnThinker& thinker) {
    const auto bytes = file_bytes(path);
    const auto file = wagame::parse(bytes);
    if (!file) {
        return "the file does not parse";
    }

    const auto header = wagame::parse_header(file->header, file->container_format);
    if (!header) {
        return "the header does not parse";
    }

    const auto builtins = wh::match_setup::game_builtin_schemes(folder);
    if (!builtins) {
        return "the game's built-in schemes don't read";
    }

    auto request = wh::match_setup::request_from_header(*header, {}, *builtins);
    if (!request) {
        return std::format("setup stops: {}", request.error().detail);
    }

    const auto map = wh::match_setup::map_request(file->map_descriptor);
    if (!map) {
        return std::format("setup stops: {}", map.error().detail);
    }

    request->map = *map;
    const auto source = wh::match_setup::land_source(file->map_descriptor);
    if (!source) {
        return std::format("setup stops: {}", source.error().detail);
    }

    const auto set_up = wh::match_setup::set_up_match(*request, *source, folder, wh::match_setup::GfxArchive::GFX);
    if (!set_up) {
        return std::format("setup stops: {}", set_up.error().detail);
    }

    const auto summary = wagame::summarize(file->header, file->container_format);
    const auto commands =
        wagame::decode_body(file->body, wh::match_setup::command_stream(file->container_format, *header));
    if (!commands) {
        return "the body does not decode";
    }

    Players players(set_up->built->state);
    const wh::match_engine::PlaybackOptions options{
        .stop_at_unported = true,
        .engine_frames = wagame::engine_runs_frames(file->container_format, *summary),
        .observer = &players,
        .after_step = [&thinker, &players](const wh::sim::MatchState& state) {
            players.settle(state);
            thinker.after_step(state, players);
        }};
    const auto result = wh::match_engine::play_back(set_up->built->state, *commands, set_up->start_checksum, options);
    thinker.close(set_up->built->state);
    return std::format("{} steps, {} turns thought through", result.steps, thinker.thought_turns());
}

std::optional<std::int64_t> number(std::string_view text) {
    std::int64_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || value <= 0) {
        return std::nullopt;
    }

    return value;
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string_view> arguments(argv + 1, argv + argc);
    fs::path game_dir = ".";
    std::int64_t think_thousands = DEFAULT_THINK_THOUSANDS;
    std::size_t most_turns = SIZE_MAX;
    bool rope = false;
    wh::bot::Difficulty difficulty = wh::bot::Difficulty::MEDIUM;
    wh::bot::Personality personality = wh::bot::Personality::BALANCED;
    std::int64_t deadline_ms = 0;
    std::size_t workers = 1;
    bool as_app = false;
    std::vector<fs::path> paths;
    bool understood = true;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string_view argument = arguments[index];
        const bool valued = index + 1 < arguments.size();
        if (argument == "--rope") {
            rope = true;
        } else if (argument == "--as-app") {
            as_app = true;
        } else if (argument == "--difficulty" && valued) {
            const auto level = wh::tools::value_named(wh::tools::DIFFICULTIES, arguments[++index]);
            understood = understood && level.has_value();
            difficulty = level.value_or(difficulty);
        } else if (argument == "--personality" && valued) {
            const auto named = wh::tools::value_named(wh::tools::PERSONALITIES, arguments[++index]);
            understood = understood && named.has_value();
            personality = named.value_or(personality);
        } else if (argument == "--game-dir" && valued) {
            game_dir = arguments[++index];
        } else if (argument == "--think" && valued) {
            const auto value = number(arguments[++index]);
            understood = understood && value.has_value();
            think_thousands = value.value_or(DEFAULT_THINK_THOUSANDS);
        } else if (argument == "--deadline-ms" && valued) {
            const auto value = number(arguments[++index]);
            understood = understood && value.has_value();
            deadline_ms = value.value_or(0);
        } else if (argument == "--workers" && valued) {
            const auto value = number(arguments[++index]);
            understood = understood && value.has_value();
            workers = static_cast<std::size_t>(value.value_or(1));
        } else if (argument == "--most-turns" && valued) {
            const auto value = number(arguments[++index]);
            understood = understood && value.has_value();
            most_turns = static_cast<std::size_t>(value.value_or(1));
        } else {
            paths.emplace_back(argument);
        }
    }

    if (!understood || paths.size() < 2) {
        std::println(
            std::cerr,
            "usage: wh-bot-turns [--game-dir DIR] [--think N] [--most-turns N] [--rope] "
            "[--difficulty easy|medium|hard|expert] "
            "[--personality balanced|reckless|tactical|vengeful|knock-off] [--deadline-ms N] [--workers N] [--as-app] "
            "OUT-DIR FILE.WAgame|DIRECTORY...");
        return 2;
    }

    const fs::path out_dir = paths.front();
    std::vector<fs::path> replays;
    for (auto it = std::next(paths.begin()); it != paths.end(); ++it) {
        if (fs::is_directory(*it)) {
            for (const auto& entry : fs::directory_iterator(*it)) {
                if (entry.path().extension() == ".WAgame" || entry.path().extension() == ".BTgame") {
                    replays.push_back(entry.path());
                }
            }
        } else {
            replays.push_back(*it);
        }
    }

    std::ranges::sort(replays);
    const wh::filesystem::GameFolder folder(game_dir);
    fs::create_directories(out_dir);
    for (const fs::path& path : replays) {
        std::ofstream out(out_dir / path.filename().replace_extension(".jsonl"));
        TurnThinker thinker(out, think_thousands * THOUSAND, most_turns, rope, difficulty, personality, deadline_ms,
                            workers, as_app);
        std::println("{}: {}", path.filename().string(), play(path, folder, thinker));
    }

    return 0;
}
