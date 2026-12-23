// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/match/match.hh>

#include <match/chat_host.hh>
#include <match/engine_timing.hh>
#include <match/escape_menu.hh>
#include <match/frame_slew.hh>
#include <match/match_sound_load.hh>
#include <match/sound_hooks.hh>
#include <resources/bt_files.hh>
#include <resources/match_resources.hh>
#include <rounds/online_play.hh>
#include <rounds/round_log.hh>
#include <world/match_world.hh>

#include <wh/assets/game_files/builtin_schemes.hh>
#include <wh/assets/landgen/land_builder.hh>
#include <wh/assets/maps/map.hh>
#include <wh/assets/text/language.hh>
#include <wh/audio/classic/classic_director.hh>
#include <wh/audio/director/listener.hh>
#include <wh/controls/actions/action.hh>
#include <wh/controls/actions/action_reader.hh>
#include <wh/controls/actions/binding_set.hh>
#include <wh/controls/actions/edge_model.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/devices/pointer.hh>
#include <wh/controls/devices/pointer_button.hh>
#include <wh/controls/devices/pointer_buttons.hh>
#include <wh/controls/devices/pointer_reading.hh>
#include <wh/controls/engine/chat_line.hh>
#include <wh/controls/engine/chat_setup.hh>
#include <wh/controls/engine/local_action.hh>
#include <wh/controls/events/control.hh>
#include <wh/controls/events/control_name.hh>
#include <wh/controls/focus/focus_stack.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/frame_clock.hh>
#include <wh/game/menu/menu_icon.hh>
#include <wh/game/replays/replay_facts.hh>
#include <wh/game/world/draw_backend.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_engine/engine.hh>
#include <wh/match_engine/engine_options.hh>
#include <wh/match_engine/load_progress.hh>
#include <wh/match_engine/replay_checks.hh>
#include <wh/match_engine/replay_steps.hh>
#include <wh/match_engine/round_end.hh>
#include <wh/match_engine/step_feed.hh>
#include <wh/match_engine/timing_phase.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/match_setup.hh>
#include <wh/match_setup/mission_request.hh>
#include <wh/match_setup/replay_map.hh>
#include <wh/match_setup/replay_request.hh>
#include <wh/match_setup/wide_teams.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/protocol/wagame.hh>
#include <wh/protocol/wagame_header.hh>
#include <wh/renderer/match_view/hud/chat_history.hh>
#include <wh/renderer/match_view/hud/pause_menu.hh>
#include <wh/renderer/match_view/teams/teams_seen.hh>
#include <wh/sdl/clock.hh>
#include <wh/sdl/random.hh>
#include <wh/sim/checksum/match_checksum.hh>
#include <wh/sim/command.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/events/match_event.hh>
#include <wh/sim/events/sound.hh>
#include <wh/sim/match/placement.hh>
#include <wh/sim/match/round_results.hh>
#include <wh/sim/match_observer.hh>
#include <wh/sim/setup/built_match.hh>
#include <wh/sim/setup/match_request.hh>
#include <wh/sim/setup/next_round.hh>
#include <wh/sim/setup/pre_match.hh>
#include <wh/sim/setup/setup_blocker.hh>
#include <wh/sim/state/local_input.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/roster_record.hh>
#include <wh/sim/state/settings_block.hh>
#include <wh/sound/match_sound.hh>
#include <wh/sound/volume.hh>
#include <wh/utils/windows_1252.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace wh::game {

namespace {

// The team whose orders go to the bench of alliance `alliance` from this
// machine: one of the player's own in it, or without one, as where the panel
// shows another alliance's weapons, the first of the player's own. 0 for
// none.
std::int32_t bench_team(const sim::MatchState& match, std::int32_t alliance) {
    std::int32_t first = 0;
    const std::size_t count = std::min<std::size_t>(match.settings.team_count, match.settings.roster.size());
    for (std::size_t team = 0; team < count; ++team) {
        const sim::RosterTeam& entry = match.settings.roster.at(team);
        if (match.setup.network ? entry.player != match.settings.local_player : entry.player < 0) {
            continue;
        }

        const auto number = static_cast<std::int32_t>(team) + 1;
        if (static_cast<std::uint8_t>(entry.alliance) == alliance) {
            return number;
        }

        first = first == 0 ? number : first;
    }

    return first;
}

namespace wagame = protocol::wagame;

constexpr char FIRST_PRINTABLE = ' ';
constexpr char LAST_PRINTABLE = '~';
// The timing report's clock counts 64ths of a second.
constexpr std::uint64_t CLOCK_TICKS_A_SECOND = 64;
// The pointer's second button, as a set of its buttons (PointerButtons).
constexpr std::uint32_t LOOK_FIRST_BUTTON = 1;
constexpr std::uint32_t LOOK_SECOND_BUTTON = 2;
constexpr std::uint64_t MS_A_SECOND = 1000;

std::optional<std::vector<std::uint8_t>> read_bytes(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return std::nullopt;
    }

    const std::string text(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>{});
    std::vector<std::uint8_t> bytes(text.size());
    std::ranges::transform(text, bytes.begin(), [](char unit) { return static_cast<std::uint8_t>(unit); });
    return bytes;
}

// The log's text for WA's bytes: up to the first NUL, with a '?' for each
// byte outside printable ASCII.
std::string printable(std::span<const std::uint8_t> bytes) {
    std::string text;
    for (const std::uint8_t byte : bytes) {
        const auto unit = static_cast<char>(byte);
        if (unit == '\0') {
            break;
        }

        text.push_back(unit >= FIRST_PRINTABLE && unit <= LAST_PRINTABLE ? unit : '?');
    }

    return text;
}

std::span<const std::uint8_t> name_bytes(const wagame::RawName& name) { return name; }

template <std::size_t MAX>
std::span<const std::uint8_t> name_bytes(const wagame::CountedString<MAX>& name) {
    return name.bytes;
}

// The sound of the match `request` set up with `settings`, from the game's
// files in `folder` (and a Bait & Tackle match's from bt.dir), its loading
// told to `steps`: the total of the steps WA.exe's loading screen counts
// first, the sound once it is loaded.
std::shared_ptr<sound::MatchSound> sound_loaded(const sim::setup::MatchRequest& request,
                                                const sim::SettingsBlock& settings,
                                                const filesystem::GameFolder& folder, const MatchLoadSteps& steps) {
    if (steps.set_up) {
        steps.set_up(match_engine::LoadProgress::total_steps(true, settings.team_count));
    }

    const std::optional<assets::DirArchive> bt = request.bt.on ? open_bt_files() : std::nullopt;
    auto sound = load_match_sound(request, folder, steps.step, bt ? &*bt : nullptr);
    if (sound && steps.heard) {
        steps.heard(sound);
    }

    return sound;
}

std::string team_names(const wagame::Header& header) {
    std::string names;
    for (const auto& team : match_setup::teams_of(header)) {
        if (!team) {
            continue;
        }

        if (!names.empty()) {
            names += ", ";
        }

        names += std::visit([](const auto& name) { return printable(name_bytes(name)); }, team->name);
    }

    return names;
}

// The maps a replay's land is built from: a theme file's, one by name, or a
// seeded one.
std::string map_text(const sim::setup::MatchRequest::MapRequest& map) {
    if (sim::theme_file(map.descriptor_kind)) {
        return "a theme file's map";
    }

    if (map.descriptor_kind == sim::MapKind::NAMED) {
        return std::format("the map {}", printable(map.name));
    }

    return std::format("a map seeded with {}", map.seed);
}

std::string joined(std::span<const std::string_view> parts) {
    std::string text;
    for (const std::string_view part : parts) {
        if (!text.empty()) {
            text += ", ";
        }

        text += part;
    }

    return text;
}

std::string parting(const match_engine::Divergence& parted) {
    using Kind = match_engine::Divergence::Kind;
    switch (parted.kind) {
    case Kind::START_CHECKSUM:
        return std::format("it sets up with checksum {:08X}, the recording's is {:08X}", parted.ours, parted.recorded);
    case Kind::SYNC_CHECKSUM:
        return std::format("its checksum is {:08X}, the recording's is {:08X}", parted.ours, parted.recorded);
    case Kind::START_MISSING:
        return std::format("the recording plays command {} before its start is checked", parted.recorded);
    case Kind::SYNC_MISSING:
        return std::format("the match took a sync point the recording doesn't check (command {} came first)",
                           parted.recorded);
    case Kind::NO_SYNC_POINT:
        break;
    }

    return "the recording checks a point the match didn't reach";
}

