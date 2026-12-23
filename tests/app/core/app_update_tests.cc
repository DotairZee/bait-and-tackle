// SPDX-License-Identifier: GPL-3.0-or-later
// The app's updates as the player meets them: the General section's rows,
// the window over the menu, the toasts, and the install as the app ends. The release is a folder the
// test writes, which the fetch reads in place of GitHub (docs/rules.md,
// rule 11).
#include <app_access.hh>
#include <overlays/toast.hh>
#include <overlays/update_window.hh>
#include <screens/match_screen.hh>
#include <screens/menu_screen.hh>
#include <screens/porthole.hh>
#include <screens/screen.hh>

#include <wh/app/app.hh>
#include <wh/app/settings.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_loading.hh>
#include <wh/menu/menu_page.hh>
#include <wh/rmlui/page_box.hh>
#include <wh/rmlui/ui.hh>
#include <wh/sdl/gpu/gpu.hh>
#include <wh/sdl/window/window.hh>
#include <wh/updates/install.hh>
#include <wh/updates/sha256.hh>
#include <wh/updates/updater.hh>

#include <support/installed_schemes.hh>
#include <support/shown_words.hh>
#include <support/synthetic_game.hh>
#include <support/synthetic_match.hh>
#include <support/temp_folder.hh>
#include <support/virtual_gamepad.hh>
#include <support/waiting.hh>

#include <catch2/catch_test_macros.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>

using wh::app::App;
using wh::app::MatchScreen;
using wh::app::MenuScreen;
using wh::app::Settings;
using wh::app::test::AppAccess;
using wh::rmlui::test::shown_words;
using wh::sdl::gpu_available;

