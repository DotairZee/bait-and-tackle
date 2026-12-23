// SPDX-License-Identifier: GPL-3.0-or-later
#include <overlays/update_window.hh>

#include <wh/rmlui/page_layer.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>
#include <wh/sdl/files/folders.hh>
#include <wh/sdl/gpu/gpu.hh>
#include <wh/sdl/window/video.hh>
#include <wh/sdl/window/window.hh>
#include <wh/ui/input.hh>
#include <wh/updates/updater.hh>

#include <support/captured_logs.hh>
#include <support/shown_words.hh>

#include <catch2/catch_test_macros.hpp>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

using wh::app::update_window_values;
using wh::app::UpdateWindow;
using wh::rmlui::PageLayer;
using wh::rmlui::PageValue;
using wh::rmlui::PageValues;
using wh::rmlui::UI;
using wh::rmlui::test::shown_words;
using wh::ui::ActionChanged;
using wh::ui::Key;
using wh::ui::KeyChanged;
using wh::ui::UIAction;
using wh::updates::UpdateState;
using wh::updates::UpdateStatus;

namespace {

constexpr int WIDTH = 640;
constexpr int HEIGHT = 480;
constexpr std::string_view PAGE = "update-window";
constexpr std::string_view VERSION = "0.2.0";

UpdateStatus status_of(UpdateState state, bool can_install = true) {
    UpdateStatus status;
    status.state = state;
    status.version = "0.3.0";
    status.size = 31'400'000;
    status.can_install = can_install;
    return status;
}

std::string text_of(const UpdateStatus& status, const char* name) {
    return std::get<std::string>(update_window_values(status, VERSION).at(name));
}

template <typename T>
T must(std::expected<T, std::string>&& result) {
    if (!result) {
        FAIL(result.error());
    }

    return std::move(result).value();
}

std::filesystem::path update_page() { return must(wh::sdl::base_folder()) / "pages" / "update-window.rml"; }

// An interface on a hidden window, with the window's model.
struct WindowUI {
    WindowUI()
        : window(must(wh::sdl::create_window("wh-app-core-tests", WIDTH, HEIGHT, wh::sdl::WindowState::NORMAL,
                                             wh::sdl::WindowMode::WINDOWED)))
        , device(must(wh::sdl::create_gpu_device()))
        , swapchain(must(wh::sdl::create_swapchain(device, window)))
        , ui(must(UI::create(device, swapchain))) {
        for (const auto& file : std::filesystem::directory_iterator(must(wh::sdl::base_folder()) / "fonts")) {
            if (file.path().extension() == ".ttf") {
                must(ui.load_font(file.path()));
            }
        }

        must(UpdateWindow::add_model(ui));
    }

    std::optional<std::string> words(std::string_view id) {
        ui.update({.width = WIDTH, .height = HEIGHT});
        return shown_words(ui, PAGE, id);
    }

    wh::sdl::Video video;
    wh::sdl::Window window;
    wh::sdl::GpuDevice device;
    wh::sdl::Swapchain swapchain;
    UI ui;
};

}  // namespace

TEST_CASE("the update window's words and buttons follow the new version", "[app]") {
    const UpdateStatus out = status_of(UpdateState::AVAILABLE);
    CHECK(text_of(out, "title") == "Bait & Tackle 0.3.0 is out");
    CHECK(text_of(out, "line") == "You have 0.2.0. The download is 31.4 MB, and you can play on meanwhile.");
    CHECK(text_of(out, "go_action") == "settings:update:download");
    CHECK(update_window_values(out, VERSION).at("whats_new") == PageValue{true});

    const UpdateStatus unpacked = status_of(UpdateState::AVAILABLE, false);
    CHECK(text_of(unpacked, "line") ==
          "You have 0.2.0. This copy can't update itself: it was unpacked from a .zip or .tar.gz, or built from the "
          "source.");
    CHECK(text_of(unpacked, "go") == "DOWNLOAD PAGE");
    CHECK(text_of(unpacked, "go_action") == "settings:update:release-page");
    CHECK(update_window_values(unpacked, VERSION).at("whats_new") == PageValue{false});

    const UpdateStatus downloading = status_of(UpdateState::DOWNLOADING);
    CHECK(text_of(downloading, "title") == "Downloading Bait & Tackle 0.3.0");
    CHECK(text_of(downloading, "go").empty());
    CHECK(text_of(downloading, "later") == "PLAY ON");

    const UpdateStatus ready = status_of(UpdateState::READY);
    CHECK(text_of(ready, "go") == "RESTART NOW");
    CHECK(text_of(ready, "go_action") == "settings:update:restart");
    CHECK(text_of(ready, "later") == "WHEN I QUIT");

    for (const UpdateState nothing :
         {UpdateState::IDLE, UpdateState::CHECKING, UpdateState::UP_TO_DATE, UpdateState::FAILED}) {
        CHECK(text_of(status_of(nothing), "title").empty());
    }
}