// WA's offline screen's choices for the match (LiveChoices): a map of the map
// library by name, with the seed picked for it as the rolling seed; else a map
// file, as data\current.thm holds it. A seeded or generated map goes as a
// generated map's file, a landscape as the file its generator makes from
// `game_folder`, or why it can't.
std::expected<match_setup::LiveChoices, std::string> live_choices(const LocalChoices& local,
                                                                  const std::filesystem::path& game_folder) {
    match_setup::LiveChoices choices;
    std::ranges::copy(local.scheme.bytes(), choices.scheme.begin());
    choices.builtin_scheme = static_cast<std::int8_t>(local.scheme.builtin());
    choices.teams = local.teams.live_teams();
    choices.rolling_seed = local.rolling_seed;
    choices.bt = local.bt;
    if (const auto* library = std::get_if<LibraryMap>(&local.map)) {
        choices.named_map = library->name;
        choices.rolling_seed = library->seed;
    } else if (const auto* file = std::get_if<MapFile>(&local.map)) {
        choices.map_thm = file->thm;
    } else if (const auto* landscape = std::get_if<Landscape>(&local.map)) {
        auto thm = landscape_thm(*landscape, game_folder);
        if (!thm) {
            return std::unexpected(std::move(thm.error()));
        }

        choices.map_thm = std::move(*thm);
    } else {
        choices.map_thm = assets::write_generated_thm(map_header(local.map).value());
    }

    return choices;
}

// The map block WA.exe writes first in a round's recording: a map of WA's list
// by its name and seed, else `thm`, the map's data\current.thm as it is.
std::vector<std::uint8_t> map_block(const sim::setup::MatchRequest::MapRequest& map, std::vector<std::uint8_t>&& thm) {
    return map.descriptor_kind == sim::MapKind{} ? std::move(thm) : match_setup::recorded_map_block(map);
}

// The Escape menu leaves out the draw and the wins, and sudden death unless
// `sudden_death_kept`, as WA's Deathmatch screen (all three) and its Quick
// CPU (sudden death kept) set it after the match's set-up.
void leave_out_of_menu(sim::setup::BuiltMatch& built, bool sudden_death_kept) {
    built.settings.menu_without_draw = 1;
    built.settings.menu_without_sudden_death = sudden_death_kept ? 0 : 1;
    built.settings.menu_without_wins = 1;
    built.state.settings.menu_without_draw = true;
    built.state.settings.menu_without_sudden_death = !sudden_death_kept;
}

// The word the recording's name gives for the screen.
RecordingKind recording_kind(LocalScreen screen) {
    switch (screen) {
    case LocalScreen::DEATHMATCH:
        return RecordingKind::DEATHMATCH;
    case LocalScreen::QUICK_CPU:
        return RecordingKind::QUICK_CPU;
    case LocalScreen::MATCH_SETUP:
        break;
    }

    return RecordingKind::OFFLINE;
}

// The places of the teams the app's bot plays, which the recording's name
// marks.
std::vector<std::size_t> bot_teams(const MatchTeams& teams) {
    std::vector<std::size_t> places;
    for (std::size_t team = 0; team < teams.teams().size(); ++team) {
        if (teams.played_by_bot(team)) {
            places.push_back(team);
        }
    }

    return places;
}

// The match's map, for the log.
std::string local_map_text(const MatchMapSource& map) {
    if (const auto* library = std::get_if<LibraryMap>(&map)) {
        return std::format("the library's map {} seeded with {}", library->name, library->seed);
    }

    if (std::holds_alternative<MapFile>(map)) {
        return "a map file";
    }

    return std::format("the map seeded with {}", map_header(map).value().seed);
}

// The pointer's motion that moves the camera at rest: WA's, faster than its
// camera unlock speed (CameraUnlockMouseSpeed), but any a gamepad's stick
// made, whose few pixels a frame, on a fast screen or zoomed in, never are
// as fast. A mouse's motion in a frame the stick moved the pointer too goes
// with it. A camera that may not move (camera_rest below 0) stays put.
std::int32_t pan_threshold(const controls::Devices& devices) {
    return devices.steered() ? 0 : controls::camera_unlock_threshold(controls::DEFAULT_CAMERA_UNLOCK_SPEED);
}

// The match's chat set-up for a screen `screen_height` rows tall, with the
// player's chat `options`: the participants, this machine's player, and the
// allied markers and groups the alliances give it. The F-keys are ordered for
// a network match alone here: a recording plays no chat line.
void set_up_chat(controls::ChatLine& chat, const controls::ChatOptions& options, const sim::SettingsBlock& settings,
                 bool online, std::int32_t screen_height) {
    const std::vector<std::string> names = renderer::match_view::chat_names(settings);
    const std::vector<std::string_view> named(names.begin(), names.end());
    const renderer::match_view::TeamsSeen seen = renderer::match_view::teams_seen(settings);
    controls::set_up_chat(chat, options,
                          {.names = named,
                           .local = settings.local_player,
                           .ordered = online,
                           .markers = seen.allied_markers,
                           .groups = seen.local_mask},
                          screen_height);
}

// The chat options a match's chat line leaves, from the `given` ones it was
// set up with, which gave it `set_up`'s lines: the history pinned or not as it
// is, and its lines as the keys left them once they changed either. Lines
// not changed stay as given, so a screen's own number stays the screen's.
controls::ChatOptions kept_chat(const controls::ChatOptions& given, const controls::ChatOptions& set_up,
                                const controls::ChatLine& chat) {
    controls::ChatOptions kept = given;
    kept.history = chat.history;
    if (chat.open_lines != set_up.open_lines || chat.history_lines != set_up.history_lines) {
        kept.open_lines = chat.open_lines;
        kept.history_lines = chat.history_lines;
    }

    return kept;
}

// The name of the first key `action` is on, or of whatever else it is on.
std::string key_of(controls::Action action, const controls::BindingSet& bindings) {
    const auto triggers = bindings.triggers(action);
    const auto key = std::ranges::find_if(triggers, [](const auto& trigger) { return trigger.control.is_key(); });
    if (key != triggers.end()) {
        return controls::control_name(key->control);
    }

    return triggers.empty() ? std::string{} : controls::control_name(triggers.front().control);
}

// The player's keys and buttons for watching a recording, but the chat
// line's: a recording has no line to type in.
controls::BindingSet watching_bindings(const controls::BindingSet& player) {
    controls::BindingSet bindings = player;
    bindings.bind(controls::Action::OPEN_CHAT, {});
    return bindings;
}

// This machine's part in each step of a match it plays: the teams' commands
// and the key presses the step asks for, as wh-controls reads them from the
// frame's devices (match_engine::LiveInput).
struct LiveKeys final : match_engine::LiveInput {
    // The open weapon panel's lit cell follows the panel's controls, the
    // gamepad's D-pad at first, which pick the weapon there and close the
    // panel, as well as the pointer moving over it and clicking. The
    // pointer's buttons are where the player put them, the mouse's too.
    explicit LiveKeys(const controls::BindingSet& bindings)
        : input(controls::ActionReader(controls::EdgeModel::WA, bindings)) {
        input.set_own_panel(true);
        input.set_mouse_bound(true);
    }

    std::vector<sim::Command> produce(const sim::MatchState& match) override { return input.produce(match, *devices); }

    sim::LocalInput keys(const sim::MatchState& match) override { return input.local_input(match, *devices); }

    std::vector<sim::PlacementProbe> probes() override { return input.take_probes(); }

    controls::MatchInput input;
    // The devices of the frame the steps are taken in.
    controls::Devices* devices = nullptr;
};

// An offline round as it was launched, for counting it once it is over:
// its request, its pre-match as the land left it, and a library map's name.
struct OfflineRound {
    sim::setup::MatchRequest request;
    std::unique_ptr<const sim::setup::PreMatch> launched;
    std::optional<std::string> named_map;
};

}  // namespace

struct Match::Playing {
    // A recording's match, its commands from the recording.
    Playing(std::vector<wagame::RecordedCommand>&& recorded, sim::MatchState&& state,
            const sim::SettingsBlock& set_up_with, std::uint32_t first_checksum, bool runs_frames,
            const std::filesystem::path& game_folder, std::vector<std::uint8_t>&& land,
            std::shared_ptr<sound::MatchSound>&& heard_with, const controls::BindingSet& bindings)
        : commands(std::move(recorded))
        , start_checksum(first_checksum)
        , engine_frames(runs_frames)
        , bindings_kept(bindings)
        , settings(set_up_with)
        , folder(game_folder)
        , land_dat(std::move(land))
        , sound(std::move(heard_with))
        , watching(std::make_unique<controls::MatchInput>(
              controls::ActionReader(controls::EdgeModel::WA, watching_bindings(bindings))))
        , timing(state.frame_time_scale)
        , heard(nullptr)
        , checks(std::in_place, first_checksum)
        , engine(std::move(state), first_checksum, told(), match_engine::ReplaySteps(commands, runs_frames)) {
        heard.sound = sound.get();
    }

