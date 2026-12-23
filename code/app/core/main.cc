// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sdl/main.hh>

#include <wh/app/app.hh>
#include <wh/app/command_line.hh>
#include <wh/app/game_files.hh>
#include <wh/app/logging.hh>
#include <wh/app/settings.hh>
#include <wh/app/version.hh>
#include <wh/controls/actions/binding_set.hh>
#include <wh/crash/crash_watch.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/match/match.hh>
#include <wh/match_setup/game_schemes.hh>
#include <wh/network/endpoint.hh>
#include <wh/network/host_name.hh>
#include <wh/network/name_lookup.hh>
#include <wh/protocol/lan/discovery.hh>
#include <wh/protocol/wormnat/control.hh>
#include <wh/protocol/wormnet/browse.hh>
#include <wh/protocol/wormnet/http.hh>
#include <wh/sdl/app_metadata.hh>
#include <wh/sdl/clock.hh>
#include <wh/sdl/files/folders.hh>
#include <wh/sdl/files/programs.hh>
#include <wh/sdl/log.hh>
#include <wh/sdl/messages.hh>
#include <wh/steam/install_folders.hh>
#include <wh/updates/install.hh>
#include <wh/updates/updater.hh>
#include <wh/utils/utf8.hh>
#include <wh/wormnet/game_list.hh>

#ifdef _WIN32
#include <wh/windows/single_run.hh>
#endif

#include <spdlog/cfg/env.h>
#include <spdlog/spdlog.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>