namespace {

constexpr std::string_view RELEASE_URL = "https://example.invalid/nightly/";
constexpr std::string_view NEW_APPIMAGE = "the new AppImage";

std::string contents(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

void press(SDL_Scancode scancode, SDL_Keycode keycode) {
    for (const bool down : {true, false}) {
        SDL_Event event{};
        event.type = static_cast<Uint32>(down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP);
        event.key.scancode = scancode;
        event.key.key = keycode;
        event.key.down = down;
        REQUIRE(SDL_PushEvent(&event));
    }
}

struct Release {
    Release() : folder(temp.root() / "release"), image(temp.root() / "BaitAndTackle-x86_64.AppImage") {
        std::filesystem::create_directories(folder);
        std::ofstream(image, std::ios::binary) << "the old AppImage";
        std::ofstream(folder / "BaitAndTackle-x86_64.AppImage", std::ios::binary) << NEW_APPIMAGE;
        std::ofstream(folder / "bait-and-tackle-update.txt", std::ios::binary)
            << std::format("version 99.0.0\nfile BaitAndTackle-x86_64.AppImage {} {}\n", NEW_APPIMAGE.size(),
                           wh::updates::sha256_of(std::as_bytes(std::span(NEW_APPIMAGE))));
    }

    App app(const Settings& settings, wh::updates::InstallKind kind = wh::updates::InstallKind::APPIMAGE) const {
        auto made = App::create(
            {.settings = settings,
             .visibility = wh::sdl::Visibility::HIDDEN,
             .updates = wh::updates::UpdaterOptions{
                 .version = "0.2.0",
                 .base_url = std::string(RELEASE_URL),
                 .folder = temp.root() / "Updates",
                 .install = {.kind = kind, .file = "BaitAndTackle-x86_64.AppImage", .where = image, .all_users = false},
                 .fetch = [from = folder](const std::string& url, const std::filesystem::path& to,
                                          int /*seconds*/) -> std::expected<void, std::string> {
                     std::error_code error;
                     std::filesystem::copy_file(from / url.substr(RELEASE_URL.size()), to,
                                                std::filesystem::copy_options::overwrite_existing, error);
                     if (error) {
                         return std::unexpected("not found");
                     }
                     return {};
                 }}});
        if (!made) {
            FAIL(made.error());
        }
        return std::move(made).value();
    }

    wh::testing::TempFolder temp{"wh-app-update"};
    std::filesystem::path folder;
    std::filesystem::path image;
};

// The frames go on until the General section's update button says `word`.
bool button_says(App& app, std::string_view word) {
    return wh::test::until([&app, word] {
        app.handle_events();
        app.advance(0);
        if (!app.draw().has_value()) {
            return false;
        }
        return shown_words(AppAccess::ui(app), "menu", "update-button") == word;
    });
}

// Past the moment of the run's first check.
constexpr std::uint64_t CHECKED_MS = 21'000;
constexpr std::string_view WINDOW = "update-window";

std::optional<std::string> window_words(const App& app, std::string_view id) {
    return shown_words(AppAccess::ui(app), WINDOW, id);
}

// A frame of the app at `now_ms`.
void frame(App& app, std::uint64_t now_ms) {
    app.handle_events();
    app.advance(now_ms);
    REQUIRE(app.draw().has_value());
}

// The frames go on at `now_ms` until the window's title says `title`.
bool window_says(App& app, std::string_view title, std::uint64_t now_ms = CHECKED_MS) {
    return wh::test::until([&] {
        frame(app, now_ms);
        return window_words(app, "update-title") == title;
    });
}

std::string lit(const App& app) { return AppAccess::ui(app).focused(WINDOW); }

// A press and a release of the left button on the middle of the element `id`
// of the window.
void click_on(const App& app, std::string_view id) {
    const auto found = AppAccess::ui(app).box(WINDOW, id);
    REQUIRE(found.has_value());
    const wh::rmlui::PageBox box = found.value_or(wh::rmlui::PageBox{});
    for (const bool down : {true, false}) {
        SDL_Event event{};
        event.type = static_cast<Uint32>(down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP);
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = down;
        event.button.x = static_cast<float>(box.left) + (static_cast<float>(box.width) / 2.0F);
        event.button.y = static_cast<float>(box.top) + (static_cast<float>(box.height) / 2.0F);
        REQUIRE(SDL_PushEvent(&event));
    }
}

}  // namespace

TEST_CASE("the General section looks for a new version when asked, downloads it, and the app installs it as it ends",
          "[app]") {
    if (!gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const Release release;
    Settings settings;
    // Only when asked: no check is due at the test's moment 0 anyway.
    settings.updates.check = false;
    App app = release.app(settings);
    app.handle_events();
    REQUIRE(app.draw().has_value());

    // Two tabs along is Settings, on General, which opens on the folder's
    // button; the update button is under the name and the two steppers.
    for (const auto& [scancode, keycode] :
         {std::pair(SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN), std::pair(SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN),
          std::pair(SDL_SCANCODE_DOWN, SDLK_DOWN), std::pair(SDL_SCANCODE_DOWN, SDLK_DOWN),
          std::pair(SDL_SCANCODE_DOWN, SDLK_DOWN), std::pair(SDL_SCANCODE_DOWN, SDLK_DOWN)}) {
        press(scancode, keycode);
        app.handle_events();
        REQUIRE(app.draw().has_value());
    }
    REQUIRE(shown_words(AppAccess::ui(app), "menu", "update-button") == "CHECK");
    CHECK(shown_words(AppAccess::ui(app), "menu", "update-line") == std::nullopt);

    press(SDL_SCANCODE_RETURN, SDLK_RETURN);
    REQUIRE(button_says(app, "UPDATE"));
    CHECK(shown_words(AppAccess::ui(app), "menu", "update-line") == "Version 99.0.0 is out (0.0 MB)");
    // The window tells it too, over the menu, and leaves it to the section
    // once it is put away.
    CHECK(window_words(app, "update-title") == "Bait & Tackle 99.0.0 is out");
    CHECK_FALSE(AppAccess::toast(app).shown());
    press(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
    frame(app, 0);
    CHECK_FALSE(AppAccess::update_window(app).shown());

    press(SDL_SCANCODE_RETURN, SDLK_RETURN);
    REQUIRE(button_says(app, "RESTART"));
    CHECK(shown_words(AppAccess::ui(app), "menu", "update-line") == "Version 99.0.0 installs as you quit");
    CHECK(contents(release.image) == "the old AppImage");
    CHECK(window_words(app, "update-title") == "Bait & Tackle 99.0.0 is ready");

    SDL_Event quit{};
    quit.type = static_cast<Uint32>(SDL_EVENT_QUIT);
    REQUIRE(SDL_PushEvent(&quit));
    app.handle_events();
    CHECK_FALSE(app.running());
    REQUIRE(app.install_update().has_value());
    CHECK(contents(release.image) == NEW_APPIMAGE);
}

TEST_CASE("the General section's steppers switch looking for updates and installing them automatically", "[app]") {
    if (!gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const Release release;
    App app = release.app({});
    app.handle_events();
    REQUIRE(app.draw().has_value());
    std::ignore = app.take_settings_changed();
    for (const auto& [scancode, keycode] :
         {std::pair(SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN), std::pair(SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN),
          std::pair(SDL_SCANCODE_DOWN, SDLK_DOWN), std::pair(SDL_SCANCODE_DOWN, SDLK_DOWN),
          std::pair(SDL_SCANCODE_LEFT, SDLK_LEFT), std::pair(SDL_SCANCODE_DOWN, SDLK_DOWN),
          std::pair(SDL_SCANCODE_RIGHT, SDLK_RIGHT)}) {
        press(scancode, keycode);
        app.handle_events();
        REQUIRE(app.draw().has_value());
    }
    CHECK(app.settings().updates == Settings::Updates{.check = false, .automatic = true});
    CHECK(app.take_settings_changed());
    // Nothing found, nothing installs.
    REQUIRE(app.install_update().has_value());
    CHECK(contents(release.image) == "the old AppImage");
}

TEST_CASE("the window over the menu offers a new version, downloads it, and restarts the app to install it", "[app]") {
    if (!gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const Release release;
    App app = release.app({});
    REQUIRE(window_says(app, "Bait & Tackle 99.0.0 is out"));
    CHECK_FALSE(AppAccess::toast(app).shown());
    CHECK(window_words(app, "update-go") == "UPDATE NOW");
    CHECK(window_words(app, "update-news") == "WHAT'S NEW");
    CHECK(window_words(app, "update-later") == "NOT NOW");

    // The arrows go round its buttons and stay in it, and the menu's own
    // keys don't reach the menu under it.
    CHECK(lit(app) == "update-go");
    press(SDL_SCANCODE_UP, SDLK_UP);
    press(SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN);
    frame(app, CHECKED_MS);
    CHECK(lit(app) == "update-go");
    CHECK(std::get<MenuScreen>(AppAccess::screen(app)).page() == wh::menu::MenuPage::GAME);
    press(SDL_SCANCODE_DOWN, SDLK_DOWN);
    frame(app, CHECKED_MS);
    CHECK((lit(app) == "update-news" || lit(app) == "update-later"));
    press(SDL_SCANCODE_UP, SDLK_UP);
    frame(app, CHECKED_MS);
    CHECK(lit(app) == "update-go");

    // Downloaded, it waits lit on the button that doesn't quit the app.
    press(SDL_SCANCODE_RETURN, SDLK_RETURN);
    REQUIRE(window_says(app, "Bait & Tackle 99.0.0 is ready"));
    CHECK_FALSE(AppAccess::toast(app).shown());
    CHECK(window_words(app, "update-go") == "RESTART NOW");
    CHECK(window_words(app, "update-news") == std::nullopt);
    CHECK(window_words(app, "update-later") == "WHEN I QUIT");
    CHECK(lit(app) == "update-later");
    press(SDL_SCANCODE_UP, SDLK_UP);
    frame(app, CHECKED_MS);
    REQUIRE(lit(app) == "update-go");
    press(SDL_SCANCODE_RETURN, SDLK_RETURN);
    app.handle_events();
    CHECK_FALSE(app.running());
}

TEST_CASE("Not now puts the window away by the mouse and the gamepad, and it stays away", "[app]") {
    if (!gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    const Release release;
    App app = release.app({});
    REQUIRE(window_says(app, "Bait & Tackle 99.0.0 is out"));
    SECTION("the mouse") {
        click_on(app, "update-later");
        frame(app, CHECKED_MS);
    }

    SECTION("the gamepad's B") {
        wh::test::VirtualGamepad gamepad;
        frame(app, CHECKED_MS);
        gamepad.press(SDL_GAMEPAD_BUTTON_EAST, true);
        gamepad.press(SDL_GAMEPAD_BUTTON_EAST, false);
        frame(app, CHECKED_MS);
    }

    CHECK_FALSE(AppAccess::update_window(app).shown());
    CHECK(app.running());
    frame(app, CHECKED_MS);
    CHECK_FALSE(AppAccess::update_window(app).shown());
    SDL_ResetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
}

TEST_CASE("a copy that can't install itself is offered the download page", "[app]") {
    if (!gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const Release release;
    App app = release.app({}, wh::updates::InstallKind::NONE);
    REQUIRE(window_says(app, "Bait & Tackle 99.0.0 is out"));
    CHECK(window_words(app, "update-go") == "DOWNLOAD PAGE");
    CHECK(window_words(app, "update-news") == std::nullopt);
    CHECK(window_words(app, "update-later") == "NOT NOW");
}

TEST_CASE("a new version found as a match plays is told by a toast, and by the window once the menu is back", "[app]") {
    if (!gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    constexpr std::uint64_t LEFT_MS = CHECKED_MS + 1000;
    const Release release;
    const wh::match_setup::test::SyntheticGame game;
    wh::testing::install_match_files(game);
    Settings settings;
    settings.game.folder = game.folder().root();
    App app = release.app(settings);
    app.handle_events();
    AppAccess::load_match(app,
                          [folder = game.folder().root()](
                              const wh::game::MatchLoadSteps& steps) -> std::expected<wh::game::Match, std::string> {
                              return wh::game::Match::load(WH_PROTOCOL_DATASET_DIR "/offline-500-short.WAgame", folder,
                                                           wh::testing::folder_builtin_schemes(folder),
                                                           wh::controls::default_bindings(), steps);
                          },
                          {.replay_row = std::nullopt});
    AppAccess::finish_loading(app);
    REQUIRE(std::holds_alternative<MatchScreen>(AppAccess::screen(app)));
    REQUIRE(wh::test::until([&app] {
        app.handle_events();
        app.advance(CHECKED_MS);
        return AppAccess::toast(app).shown();
    }));
    REQUIRE(std::holds_alternative<MatchScreen>(AppAccess::screen(app)));
    CHECK_FALSE(AppAccess::update_window(app).shown());

    // The menu closes in over the match left first.
    press(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
    app.handle_events();
    REQUIRE(std::holds_alternative<MenuScreen>(AppAccess::screen(app)));
    app.advance(LEFT_MS);
    CHECK_FALSE(AppAccess::update_window(app).shown());
    CHECK(window_says(app, "Bait & Tackle 99.0.0 is out", LEFT_MS + wh::app::Porthole::TAKES_MS));
}

TEST_CASE("installing automatically, a new version is told by a toast alone", "[app]") {
    if (!gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const Release release;
    Settings settings;
    settings.updates.automatic = true;
    App app = release.app(settings);
    REQUIRE(wh::test::until([&app] {
        frame(app, CHECKED_MS);
        return AppAccess::toast(app).shown();
    }));
    frame(app, CHECKED_MS);
    CHECK_FALSE(AppAccess::update_window(app).shown());
}