    // A match this machine plays, its commands from its keys, and over a
    // network from the peers of `round` too.
    Playing(sim::MatchState&& state, const sim::SettingsBlock& set_up_with, std::uint32_t first_checksum,
            const std::filesystem::path& game_folder, std::vector<std::uint8_t>&& land,
            std::shared_ptr<sound::MatchSound>&& heard_with, const controls::BindingSet& bindings,
            std::optional<RoundLog>&& round_log, std::unique_ptr<OnlinePlay> round = nullptr)
        : bindings_kept(bindings)
        , settings(set_up_with)
        , folder(game_folder)
        , land_dat(std::move(land))
        , sound(std::move(heard_with))
        , keys(std::make_unique<LiveKeys>(bindings))
        , timing(state.frame_time_scale)
        , online(std::move(round))
        , log(std::move(round_log))
        , heard(&keys->input)
        , engine(std::move(state), first_checksum, told(), live_source()) {
        heard.sound = sound.get();
    }

    // The engine is made before the world: what it tells reaches the world
    // once the match is shown. This machine's input hears it first, as
    // WA.exe's team handler does before the screen, and the sound last.
    class Heard final : public sim::MatchObserver {
    public:
        explicit Heard(controls::MatchInput* input) : input_(input) {}

        void on_event(const sim::MatchEvent& event) noexcept override {
            if (input_ != nullptr) {
                input_->on_event(event);
            }

            if (world != nullptr) {
                world->on_event(event);
            }

            if (sound != nullptr) {
                sound->on_event(event);
            }
        }

        MatchWorld* world = nullptr;
        // None once the match has ended.
        sound::MatchSound* sound = nullptr;

    private:
        controls::MatchInput* input_;
    };

    match_engine::CommandSource live_source() {
        if (online) {
            return match_engine::NetworkSource{.session = &online->session(), .input = keys.get()};
        }

        return match_engine::LiveSource{.input = keys.get()};
    }

    match_engine::EngineOptions told() {
        match_engine::EngineOptions options{
            .clock = [this] { return now_ms * CLOCK_TICKS_A_SECOND / MS_A_SECOND; },
            .observer = &heard,
            .after_step =
                [this](const sim::MatchState& state, const match_engine::TakenStep& step) {
                    // After the parting nothing is checked.
                    if (checks && !checks->divergence()) {
                        checks->stepped(state, step);
                    }

                    if (world) {
                        world->after_step(state);

                        if (step.snapshot) {
                            world->keep_land();
                        }
                    }
                },
            .after_reload =
                [this](const sim::MatchState& /*state*/) {
                    if (world) {
                        world->reloaded();
                    }
                },
            .display_tick =
                [this](const sim::MatchState& state) {
                    if (world) {
                        world->display_tick(state);
                        hear_view();
                    }
                }};

        // A recording's steps are checked against it.
        if (checks) {
            options.before_step = [this](const sim::MatchState& state, const match_engine::StepAhead& ahead) {
                check(state, ahead.fed);
            };
        }

        // A round saved once over records its commands as it plays.
        options.records = log.has_value();
        tell_sound(options, heard.sound);
        return options;
    }

    void check(const sim::MatchState& state, std::span<const match_engine::FedCommand> fed);
    void tick_display(std::size_t ticks);
    // What the view's display ticks queued (an ember's sizzle) joins the
    // next step's own sounds, as WA's message PRESENTATION queues it.
    void hear_view();
    // The round's end fades the sound out, as WA hears the fade before the
    // frame's upkeep and as each engine frame begins.
    void hear_fade();
    // After the frame's engine frames: once the match has ended its sound
    // stops, and is heard no more.
    void follow_end();
    void stop_sound();
    // A frame shown of a match this machine plays: the keys pressed since the
    // last, and what they ask of the screen.
    void read_keys(controls::Devices& devices);
    // A frame shown of a recording: the keys pressed since the last steer its
    // playback and the screen.
    void read_playback_keys(controls::Devices& devices);
    // What a key asks of the screen: the camera moved, a mode of the screen
    // changed.
    void show_action(const controls::LocalAction& action);

    // A displayed frame's engine frames, as many as the timing makes due, each
    // after the sound's fade, until the real time they took passes what the
    // game allows: the number run.
    template <typename EngineFrame>
    [[nodiscard]] std::size_t run_frames(EngineFrame engine_frame) {
        const std::uint64_t allowed_ns = timing.allowance_ns(clock.passed_ms());
        const std::uint64_t started_ns = sdl::ticks_ns();
        const std::size_t due = timing.frames(clock.passed_ms());
        std::size_t taken = 0;
        while (taken < due && !end) {
            hear_fade();
            engine_frame();
            ++taken;
            if (sdl::ticks_ns() - started_ns > allowed_ns) {
                break;
            }
        }

        return taken;
    }

    // The chat lines the engine dispatched since the last frame, shown.
    void show_chat_lines();
    // A recording's engine frames of a displayed frame: as run_frames runs
    // them, or played fast.
    void playback_frames();
    // Whether a recording plays fast and silent: to its end once Space was
    // pressed, or to the mark.
    [[nodiscard]] bool fast() const;
    // A frame of the Escape menu: what it asks of the engine is done, and
    // what it asks of the app is kept until the app takes it.
    void follow_escape_menu(controls::Devices& devices);
    void frame();
    void live_frame(controls::Devices& devices);
    // Whether the match ends where the sim did a step it doesn't do yet.
    [[nodiscard]] bool stops_unported();
    // Once a match, what wh-controls doesn't do yet.
    void warn_of_unported(std::span<const std::string_view> unported);
    [[nodiscard]] FrameTimes times() const;
    // The world shown, `width` by `height` with `look`, drawn with the
    // resources.
    void show_world(std::int32_t width, std::int32_t height, const MatchLook& look);

    // The engine reads a recording's steps from here, so this comes first and
    // goes last.
    std::vector<wagame::RecordedCommand> commands;
    // A recording's start, which R plays it again from (WA.exe reloads the
    // start state the engine keeps): the state as set up, its first checksum,
    // and whether its engine runs frames; and the bindings it was loaded with.
    std::unique_ptr<const sim::MatchState> start;
    std::uint32_t start_checksum = 0;
    bool engine_frames = false;
    controls::BindingSet bindings_kept;
    sim::SettingsBlock settings;
    filesystem::GameFolder folder;
    // The land's file as the set-up built it, until the resources take it.
    std::vector<std::uint8_t> land_dat;
    // What the match is heard with, which the app's sound plays too.
    std::shared_ptr<sound::MatchSound> sound;
    // The request an online round's sound is still to be loaded for
    // (load_sound).
    std::optional<sim::setup::MatchRequest> unheard;
    // This machine's keys, in a match it plays.
    std::unique_ptr<LiveKeys> keys;
    // This machine's keys while a recording plays.
    std::unique_ptr<controls::MatchInput> watching;
    // The engine frames each displayed frame runs, at the speed a
    // recording's keys set.
    EngineTiming timing;
    // What the chat line is measured in, once the match is shown.
    std::unique_ptr<ScreenChatHost> chat_host;
    // The frame M marked, which a restart plays fast to; 0 for none. Space
    // asked to play fast to the end.
    std::uint32_t mark = 0;
    bool skipping = false;
    // R asked for the recording from its start.
    bool restart_asked = false;

    // What the match was shown with, and the pictures' sizes last set,
    // which a restart shows it with again.
    struct Shown {
        std::int32_t width = 0;
        std::int32_t height = 0;
        MatchLook look;
    };

    std::optional<Shown> shown;
    std::optional<PictureSizes> sizes;
    // The chat line's lines as the player's options set it up, which tell
    // whether the keys changed them since.
    controls::ChatOptions chat_set_up;
    // The camera a restart puts back (the engine's saved copy), once a restart
    // was asked while this machine looked around freely; until then the
    // start's.
    std::optional<MatchWorld::KeptCamera> restart_camera;

    // The player's look around while another's keys play (look_around): a
    // weapon panel of its own, which nothing above takes the pointer from,
    // and the pointer's buttons as the player's own pointer reads them.
    struct Look {
        controls::WeaponPanel panel;
        controls::FocusStack focus;
        controls::Pointer pointer;
        std::uint64_t now_ms = 0;
    };

