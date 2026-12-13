// SPDX-License-Identifier: GPL-3.0-or-later
// The app's updates as the player meets them: the General section's rows,
// the toasts, and the install as the app ends. The release is a folder the
// test writes, which the fetch reads in place of GitHub (docs/rules.md,
// rule 11).
#include <app_access.hh>
#include <overlays/toast.hh>

#include <wh/app/app.hh>
#include <wh/app/settings.hh>
#include <wh/sdl/gpu/gpu.hh>
#include <wh/sdl/window/window.hh>
#include <wh/updates/install.hh>
#include <wh/updates/sha256.hh>
#include <wh/updates/updater.hh>

#include <support/shown_words.hh>
#include <support/temp_folder.hh>
#include <support/waiting.hh>

#include <catch2/catch_test_macros.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

using wh::app::App;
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

    App app(const Settings& settings) const {
        auto made =
            App::create({.settings = settings,
                         .visibility = wh::sdl::Visibility::HIDDEN,
                         .updates = wh::updates::UpdaterOptions{
                             .version = "0.2.0",
                             .base_url = std::string(RELEASE_URL),
                             .folder = temp.root() / "Updates",
                             .install = {.kind = wh::updates::InstallKind::APPIMAGE,
                                         .file = "BaitAndTackle-x86_64.AppImage",
                                         .where = image,
                                         .all_users = false},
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
    CHECK(AppAccess::toast(app).shown());

    press(SDL_SCANCODE_RETURN, SDLK_RETURN);
    REQUIRE(button_says(app, "RESTART"));
    CHECK(shown_words(AppAccess::ui(app), "menu", "update-line") == "Version 99.0.0 installs as you quit");
    CHECK(contents(release.image) == "the old AppImage");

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