namespace {

constexpr const char* ORGANISATION_NAME = "bait-and-tackle";
constexpr const char* USER_FOLDER_NAME = "bait-and-tackle";
constexpr const char* SETTINGS_FILE_NAME = "settings.toml";
constexpr const char* APP_NAME = "Bait & Tackle";
// In the user folder: a new version downloaded waits here to be installed.
constexpr const char* UPDATES_FOLDER_NAME = "Updates";

#if defined(_WIN32)
constexpr wh::updates::System SYSTEM = wh::updates::System::WINDOWS;
constexpr std::string_view SYSTEM_NAME = "Windows";
#elif defined(__APPLE__)
constexpr wh::updates::System SYSTEM = wh::updates::System::MAC;
constexpr std::string_view SYSTEM_NAME = "macOS";
#else
constexpr wh::updates::System SYSTEM = wh::updates::System::LINUX;
constexpr std::string_view SYSTEM_NAME = "Linux";
#endif
constexpr bool WIDE_POINTERS = sizeof(void*) == sizeof(std::uint64_t);
// Set, the run starts by writing a crash file of a crash that didn't happen,
// for the General section's problem report to be tried with.
constexpr const char* TEST_CRASH_FILE = "BAIT_AND_TACKLE_TEST_CRASH_FILE";

// Without a log file the app still runs, logging to the console alone.
std::filesystem::path start_log_file(const std::filesystem::path& folder) {
    const auto file = wh::app::start_logging(folder);
    if (!file) {
        spdlog::warn("no log file: {}", file.error());
        return {};
    }

    spdlog::info("log file {}", wh::utils::utf8_text(*file));
    return *file;
}

// A crash or a hang from here on is reported in the log, and a crash in the
// user folder's crash file too. Without a user folder, the report goes to
// the console alone.
void watch_crashes(const std::filesystem::path& log, const std::filesystem::path& folder, const std::string& about) {
    wh::crash::watch_crashes(
        {.log = log, .crash_file = folder.empty() ? folder : folder / wh::crash::CRASH_FILE_NAME, .about = about});
    if (wh::sdl::environment_text(TEST_CRASH_FILE)) {
        wh::crash::report_crash("no crash: a test of the report, as BAIT_AND_TACKLE_TEST_CRASH_FILE asks");
    }
}

void save_settings(const wh::app::Settings& settings, const std::filesystem::path& file) {
    if (const auto saved = settings.save(file); !saved) {
        spdlog::warn("settings not saved to {}: {}", wh::utils::utf8_text(file), saved.error());
        return;
    }

    spdlog::info("settings saved");
}

// Off until Bait & Tackle has an app number of its own on Steam: under
// another's, an invitation accepted opens that one's program. With this on,
// the lobby's help for Invite friends (pages/lobby.rml) names Steam again.
constexpr bool STEAM_INVITES = false;

// The Steam helper goes beside the program, by those who have it: the app
// ships without it, as it is linked with Steam's own library. Empty with the
// invitations off, whatever is beside the program.
std::filesystem::path steam_helper() {
    if (!STEAM_INVITES) {
        return {};
    }

#ifdef _WIN32
    constexpr const char* HELPER = "bait-and-tackle-steam.exe";
#else
    constexpr const char* HELPER = "bait-and-tackle-steam";
#endif
    const auto beside = wh::sdl::base_folder();
    return beside ? *beside / HELPER : std::filesystem::path();
}

// A run with no usable folder set opens on the Welcome page, offering the
// one Steam has, when it has one.
wh::app::FirstRun first_run() {
    auto game = wh::app::find_steam_game(wh::steam::install_folders());
    if (!game) {
        spdlog::warn("Steam has no copy of the game");
        return {};
    }

    spdlog::info("found the game in Steam: {}", wh::utils::utf8_text(*game));
    return wh::app::FirstRun{.found = std::move(game)};
}

// Without one the app runs as before, with nothing to play.
void log_game_folder(const std::filesystem::path& folder) {
    if (folder.empty()) {
        spdlog::info("no game folder");
        return;
    }

    spdlog::info("game folder {}", wh::utils::utf8_text(folder));
    if (!wh::app::has_game_files(folder)) {
        spdlog::warn("the game folder has no {}", wh::app::GAME_GRAPHICS);
    }
}

// The match a run starts on: the file given, when it plays. Without one the
// app starts on the menu.
std::optional<wh::game::Match> load_match(const std::optional<std::filesystem::path>& file,
                                          const std::filesystem::path& game_folder,
                                          const wh::controls::BindingSet& bindings) {
    if (!file) {
        return std::nullopt;
    }

    if (game_folder.empty()) {
        spdlog::warn("{} isn't played: there's no game folder", wh::utils::utf8_text(*file));
        return std::nullopt;
    }

    const auto builtins = wh::match_setup::game_builtin_schemes(wh::filesystem::GameFolder(game_folder));
    if (!builtins) {
        spdlog::warn("{} isn't played: {}", wh::utils::utf8_text(*file),
                     wh::app::unread_schemes_text(builtins.error()));
        return std::nullopt;
    }

    auto match = wh::game::Match::load(*file, game_folder, *builtins, bindings);
    if (!match) {
        spdlog::warn("{} isn't played: {}", wh::utils::utf8_text(*file), match.error());
        return std::nullopt;
    }

    return *std::move(match);
}

// The servers a run asks, logged as the run starts: the command line can
// put others in place of WormNET's and WormNAT2's.
void log_servers(const wh::app::CommandLine::Server& wormnet, const wh::app::CommandLine::Server& wormnat) {
    const auto named = [](const wh::app::CommandLine::Server& server, std::uint16_t port) {
        return std::format("{}:{}", server.host, server.port.value_or(port));
    };
    spdlog::info("WormNET {}, WormNAT2 {}", named(wormnet, wh::protocol::wormnet::http::DEFAULT_PORT),
                 named(wormnat, wh::protocol::wormnat::CONTROL_PORT));
}

// Where the app looks for a new version, and how this copy installs one:
// none without a user folder, which a download is kept in.
std::optional<wh::updates::UpdaterOptions> update_options(
    const std::expected<std::filesystem::path, std::string>& folder, std::string_view version) {
    if (!folder) {
        return std::nullopt;
    }

    wh::updates::InstallClues clues{
        .system = SYSTEM, .wide = WIDE_POINTERS, .program_folder = {}, .appimage = {}, .program_files = {}};
    if (const auto base = wh::sdl::base_folder()) {
        clues.program_folder = *base;
    }
    if (const auto appimage = wh::sdl::environment_text("APPIMAGE")) {
        clues.appimage = wh::utils::utf8_path(*appimage);
    }
    if (const auto program_files = wh::sdl::environment_text("ProgramFiles")) {
        clues.program_files = wh::utils::utf8_path(*program_files);
    }
    wh::updates::Install install = wh::updates::find_install(clues);
    if (install.kind == wh::updates::InstallKind::NONE) {
        spdlog::info("updates: this copy can't install them itself");
    } else {
        spdlog::info("updates: installed from {} at {}", install.file, wh::utils::utf8_text(install.where));
    }
    return wh::updates::UpdaterOptions{.version = std::string(version),
                                       .base_url = std::string(wh::updates::RELEASE_DOWNLOADS),
                                       .folder = *folder / UPDATES_FOLDER_NAME,
                                       .install = std::move(install)};
}

// The General section's problem report, made from the user folder onto the
// Desktop; none without a user folder.
std::optional<wh::app::CrashReports> crash_reports(const std::expected<std::filesystem::path, std::string>& folder,
                                                   const std::string& about) {
    if (!folder) {
        return std::nullopt;
    }

    return wh::app::CrashReports{
        .folder = *folder, .about = about, .out_folder = wh::sdl::desktop_folder().value_or(std::filesystem::path())};
}

int fail(const std::string& error) {
    spdlog::error("{}", error);
    wh::sdl::show_error(wh::app::WINDOW_TITLE, error);
    return 1;
}

}  // namespace