    std::optional<Look> looking;
    // An online round's session, which outlives the engine that plays over
    // it until the round is finished.
    std::unique_ptr<OnlinePlay> online;
    // The round's recording, until it is saved.
    std::optional<RoundLog> log;
    // An offline round's request and pre-match, until the round is counted.
    std::optional<OfflineRound> offline;
    Heard heard;
    // A recording's checksums against the match's, as WA.exe checks them.
    std::optional<match_engine::ReplayChecks> checks;
    match_engine::Engine engine;
    FrameClock clock;
    // The app's time of the last frame, which the timing report reads.
    std::uint64_t now_ms = 0;
    std::size_t steps = 0;
    // The step that took the recording's last command; the engine plays on
    // past it, as WA.exe does.
    std::optional<std::size_t> recording_steps;
    std::optional<MatchEnd> end;
    // Whether it is a mission or a training lesson (start_mission).
    bool lesson = false;
    // The screen a match this machine plays started from (start_local).
    LocalScreen screen = LocalScreen::MATCH_SETUP;
    // What wh-controls doesn't do yet was warned of.
    bool input_warned = false;
    bool minimized = false;
    // The Escape menu, and what it asked of the app since the app last took
    // it.
    EscapeMenu escape_menu;
    bool minimise_asked = false;
    std::optional<std::int32_t> volume_asked;

    // What the shown match is drawn with; the world last, which reads the rest.
    DrawBackend backend = DrawBackend::SDL;
    std::unique_ptr<MatchResources> resources;
    std::unique_ptr<MatchWorld> world;
    // The display's ticks so far, and the same by the app's time, 16.16.
    std::uint32_t ticks_shown = 0;
    std::uint32_t time_shown = 0;
};

// From the first checksum that differs the match is no longer the recorded
// one: the recorded keys play on in a match that went another way.
void Match::Playing::check(const sim::MatchState& state, std::span<const match_engine::FedCommand> fed) {
    // Only a recording's steps are checked.
    match_engine::ReplayChecks& recorded = checks.value();
    if (recorded.divergence() || recorded.heard(state, fed)) {
        return;
    }

    const match_engine::Divergence& parted = recorded.divergence().value();
    spdlog::warn("the match parts from its recording at step {}: {}; from here on it may not show what was played",
                 parted.step + 1, parting(parted));
}

void Match::Playing::tick_display(std::size_t ticks) {
    // A match this machine plays tells the engine of each tick: the next
    // step tells the manager (message PRESENTATION), and the replay's fade moves on.
    for (std::size_t tick = 0; keys && tick < ticks; ++tick) {
        engine.display_tick();
    }

    // The sound's upkeep comes first in WA's frame, then each tick's
    // ambience, as the steps last left the match.
    if (heard.sound != nullptr) {
        const sim::MatchState& match = engine.match();
        hear_fade();
        heard.sound->set_silence(skipping, mark);
        heard.sound->frame(match, world ? world->listener(match) : audio::Listener{});
        for (std::size_t tick = 0; tick < ticks; ++tick) {
            heard.sound->presentation(match);
        }
    }

    if (!world) {
        return;
    }

    for (std::size_t tick = 0; tick < ticks; ++tick) {
        world->display_tick(engine.match());
        ++ticks_shown;
    }

    hear_view();

    const FrameSlew slew = frame_slew(clock.passed_ms());
    time_shown += static_cast<std::uint32_t>(slew.slew.slice);
    world->chat_timing(now_ms, static_cast<std::int32_t>(ticks), slew);
    world->ease(engine.match(), slew);
    EscapeMenu::slide(engine, resources->pause_menu(), slew);
}

void Match::Playing::hear_view() {
    for (const sim::SoundQueued& queued : world->take_sounds()) {
        if (heard.sound != nullptr) {
            heard.sound->on_event(queued);
        }
    }
}

void Match::Playing::hear_fade() {
    if (heard.sound != nullptr) {
        heard.sound->set_fade(engine.round_end_fade());
    }
}

void Match::Playing::follow_end() {
    if (end) {
        stop_sound();
    }
}

void Match::Playing::stop_sound() {
    if (heard.sound != nullptr) {
        heard.sound->end();
        heard.sound = nullptr;
        sound.reset();
    }
}

void Match::Playing::follow_escape_menu(controls::Devices& devices) {
    const std::int32_t volume = sound ? renderer::match_view::menu_volume(sound->volume()) : math::Fixed::ONE_RAW;
    EscapeMenuAsks asks = escape_menu.frame(engine, keys->input, devices, resources.get(), settings,
                                            {.online = online != nullptr, .volume = volume});
    minimise_asked = minimise_asked || asks.minimise;
    if (asks.volume) {
        // The slider's volume as the app's percentage, to the nearest.
        const std::int64_t percent = ((std::int64_t{*asks.volume} * sound::FULL_VOLUME) + (math::Fixed::ONE_RAW / 2)) >>
                                     math::Fixed::WHOLE_SHIFT;
        volume_asked = static_cast<std::int32_t>(percent);
        if (sound) {
            sound->set_volume(*volume_asked);
        }
    }

    if (heard.sound != nullptr) {
        for (const audio::classic::ScreenSound& played : asks.sounds) {
            heard.sound->play_one_shot(played);
        }
    }
}

void Match::Playing::read_keys(controls::Devices& devices) {
    controls::MatchInput& input = keys->input;
    // The Escape menu runs in the engine's timing, before the frame's input.
    follow_escape_menu(devices);
    input.frame(engine.match(), devices,
                {.elapsed = timing.elapsed(clock.passed_ms()),
                 .records = engine.records(),
                 .online = online != nullptr,
                 .replay_again = engine.reload_due(),
                 .pan_threshold = pan_threshold(devices),
                 .camera_rest = world ? world->camera_rest() : 0,
                 .phase = std::to_underlying(engine.phase())});
    // The chat line's messages join the engine's queue after the keys.
    engine.chat(input.take_chat());

    const std::vector<controls::LocalAction> actions = input.take_local_actions();
    hear_keys(actions, heard.sound);
    hear_panel(input.take_cues(), heard.sound);
    for (const controls::LocalAction& action : actions) {
        // R during the instant replay: once more.
        if (std::holds_alternative<controls::ReplayAgain>(action)) {
            engine.replay_again();
        }

        show_action(action);
    }

    if (world) {
        world->set_free_look(input.camera_tracking());
        world->follow_chat(input.chat(), input.away());
    }

    warn_of_unported(input.unported());
}

void Match::Playing::show_action(const controls::LocalAction& action) {
    if (world == nullptr) {
        return;
    }

    if (const auto* pan = std::get_if<controls::CameraPan>(&action)) {
        world->pan_camera(pan->dx, pan->dy);
    } else if (const auto* faces = std::get_if<controls::CursorArrowFaces>(&action)) {
        world->cursor_moved(engine.match(), faces->team, faces->x);
    } else if (const auto* cycled = std::get_if<controls::CycleScreenMode>(&action)) {
        world->cycle_screen_mode(engine.match(), cycled->mode);
    } else if (std::holds_alternative<controls::ToggleEnergyBars>(action)) {
        world->toggle_energy_bars();
    } else if (std::holds_alternative<controls::CloseChat>(action) ||
               std::holds_alternative<controls::CloseChatHistory>(action)) {
        world->hush_phone();
    }
}

void Match::Playing::read_playback_keys(controls::Devices& devices) {
    controls::MatchInput& input = *watching;
    input.frame(engine.match(), devices,
                {.elapsed = timing.elapsed(clock.passed_ms()),
                 .plays_back = true,
                 .pan_threshold = pan_threshold(devices),
                 .camera_rest = world ? world->camera_rest() : 0,
                 .phase = std::to_underlying(engine.phase())});
    for (const controls::LocalAction& action : input.take_local_actions()) {
        if (const auto* speed = std::get_if<controls::PlaybackSpeed>(&action)) {
            timing.set_speed(speed->time_scale, speed->time_base);
        } else if (std::holds_alternative<controls::FrameStep>(action)) {
            timing.step();
        } else if (const auto* marked = std::get_if<controls::MarkFrame>(&action)) {
            mark = marked->frame;
        } else if (std::holds_alternative<controls::ClearMark>(action)) {
            mark = 0;
        } else if (std::holds_alternative<controls::SkipPlayback>(action)) {
            skipping = true;
        } else if (std::holds_alternative<controls::RestartPlayback>(action)) {
            restart_asked = true;
        } else {
            show_action(action);
        }
    }

    if (world) {
        world->set_free_look(input.camera_tracking());
    }

    warn_of_unported(input.unported());
}

void Match::Playing::show_chat_lines() {
    const std::vector<sim::Command> lines = engine.take_heard_lines();
    if (world && keys) {
        world->hear_chat(lines, keys->input.chat());
    }
}

void Match::Playing::playback_frames() {
    if (!fast()) {
        static_cast<void>(run_frames([this] { frame(); }));
        return;
    }

    // Fast frames are as many as the time allows, and each displayed frame
    // shows a whole one. Once at the mark the recording plays at its speed
    // again, and stays paused when it was. The sound hears the fast frames,
    // silent as the frame's upkeep told it (tick_display).
    const std::uint64_t allowed_ns = timing.allowance_ns(clock.passed_ms());
    const std::uint64_t started_ns = sdl::ticks_ns();
    timing.drop_left();
    do {
        frame();
    } while (!end && fast() && sdl::ticks_ns() - started_ns <= allowed_ns);
}