TEST_CASE("the update window goes from the news to the download to the restart, and with a failed one", "[app]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const wh::testing::CapturedLogs logs;
    WindowUI shown;
    UpdateWindow window(update_page());

    // Without news there is no window, whatever the updater has.
    window.follow(shown.ui, status_of(UpdateState::AVAILABLE), VERSION, true);
    CHECK_FALSE(window.shown());

    window.tell();
    window.follow(shown.ui, status_of(UpdateState::AVAILABLE), VERSION, true);
    REQUIRE(window.shown());
    CHECK(shown.ui.shows(PageLayer::DIALOG));
    CHECK(shown.ui.focused(PAGE) == "update-go");
    CHECK(shown.words("update-go") == "UPDATE NOW");

    // A check running again leaves it as it is.
    window.follow(shown.ui, status_of(UpdateState::CHECKING), VERSION, true);
    CHECK(shown.words("update-title") == "Bait & Tackle 0.3.0 is out");

    window.follow(shown.ui, status_of(UpdateState::DOWNLOADING), VERSION, true);
    CHECK(shown.words("update-title") == "Downloading Bait & Tackle 0.3.0");
    CHECK(shown.words("update-go") == std::nullopt);
    CHECK(shown.ui.focused(PAGE) == "update-later");

    // A press on its way to PLAY ON meets WHEN I QUIT, never RESTART NOW.
    window.follow(shown.ui, status_of(UpdateState::READY), VERSION, true);
    CHECK(shown.words("update-go") == "RESTART NOW");
    CHECK(shown.ui.focused(PAGE) == "update-later");

    window.follow(shown.ui, status_of(UpdateState::FAILED), VERSION, true);
    CHECK_FALSE(window.shown());
    CHECK_FALSE(shown.ui.shows(PageLayer::DIALOG));
    CHECK(logs.warnings().empty());
}

TEST_CASE("the update window waits for the menu, and comes back after what covered it", "[app]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const UpdateStatus out = status_of(UpdateState::AVAILABLE);
    WindowUI shown;
    UpdateWindow window(update_page());
    window.tell();
    window.follow(shown.ui, out, VERSION, false);
    CHECK_FALSE(window.shown());
    window.follow(shown.ui, status_of(UpdateState::CHECKING), VERSION, true);
    CHECK_FALSE(window.shown());

    window.follow(shown.ui, out, VERSION, true);
    CHECK(window.shown());
    window.follow(shown.ui, out, VERSION, false);
    CHECK_FALSE(window.shown());
    window.follow(shown.ui, out, VERSION, true);
    CHECK(window.shown());

    SECTION("put away, it stays away") {
        REQUIRE(window.apply_action("update-window:close", shown.ui));
        window.follow(shown.ui, out, VERSION, true);
        CHECK_FALSE(window.shown());
    }

    SECTION("a download started elsewhere meanwhile is no news") {
        window.follow(shown.ui, out, VERSION, false);
        window.follow(shown.ui, status_of(UpdateState::DOWNLOADING), VERSION, true);
        window.follow(shown.ui, out, VERSION, true);
        CHECK_FALSE(window.shown());
    }
}

TEST_CASE("the update window opens over no other dialog", "[app]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    WindowUI shown;
    UpdateWindow window(update_page());
    must(shown.ui.show("please-wait", must(wh::sdl::base_folder()) / "pages" / "please-wait.rml", PageLayer::DIALOG));
    window.tell();
    window.follow(shown.ui, status_of(UpdateState::READY), VERSION, true);
    CHECK_FALSE(window.shown());
    shown.ui.hide("please-wait");
    window.follow(shown.ui, status_of(UpdateState::READY), VERSION, true);
    CHECK(window.shown());
}

TEST_CASE("Escape and B put the update window away, and other keys and actions aren't its own", "[app]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    WindowUI shown;
    UpdateWindow window(update_page());
    const KeyChanged escape{.key = Key::ESCAPE, .down = true};
    CHECK_FALSE(window.apply_input(escape, shown.ui));

    window.tell();
    window.follow(shown.ui, status_of(UpdateState::AVAILABLE), VERSION, true);
    REQUIRE(window.shown());
    CHECK_FALSE(window.apply_input(KeyChanged{.key = Key::ESCAPE, .down = false}, shown.ui));
    CHECK_FALSE(window.apply_input(KeyChanged{.key = Key::ESCAPE, .down = true, .repeat = true}, shown.ui));
    CHECK_FALSE(window.apply_input(KeyChanged{.key = Key::C, .down = true}, shown.ui));
    CHECK_FALSE(window.apply_action("settings:update:download", shown.ui));
    CHECK(window.shown());
    CHECK(window.apply_input(escape, shown.ui));
    CHECK_FALSE(window.shown());

    window.tell();
    window.follow(shown.ui, status_of(UpdateState::AVAILABLE), VERSION, true);
    REQUIRE(window.shown());
    CHECK(window.apply_input(ActionChanged{.action = UIAction::BACK, .down = true}, shown.ui));
    CHECK_FALSE(window.shown());
}

TEST_CASE("an update window whose page doesn't open isn't shown, and says why once", "[app]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const wh::testing::CapturedLogs logs;
    WindowUI shown;
    UpdateWindow window(must(wh::sdl::base_folder()) / "pages" / "no-such-page.rml");
    window.tell();
    window.follow(shown.ui, status_of(UpdateState::AVAILABLE), VERSION, true);
    CHECK_FALSE(window.shown());
    CHECK_FALSE(logs.warnings().empty());
}