int main(int argc, char* argv[]) {
    const std::string version = wh::app::version_text(wh::app::build_version());
    // --version starts nothing, not even the log. A command line that is
    // refused is logged once the log has started.
    const auto command_line = wh::app::CommandLine::parse(argc, argv);
    if (command_line && command_line->version) {
        std::println("bait-and-tackle {}", version);
        return 0;
    }

    // Without a user folder the app still runs, but logs to the console alone
    // and starts from the default settings, keeping none.
    const auto folder = wh::sdl::user_folder(ORGANISATION_NAME, USER_FOLDER_NAME);
    std::filesystem::path log;
    if (folder) {
        log = start_log_file(*folder);
    } else {
        spdlog::warn("no user folder: {}", folder.error());
    }

    spdlog::info("{} {}, based on WORMHEAD {}", APP_NAME, version, wh::app::build_version().based_on);
    const std::string about =
        std::format("{} {} on {}, {}-bit", APP_NAME, version, SYSTEM_NAME, WIDE_POINTERS ? 64 : 32);
    watch_crashes(log, folder.value_or(std::filesystem::path()), about);
#ifdef _WIN32
    // Held while the app runs: the installer of an update waits for it to go.
    const wh::windows::RunningMark running_mark(wh::updates::RUNNING_MUTEX);
#endif
    spdlog::cfg::load_env_levels();
    wh::sdl::forward_logs_to_spdlog();
    // Before SDL starts, which logs them.
    if (const auto named = wh::sdl::set_app_metadata(APP_NAME, version); !named) {
        spdlog::warn("SDL doesn't know the app's version: {}", named.error());
    }

    std::optional<std::filesystem::path> settings_file;
    wh::app::Settings settings;
    if (folder) {
        settings_file = *folder / SETTINGS_FILE_NAME;
        spdlog::info("settings file {}", wh::utils::utf8_text(*settings_file));
        settings = wh::app::Settings::load(*settings_file);
    }

    if (!command_line) {
        return fail(command_line.error());
    }

    // The Welcome page opens when no folder is set, and again when the game
    // has gone from the one that is, as when Steam moves it to another
    // library.
    std::optional<wh::app::FirstRun> first;
    if (!command_line->game_folder && !wh::app::has_game_files(settings.game.folder)) {
        first = first_run();
    }

    // --game-dir is for this run only; the settings keep their own folder.
    const std::filesystem::path game_folder = command_line->game_folder.value_or(settings.game.folder);
    log_game_folder(game_folder);

    // The app's own run is where WormNET's server, the WormNAT2 proxy and the
    // local network's broadcast are named: an app made without them, as a
    // test's, asks none of them. The command line can name other servers.
    // A game hosted takes players at every address of this machine, on
    // WA.exe's port, and one on the local network answers the lists' queries
    // there too, and is announced on the broadcast.
    const auto wormnet = command_line->wormnet.value_or(
        wh::app::CommandLine::Server{.host = std::string(wh::protocol::wormnet::TEAM17_HOST), .port = std::nullopt});
    const auto wormnat = command_line->wormnat.value_or(
        wh::app::CommandLine::Server{.host = std::string(wh::protocol::wormnat::PROXY_HOST), .port = std::nullopt});
    log_servers(wormnet, wormnat);
    wh::wormnet::GameListOptions wormnet_options;
    wormnet_options.host = wormnet.host;
    wormnet_options.port = wormnet.port.value_or(wh::protocol::wormnet::http::DEFAULT_PORT);
    wormnet_options.local_query =
        wh::network::Endpoint{.address = wh::network::BROADCAST, .port = wh::protocol::lan::DISCOVERY_PORT};
    wh::app::HostingOptions hosting{
        .server = wormnet.host,
        .server_port = wormnet_options.port,
        .proxy = wormnat.host,
        .proxy_port = wormnat.port.value_or(wh::protocol::wormnat::CONTROL_PORT),
        // Looked up as WA.exe looks them up as it starts, for a game hosted
        // directly in a WormNET room; nothing waits for the answer.
        .own_addresses = wh::network::NameLookup(wh::network::host_name()),
        .local_answer_at = {.address = wh::network::ANY_ADDRESS, .port = wh::protocol::lan::DISCOVERY_PORT},
        .local_announce_at =
            wh::network::Endpoint{.address = wh::network::BROADCAST, .port = wh::protocol::lan::DISCOVERY_PORT},
        .game_at = {.address = wh::network::ANY_ADDRESS, .port = wh::protocol::lan::DEFAULT_GAME_PORT}};
    auto app = wh::app::App::create({.settings = settings,
                                     .game_folder = game_folder,
                                     .match = load_match(command_line->replay, game_folder, settings.controls.bindings),
                                     .first_run = first,
                                     .wormnet = std::move(wormnet_options),
                                     .hosting = std::move(hosting),
                                     .updates = update_options(folder, wh::app::build_version().number),
                                     .crash_reports = crash_reports(folder, about),
                                     .invite = command_line->invite.value_or(""),
                                     .steam_helper = steam_helper()});
    if (!app) {
        return fail(app.error());
    }

    // Each part of the loop is named for a crash's or hang's report, and
    // each frame finished tells the hang watch the loop goes on.
    while (app->running()) {
        wh::crash::set_phase("handling events");
        app->handle_events();
        if (app->take_settings_changed() && settings_file) {
            wh::crash::set_phase("saving the settings");
            save_settings(app->settings(), *settings_file);
        }

        wh::crash::set_phase("advancing the app");
        app->advance(wh::sdl::ticks());
        wh::crash::set_phase("drawing a frame");
        if (auto drawn = app->draw(); !drawn) {
            return fail(drawn.error());
        }

        wh::crash::set_phase("waiting for the next frame");
        if (const auto next = app->next_frame_ns(wh::sdl::ticks_ns())) {
            wh::sdl::sleep_until_ns(*next);
        }

        wh::crash::beat();
    }

    wh::crash::set_phase("stopping");

    if (settings_file) {
        save_settings(app->settings(), *settings_file);
    }

    if (const auto installed = app->install_update(); !installed) {
        spdlog::warn("the update isn't installed: {}", installed.error());
    }

    if (const auto& failure = app->failure()) {
        return fail(*failure);
    }

    spdlog::info("stopped");
    return 0;
}