bool Match::Playing::fast() const { return skipping || engine.match().data.frame.frame < mark; }

FrameTimes Match::Playing::times() const {
    return {// An ended match stays where its last step left it.
            .toward_next = end ? 0 : timing.toward_next(),
            .ticks = static_cast<std::int32_t>(ticks_shown),
            .time = static_cast<std::int32_t>(time_shown),
            .frame_count_offset = engine.frame_count_offset(),
            .replay_armed_frame = static_cast<std::int32_t>(engine.replay_armed_frame()),
            .round_end_fade = engine.round_end_fade(),
            .replay_fade = engine.replay_fade()};
}

void Match::Playing::frame() {
    const match_engine::EngineFrame played = engine.frame();
    steps += played.steps;
    if (!recording_steps && std::get<match_engine::ReplaySteps>(engine.source()).played_through()) {
        recording_steps = steps;
        spdlog::info("the recording ran out at step {}", steps);
    }

    if (stops_unported() || played.outcome != match_engine::FrameOutcome::ENDED) {
        return;
    }

    if (engine.phase() == match_engine::EnginePhase::STOPPED) {
        end = MatchEnd::ROUND_ENDED;
        spdlog::info("the round ended at step {}", steps);
        return;
    }

    end = MatchEnd::RECORDING_ENDED;
    spdlog::info("the match stopped at step {}, {} steps past the recording, before the round ended", steps,
                 steps - recording_steps.value_or(steps));
}

void Match::Playing::live_frame(controls::Devices& devices) {
    keys->devices = &devices;
    // A recorded match takes no step while its chat line is open and its player
    // is not away; the held step's pointer motion goes nowhere while the line's
    // place is on top of the pointer's stack.
    controls::MatchInput& input = keys->input;
    const controls::ChatLine& chat = input.chat();
    const bool chat_holds = chat.open && !input.away();
    engine.hold_for_chat(chat_holds);
    if (engine.records() && chat_holds && chat.pointer.held() && input.focus().pointer.on_top(chat.pointer)) {
        controls::Pointer::commit(devices);
    }

    const std::size_t taken = engine.frame(*keys);
    // What the team handler does with the input after the steps.
    if (taken > 0) {
        keys->input.settle(engine.match(), devices);
    }

    keys->devices = nullptr;
    steps += taken;
    warn_of_unported(keys->input.unported());
    if (stops_unported()) {
        return;
    }

    if (engine.phase() == match_engine::EnginePhase::STOPPED) {
        end = MatchEnd::ROUND_ENDED;
        spdlog::info("the round ended at step {}", steps);
    }
}

bool Match::Playing::stops_unported() {
    const auto& unported = engine.match().unported.parts;
    if (unported.empty()) {
        return false;
    }

    end = MatchEnd::UNPORTED_STEP;
    spdlog::warn("the match stops at step {}: the sim doesn't do {} yet", steps, joined(unported));
    return true;
}

void Match::Playing::warn_of_unported(std::span<const std::string_view> unported) {
    if (!unported.empty() && !std::exchange(input_warned, true)) {
        spdlog::warn("this machine's keys reached what they don't do yet: {}", joined(unported));
    }
}

std::expected<Match, std::string> Match::load(const std::filesystem::path& file,
                                              const std::filesystem::path& game_folder,
                                              const assets::BuiltinSchemes& builtins,
                                              const controls::BindingSet& bindings, const MatchLoadSteps& steps) {
    const auto bytes = read_bytes(file);
    if (!bytes) {
        return std::unexpected("the file doesn't open");
    }

    const auto parsed = wagame::parse(*bytes);
    if (!parsed) {
        return std::unexpected(
            std::format("not a .WAgame file (WA's error {})", wagame::original_result(parsed.error())));
    }

    const auto header = wagame::parse_header(parsed->header, parsed->container_format);
    if (!header) {
        return std::unexpected(
            std::format("its header doesn't read (WA's error {})", wagame::original_result(header.error())));
    }

    if (too_old(header->prefix.logic_version)) {
        return std::unexpected(std::format("it's from an older WA (logic version {}), which isn't supported",
                                           header->prefix.logic_version));
    }

    auto request = match_setup::request_from_header(*header, {}, builtins);
    if (!request) {
        return std::unexpected(std::format("its match can't be played: {}", request.error().detail));
    }

    const auto map = match_setup::map_request(parsed->map_descriptor);
    if (!map) {
        return std::unexpected(std::format("its map can't be played: {}", map.error().detail));
    }

    request->map = *map;
    const auto source = match_setup::land_source(parsed->map_descriptor);
    if (!source) {
        return std::unexpected(std::format("its map can't be played: {}", source.error().detail));
    }

    auto set_up =
        match_setup::set_up_match(*request, *source, filesystem::GameFolder(game_folder), match_setup::GfxArchive::GFX);
    if (!set_up) {
        return std::unexpected(std::format("its match doesn't set up: {}", set_up.error().detail));
    }

    auto commands = wagame::decode_body(parsed->body, match_setup::command_stream(parsed->container_format, *header));
    if (!commands) {
        return std::unexpected(std::format("its commands don't decode from byte {}", commands.error().offset));
    }

    spdlog::info("a match of logic version {} is loaded: teams {}; {}", request->logic_version, team_names(*header),
                 map_text(request->map));
    auto heard_with = sound_loaded(*request, set_up->built->settings, filesystem::GameFolder(game_folder), steps);
    auto start = std::make_unique<const sim::MatchState>(set_up->built->state);
    const bool engine_frames = wagame::engine_runs_frames(parsed->container_format, header->prefix);
    auto playing = std::make_unique<Playing>(std::move(*commands), std::move(set_up->built->state),
                                             set_up->built->settings, set_up->start_checksum, engine_frames,
                                             game_folder, std::move(set_up->land_dat), std::move(heard_with), bindings);
    playing->start = std::move(start);
    return Match(std::move(playing));
}

std::expected<Match, std::string> Match::start(const LocalChoices& choices, const std::filesystem::path& game_folder,
                                               const assets::BuiltinSchemes& builtins,
                                               const controls::BindingSet& bindings, const MatchLoadSteps& steps) {
    return start_local(choices, nullptr, 0, game_folder, builtins, bindings, steps);
}

std::expected<Match, std::string> Match::start_next(const LocalChoices& choices, const PlayedRound& before,
                                                    std::int32_t rounds_before,
                                                    const std::filesystem::path& game_folder,
                                                    const assets::BuiltinSchemes& builtins,
                                                    const controls::BindingSet& bindings, const MatchLoadSteps& steps) {
    return start_local(choices, &before, rounds_before, game_folder, builtins, bindings, steps);
}

LocalChoices next_round_choices(const LocalChoices& played, std::uint32_t rolling_seed) {
    LocalChoices next = played;
    next.rolling_seed = rolling_seed;
    if (auto* library = std::get_if<LibraryMap>(&next.map)) {
        library->seed = rolling_seed;
    }

    return next;
}

std::expected<Match, std::string> Match::start_local(const LocalChoices& choices, const PlayedRound* before,
                                                     std::int32_t rounds_before,
                                                     const std::filesystem::path& game_folder,
                                                     const assets::BuiltinSchemes& builtins,
                                                     const controls::BindingSet& bindings,
                                                     const MatchLoadSteps& steps) {
    // The words are the player's; the set-up's detail, which names where it
    // stopped, is the log's.
    auto live = live_choices(choices, game_folder);
    if (!live) {
        spdlog::warn("the match's map isn't made: {}", live.error());
        return std::unexpected("the game's files don't set it up");
    }

    auto request = match_setup::live_request(*live, builtins);
    if (!request) {
        spdlog::warn("the match isn't set up: {}", request.error().detail);
        return std::unexpected("Bait & Tackle doesn't play a match set up like this yet");
    }

    if (before != nullptr) {
        // The round after `before`, on the map and seeds the screen holds now.
        sim::setup::MatchRequest next =
            sim::setup::next_round_request(before->counted, before->launched, before->results);
        next.map = request->request.map;
        next.rolling_seed = request->request.rolling_seed;
        next.logic_version = request->request.logic_version;
        next.bt = request->request.bt;
        request->request = std::move(next);
    }

    match_setup::SetupTrace trace;
    auto set_up = match_setup::set_up_match(request->request, request->land, filesystem::GameFolder(game_folder),
                                            match_setup::GfxArchive::GFX, &trace);
    if (!set_up) {
        spdlog::warn("the match doesn't set up: {}", set_up.error().detail);
        return std::unexpected("the game's files don't set it up");
    }

    if (choices.screen != LocalScreen::MATCH_SETUP) {
        // WA's Deathmatch screen and its Quick CPU set these as they start
        // the match: they are no byte of its request.
        leave_out_of_menu(*set_up->built, choices.screen == LocalScreen::QUICK_CPU);
    }

    spdlog::info("{} of {} teams starts on {}, scheme {}",
                 before != nullptr                           ? std::format("round {}", rounds_before + 1)
                 : choices.screen == LocalScreen::DEATHMATCH ? std::string("a deathmatch")
                 : choices.screen == LocalScreen::QUICK_CPU  ? std::string("a quick match against the computer")
                                                             : std::string("a match"),
                 choices.teams.teams().size(), local_map_text(choices.map), choices.scheme.name());
    auto heard_with =
        sound_loaded(request->request, set_up->built->settings, filesystem::GameFolder(game_folder), steps);
    RoundLog log({.request = request->request,
                  .map_block = map_block(request->request.map, std::move(live->map_thm)),
                  .started = sdl::utc_seconds().value_or(0),
                  .kind = recording_kind(choices.screen),
                  .before = rounds_before,
                  .bot_teams = bot_teams(choices.teams)});

    auto playing = std::make_unique<Playing>(std::move(set_up->built->state), set_up->built->settings,
                                             set_up->start_checksum, game_folder, std::move(set_up->land_dat),
                                             std::move(heard_with), bindings, std::move(log));
    playing->offline.emplace(OfflineRound{
        .request = std::move(request->request), .launched = std::move(trace.launched), .named_map = live->named_map});
    playing->screen = choices.screen;
    return Match(std::move(playing));
}

std::expected<Match, std::string> Match::start_mission(const match_setup::MissionChoices& choices,
                                                       const std::filesystem::path& game_folder,
                                                       const assets::BuiltinSchemes& builtins,
                                                       const controls::BindingSet& bindings,
                                                       const MatchLoadSteps& steps) {
    auto request = match_setup::mission_request(choices, builtins);
    if (!request) {
        spdlog::warn("the mission isn't set up: {}", request.error().detail);
        return std::unexpected("Bait & Tackle doesn't play this mission yet");
    }

    match_setup::SetupTrace trace;
    auto set_up = match_setup::set_up_match(request->request, request->land, filesystem::GameFolder(game_folder),
                                            match_setup::GfxArchive::GFX, &trace);
    if (!set_up) {
        spdlog::warn("the mission doesn't set up: {}", set_up.error().detail);
        return std::unexpected("the game's files don't set it up");
    }

    spdlog::info("{} {} starts", choices.kind == assets::MissionKind::TRAINING ? "training lesson" : "mission",
                 choices.file.description_name);
    auto heard_with =
        sound_loaded(request->request, set_up->built->settings, filesystem::GameFolder(game_folder), steps);
    RoundLog log(
        {.request = request->request,
         .map_block = match_setup::recorded_map_block(request->request.map),
         .started = sdl::utc_seconds().value_or(0),
         .kind = choices.kind == assets::MissionKind::TRAINING ? RecordingKind::TRAINING : RecordingKind::MISSION,
         .before = 0,
         .bot_teams = {}});
    auto playing = std::make_unique<Playing>(std::move(set_up->built->state), set_up->built->settings,
                                             set_up->start_checksum, game_folder, std::move(set_up->land_dat),
                                             std::move(heard_with), bindings, std::move(log));
    playing->lesson = true;
    return Match(std::move(playing));
}

std::expected<Match, std::string> Match::start_online(const OnlineRound& round,
                                                      const std::filesystem::path& game_folder,
                                                      const assets::BuiltinSchemes& builtins,
                                                      const controls::BindingSet& bindings) {
    auto launch = online_launch(round, builtins);
    if (!launch && launch.error().blocker == sim::setup::SetupBlocker::COMPUTER_TEAM) {
        return std::unexpected("computer teams don't play online yet");
    }

    if (!launch) {
        spdlog::warn("the round isn't set up: {}", launch.error().detail);
        return std::unexpected("Bait & Tackle doesn't play a round set up like this yet");
    }

    const filesystem::GameFolder folder(game_folder);
    match_setup::SetupTrace trace;
    auto set_up = set_up_online(*launch, folder, trace);
    if (!set_up) {
        spdlog::warn("the round doesn't set up: {}", set_up.error().detail);
        return std::unexpected("the game's files don't set the round up");
    }

    const sim::BtSetup& bt = set_up->built->state.setup.bt;
    auto session = round_session(set_up->built->state.settings, round.links, bt.crafting.on || bt.vehicles.any());
    if (!session) {
        spdlog::warn("{}", session.error());
        return std::unexpected("the round's connections don't make a session");
    }

    const auto* named = std::get_if<assets::NamedMap>(&launch->live.land);
    auto play = std::make_unique<OnlinePlay>(std::move(*session), launch->live.request, std::move(trace.launched),
                                             named ? std::optional(named->name) : std::nullopt);
    spdlog::info("{} of an online match starts, for player {} of {}",
                 round.before ? "a later round" : "the first round", round.choices.local_slot,
                 set_up->built->state.settings.participant_count);
    // Every machine records its own copy of the round: the host's as it
    // launches the match, a guest's as it joins it, and both in later rounds.
    RoundLog log({.request = launch->live.request,
                  .map_block = map_block(launch->live.request.map, std::vector(round.choices.map_thm)),
                  .started = sdl::utc_seconds().value_or(0),
                  .kind = RecordingKind::ONLINE,
                  .before = round.rounds_before,
                  .bot_teams = round.bot_teams});
    auto playing = std::make_unique<Playing>(std::move(set_up->built->state), set_up->built->settings,
                                             set_up->start_checksum, game_folder, std::move(set_up->land_dat), nullptr,
                                             bindings, std::move(log), std::move(play));
    playing->unheard = launch->live.request;
    return Match(std::move(playing));
}

Match::Match(std::unique_ptr<Playing> playing) : playing_(std::move(playing)) {}

void Match::restart() {
    Playing& old = *playing_;
    // The HUD's text objects go with the old manager and are made again. A
    // fresh set draws as the old one would: the board's line, the one faded
    // text, starts its picture over with each line, and the others redraw
    // whenever what they show changes. The old objects' pictures go with
    // them, rather than outliving them.
    if (old.resources) {
        if (const auto remade = old.resources->start_over(); !remade) {
            spdlog::warn("the recording doesn't play again: {}", remade.error());
            return;
        }
    }

    // The restart rebuilds the match from the start state kept since it was
    // loaded, and the sounds stop as the old objects go and as the sound is
    // stopped whole; the music plays on. It keeps the speed and the step state,
    // the mark, the skip, what is left of a frame, and the screen's modes but
    // the energy bars, which go back to the option. The camera starts over,
    // unless this machine looked around freely.
    if (old.sound) {
        old.sound->reload();
        old.sound->end_replay_slowdown();
    }

    auto state = std::make_unique<sim::MatchState>(*old.start);
    auto next = std::make_unique<Playing>(std::vector(old.commands), std::move(*state), old.settings,
                                          old.start_checksum, old.engine_frames, old.folder.root(),
                                          std::vector<std::uint8_t>{}, std::move(old.sound), old.bindings_kept);
    next->start = std::move(old.start);
    next->backend = old.backend;
    // The keys go on being read as they were, so a held R is not pressed
    // again.
    next->watching = std::move(old.watching);
    next->clock = old.clock;
    next->timing = old.timing;
    next->mark = old.mark;
    next->skipping = old.skipping;
    next->restart_camera = old.restart_camera;
    // A match not shown yet keeps its land for when it is.
    next->land_dat = std::move(old.land_dat);
    if (old.world && old.shown) {
        MatchLook look = old.world->look();
        look.energy_bars = old.shown->look.energy_bars;
        if (old.world->free_look()) {
            next->restart_camera = old.world->kept_camera();
        }

        next->resources = std::move(old.resources);
        next->show_world(old.shown->width, old.shown->height, look);
        if (old.sizes) {
            next->world->resize(*old.sizes);
            next->sizes = old.sizes;
        }

        next->world->keep_tags_of(*old.world);
        next->world->set_free_look(old.world->free_look());
        if (next->restart_camera) {
            next->world->place_camera(*next->restart_camera);
        }
    }

    spdlog::info("the recording plays again from its start{}",
                 next->mark != 0 ? std::format(", fast to frame {}", next->mark) : std::string());
    playing_ = std::move(next);
}

Match::Match(Match&&) noexcept = default;

Match& Match::operator=(Match&&) noexcept = default;

Match::~Match() = default;

std::int32_t Match::load_total() const {
    return match_engine::LoadProgress::total_steps(true, playing_->settings.team_count);
}

std::expected<void, std::string> Match::load_sound(const MatchLoadSteps& steps) {
    Playing& playing = *playing_;
    if (!playing.unheard || playing.resources || playing.world) {
        return std::unexpected("a match's sound is loaded once, before its art");
    }

    playing.sound = sound_loaded(*playing.unheard, playing.settings, playing.folder, steps);
    playing.heard.sound = playing.sound.get();
    playing.unheard.reset();
    return {};
}

Match::LoadingPeers Match::loading_peers() {
    OnlinePlay* const play = playing_->online.get();
    if (play == nullptr) {
        return {};
    }

    return [play](std::int32_t percent, std::uint64_t now_ms) { play->tell_loading(percent, now_ms); };
}

std::expected<void, std::string> Match::load_art(std::int32_t width, const assets::LoadStep& step) {
    Playing& playing = *playing_;
    if (playing.resources || playing.world || playing.steps != 0) {
        return std::unexpected("a match's art is loaded once, before it is shown");
    }

    // A Bait & Tackle match draws its own weapons from bt.dir.
    const std::optional<assets::DirArchive> bt = playing.engine.match().setup.bt.on ? open_bt_files() : std::nullopt;
    auto resources = MatchResources::load(playing.folder, assets::BASE_LANGUAGE, std::move(playing.land_dat),
                                          playing.settings, width, step, bt ? &*bt : nullptr);
    if (!resources) {
        return std::unexpected(std::move(resources.error()));
    }

    playing.resources = std::move(*resources);
    return {};
}

std::expected<void, std::string> Match::show(std::int32_t width, std::int32_t height, const MatchLook& look) {
    Playing& playing = *playing_;
    if (playing.world || playing.steps != 0) {
        return std::unexpected("a match is shown once, before its first step");
    }

    if (playing.unheard) {
        if (auto heard = load_sound(); !heard) {
            return heard;
        }
    }

    if (!playing.resources) {
        if (auto loaded = load_art(width); !loaded) {
            return loaded;
        }
    }

    playing.show_world(width, height, look);
    // The music's playlist, drawn as WA's front end draws it.
    if (playing.sound) {
        playing.sound->start_music(sound::music_playlist([] { return sdl::random_bits(); }));
    }

    return {};
}

void Match::Playing::show_world(std::int32_t width, std::int32_t height, const MatchLook& look) {
    world = std::make_unique<MatchWorld>(*resources, settings, engine.match(), width, height, look, backend);
    heard.world = world.get();
    shown = Shown{.width = width, .height = height, .look = look};
    // The weapon panel measures font 15 once the round's fonts are loaded,
    // before the match's first step.
    if (keys) {
        controls::MatchInput& input = keys->input;
        input.set_panel_line_height(resources->panel_line_height());
        set_up_chat(input.chat(), look.chat, settings, online != nullptr, height);
        chat_set_up = {.open_lines = input.chat().open_lines, .history_lines = input.chat().history_lines};
        chat_host = std::make_unique<ScreenChatHost>(width, height, resources->fonts());
        input.set_chat_host(chat_host.get());
        world->show_chat(input.chat());
        world->name_climb_key(key_of(controls::Action::CLIMB_IN, bindings_kept));
    }
}

void Match::resize(const PictureSizes& sizes) {
    if (playing_->world) {
        playing_->world->resize(sizes);
        playing_->sizes = sizes;
    }

    // The typed line follows the HUD's width.
    if (playing_->chat_host) {
        playing_->chat_host->refit(sizes.hud.value_or(sizes.world).width);
        playing_->keys->input.chat_line_resized();
    }
}

void Match::forget() {
    if (playing_->world) {
        playing_->world->forget();
    }
}

void Match::skip_fade_in() {
    if (playing_->world) {
        playing_->world->skip_fade_in();
    }
}

void Match::pan_camera(std::int32_t dx, std::int32_t dy) {
    if (playing_->world) {
        playing_->world->pan_camera(dx, dy);
    }
}

void Match::look_around(controls::Devices& own, std::int32_t team, std::uint64_t now_ms) {
    Playing& playing = *playing_;
    if (!playing.keys || !playing.world || playing.minimized) {
        return;
    }

    const sim::MatchState& match = playing.engine.match();
    controls::MatchInput& input = playing.keys->input;
    const std::int32_t player = input.player(match);
    if (!playing.looking) {
        playing.looking.emplace();
        playing.looking->panel.start(match, player, false, playing.resources->panel_line_height());
        playing.looking->now_ms = now_ms;
    }

    Playing::Look& look = *playing.looking;
    controls::WeaponPanel& panel = look.panel;
    panel.set_team(match, team);
    const controls::PointerReading reading = look.pointer.read(own);
    controls::Pointer::commit(own);
    if (reading.buttons.has(controls::PointerButton::SECONDARY)) {
        look.pointer.consume(own, controls::PointerButtons::from_bits(LOOK_SECOND_BUTTON));
        if (panel.open()) {
            panel.close(look.focus);
        } else {
            panel.open_panel(look.focus);
        }
    }

    if (panel.open()) {
        panel.push_motion(math::wrapping_mul(reading.motion.dx, math::Fixed::ONE_RAW),
                          math::wrapping_mul(reading.motion.dy, math::Fixed::ONE_RAW));
        if (reading.buttons.has(controls::PointerButton::PRIMARY) && panel.on_bench()) {
            look.pointer.consume(own, controls::PointerButtons::from_bits(LOOK_FIRST_BUTTON));
            panel.ask_bench();
        }
    } else if (reading.motion.dx != 0 || reading.motion.dy != 0) {
        playing.world->pan_camera(reading.motion.dx, reading.motion.dy);
    }

    // The slide eases by the frame's share of a step, as the match's own
    // panel's does, a long stall no more than a step's.
    const std::uint64_t passed_ms = std::min(now_ms - std::min(look.now_ms, now_ms), FrameClock::FRAME_MS);
    look.now_ms = now_ms;
    const auto share = static_cast<std::int32_t>((passed_ms * static_cast<std::uint64_t>(math::Fixed::ONE_RAW)) /
                                                 FrameClock::FRAME_MS);
    panel.update(match, player, false, share);
}

void Match::stop_looking() {
    Playing& playing = *playing_;
    if (playing.looking) {
        playing.looking->panel.close(playing.looking->focus);
    }

    playing.looking.reset();
}

void Match::ask_bench() {
    if (!looks_at_weapons()) {
        return;
    }

    if (auto& looking = playing_->looking; looking && looking->panel.crafting()) {
        looking->panel.ask_bench();
    }
}

std::optional<std::int32_t> Match::take_bench() {
    Playing& playing = *playing_;
    if (!playing.keys) {
        return std::nullopt;
    }

    controls::WeaponPanel& panel = playing.keys->input.panel();
    std::optional<std::int32_t> alliance;
    if (panel.take_bench()) {
        alliance = panel.alliance();
    }

    if (playing.looking && playing.looking->panel.take_bench()) {
        alliance = playing.looking->panel.alliance();
    }

    if (!alliance) {
        return std::nullopt;
    }

    return bench_team(playing.engine.match(), *alliance);
}

sim::CraftRefusal Match::craft(const sim::CraftOrder& order) { return playing_->engine.request_craft(order); }

std::string Match::weapon_name(ids::Weapon weapon) const {
    if (!playing_->resources) {
        return {};
    }

    const std::span<const std::string_view> names = playing_->resources->language().weapon_names();
    const std::size_t at = ids::weapon_index(weapon);
    if (at >= names.size()) {
        return {};
    }

    std::vector<std::uint8_t> bytes(names[at].size());
    std::ranges::transform(names[at], bytes.begin(), [](char letter) { return static_cast<std::uint8_t>(letter); });
    return utils::utf8_from_windows_1252(bytes);
}

std::optional<MenuIcon> Match::weapon_icon(ids::Weapon weapon) const {
    return playing_->resources ? playing_->resources->weapon_icon(weapon) : std::nullopt;
}

bool Match::looks_at_weapons() const { return playing_->looking && playing_->looking->panel.open(); }

void Match::set_backend(DrawBackend backend) {
    playing_->backend = backend;
    if (playing_->world) {
        playing_->world->set_backend(backend);
    }
}

DrawBackend Match::backend() const { return playing_->backend; }

std::optional<MatchLook> Match::look() const {
    if (!playing_->world) {
        return std::nullopt;
    }

    MatchLook seen = playing_->world->look();
    if (playing_->keys) {
        seen.chat = kept_chat(seen.chat, playing_->chat_set_up, playing_->keys->input.chat());
    }

    return seen;
}

void Match::advance(std::uint64_t now_ms, controls::Devices& devices) {
    Playing& playing = *playing_;
    // A finished online round plays no more: its engine's session is gone.
    if (playing.online && playing.online->finished()) {
        return;
    }

    const std::size_t frames = playing.clock.advance(now_ms);
    playing.now_ms = now_ms;
    // The session's ticks go on whatever the window does, as the network's
    // own timer does.
    if (playing.online) {
        playing.online->service(now_ms);
    }

    if (!playing.keys) {
        // The keys, the display's ticks, then the steps, as WA.exe's frame
        // goes.
        if (!playing.end) {
            playing.read_playback_keys(devices);
        }

        if (std::exchange(playing.restart_asked, false)) {
            restart();
        }

        Playing& played = *playing_;
        played.tick_display(frames);
        played.playback_frames();
        played.follow_end();
        return;
    }

    // While its window is minimized WA's frame has no engine frame due and runs
    // no tick of the display: the match waits, its round's end too. The clock
    // runs on, so nothing is caught up once it's shown.
    if (playing.minimized) {
        return;
    }

    // The frame's keys, the display's ticks, then the engine frames due,
    // as WA.exe's frame goes.
    if (!playing.end) {
        playing.read_keys(devices);
    }

    playing.tick_display(frames);
    const std::size_t taken = playing.run_frames([&playing, &devices] { playing.live_frame(devices); });

    playing.engine.display_frame(static_cast<std::int32_t>(taken));
    playing.show_chat_lines();
    // What the frame's keys and steps did to the weapon panel, followed as the
    // frame is drawn: a minimized frame, which draws nothing, follows none.
    if (playing.world) {
        controls::MatchInput& input = playing.keys->input;
        // The look around's panel, while it is open or slides out, in the
        // place of the one the turn's keys work.
        if (playing.looking && (playing.looking->panel.open() || playing.looking->panel.slide() != 0)) {
            playing.world->follow_panel(playing.engine.match(), playing.looking->panel, playing.looking->focus);
        } else {
            playing.world->follow_panel(playing.engine.match(), input.panel(), input.focus().pointer);
        }
    }

    playing.follow_end();
}

// The match's display suspended and back, from the window's WM_SIZE.
void Match::set_minimized(bool minimized, controls::Devices& devices) {
    Playing& playing = *playing_;
    if (!playing.keys || minimized == playing.minimized) {
        return;
    }

    playing.minimized = minimized;
    playing.engine.suspend_display(minimized);
    if (minimized) {
        devices.suspend_display();
    } else {
        devices.resume_display();
    }
}

MatchFrame Match::frame() {
    Playing& playing = *playing_;
    if (!playing.world) {
        return {};
    }

    playing.world->show_escape_menu(EscapeMenu::open(playing.engine));
    FrameTimes times = playing.times();
    if (keeps_colour_ && playing.backend == DrawBackend::SDL) {
        times.round_end_fade = 0;
    }

    WorldFrame drawn = playing.world->frame(playing.engine.match(), times);
    return {.drawn = std::move(drawn.world),
            .hud = std::move(drawn.hud),
            .palette = playing.world->palette(),
            .layers = playing.world->layers()};
}

std::optional<MatchEnd> Match::end() const { return playing_->end; }

bool Match::live() const { return playing_->keys != nullptr; }

bool Match::online() const { return playing_->online != nullptr; }

bool Match::typing() const { return playing_->keys != nullptr && playing_->keys->input.chat().open; }

bool Match::is_lesson() const { return playing_->lesson; }

bool Match::is_deathmatch() const { return playing_->screen == LocalScreen::DEATHMATCH; }

bool Match::is_quick_cpu() const { return playing_->screen == LocalScreen::QUICK_CPU; }

std::optional<sim::RoundResults> Match::deathmatch_results() const {
    const Playing& playing = *playing_;
    if (playing.screen != LocalScreen::DEATHMATCH || playing.end == MatchEnd::UNPORTED_STEP) {
        return std::nullopt;
    }

    return playing.engine.results();
}

std::optional<LessonEnd> Match::lesson_end() const {
    const Playing& playing = *playing_;
    if (!playing.lesson || playing.end == MatchEnd::UNPORTED_STEP) {
        return std::nullopt;
    }

    LessonEnd ended{.results = playing.engine.results(), .alliances = {}};
    const auto& roster = playing.engine.match().settings.roster;
    const std::size_t teams = std::min(ended.results.teams.size(), roster.size());
    for (std::size_t team = 0; team < teams; ++team) {
        ended.alliances.push_back(roster.at(team).alliance);
    }

    return ended;
}

std::optional<OnlineRoundEnd> Match::finish_online(std::uint32_t random) {
    Playing& playing = *playing_;
    if (!playing.online || playing.online->finished()) {
        return std::nullopt;
    }

    std::optional<sim::RoundResults> results;
    if (playing.end == MatchEnd::ROUND_ENDED) {
        results = playing.engine.results();
    }

    OnlineRoundEnd ended = playing.online->finish(results, playing.folder, random);
    playing.stop_sound();
    spdlog::info("the online round is over at step {}", playing.steps);
    return ended;
}

std::optional<OfflineRoundEnd> Match::finish_offline(std::uint32_t random) {
    Playing& playing = *playing_;
    const std::optional<OfflineRound> taken = std::exchange(playing.offline, std::nullopt);
    if (!taken || !taken->launched) {
        return std::nullopt;
    }

    const OfflineRound& round = *taken;
    OfflineRoundEnd ended{.outcome = sim::setup::RoundOutcome::QUIT,
                          .rolling_seed = round.named_map
                                              ? match_setup::named_map_seed(playing.folder, *round.named_map, random)
                                              : round.launched->rolling_seed,
                          .winner = -1,
                          .played = std::nullopt};
    if (playing.end != MatchEnd::ROUND_ENDED) {
        return ended;
    }

    const sim::RoundResults results = playing.engine.results();
    const auto& roster = round.launched->settings.roster;
    if (const std::optional<std::size_t> winner = sim::setup::round_winner(results);
        winner && *winner < roster.size()) {
        // The team selector's alliance byte: the team's colour.
        ended.winner = roster.at(*winner).speech_bank;
    }

    auto counted = sim::setup::count_round(round.request, *round.launched, results);
    if (!counted) {
        spdlog::warn("the round isn't counted: {}", counted.error().detail);
        return ended;
    }

    ended.outcome = counted->outcome;
    if (counted->outcome != sim::setup::RoundOutcome::QUIT) {
        ended.played =
            PlayedRound{.counted = std::move(counted->request), .launched = *round.launched, .results = results};
    }

    spdlog::info(
        "the round is counted: {}",
        counted->outcome == sim::setup::RoundOutcome::NEXT_ROUND
            ? "the match goes on"
            : (counted->outcome == sim::setup::RoundOutcome::MATCH_OVER ? "the match is over" : "back to Match setup"));
    return ended;
}

bool Match::take_minimise() { return std::exchange(playing_->minimise_asked, false); }

std::optional<std::int32_t> Match::take_volume() { return std::exchange(playing_->volume_asked, std::nullopt); }

EscapeMenuShown Match::escape_menu() const {
    switch (EscapeMenu::open(playing_->engine)) {
    case renderer::match_view::MenuOpen::MENU:
        return EscapeMenuShown::MENU;
    case renderer::match_view::MenuOpen::CONFIRMATION:
        return EscapeMenuShown::CONFIRMATION;
    case renderer::match_view::MenuOpen::NONE:
        break;
    }

    return EscapeMenuShown::NONE;
}

std::shared_ptr<sound::MatchSound> Match::sound() const { return playing_->sound; }

std::size_t Match::steps() const { return playing_->steps; }

const sim::MatchState& Match::state() const { return playing_->engine.match(); }

controls::MatchInput* Match::input() { return playing_->keys ? &playing_->keys->input : nullptr; }

match_engine::TimingPhase Match::timing_phase() const { return playing_->engine.timing_phase(); }

std::expected<std::optional<SavedRecording>, std::string> Match::save_recording() {
    Playing& playing = *playing_;
    const std::optional<RoundLog> log = std::exchange(playing.log, std::nullopt);
    if (!log) {
        return std::nullopt;
    }

    // The engine's release ends the record stream with the round's end.
    playing.engine.finish();
    const std::vector<sim::Command> recorded = playing.engine.take_recorded();
    auto saved = log->save(playing.folder, recorded);
    if (!saved) {
        return std::unexpected(std::move(saved.error()));
    }

    spdlog::info("the round's recording is saved as {}", saved->name);
    return *std::move(saved);
}

std::uint32_t Match::checksum() const { return sim::match_checksum(playing_->engine.match()); }

}  // namespace wh::game
