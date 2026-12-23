// SPDX-License-Identifier: GPL-3.0-or-later
#include <overlays/update_window.hh>

#include <pages/update_page.hh>

#include <wh/rmlui/page_layer.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>
#include <wh/ui/input.hh>
#include <wh/updates/updater.hh>

#include <spdlog/spdlog.h>

#include <expected>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace wh::app {

namespace {

using updates::UpdateState;

constexpr std::string_view PAGE_NAME = "update-window";
constexpr std::string_view MODEL = "update_window";
constexpr std::string_view GO_ID = "update-go";
constexpr std::string_view LATER_ID = "update-later";
constexpr std::string_view CLOSE_ACTION = "update-window:close";

struct Words {
    std::string title;
    std::string line;
    std::string_view go;
    std::string_view go_action;
    bool whats_new = false;
    std::string_view later;
    std::string_view later_hint;
};

Words out_words(const updates::UpdateStatus& status, std::string_view version) {
    const std::string title = std::format("Bait & Tackle {} is out", status.version);
    if (!status.can_install) {
        // Its page is where the changes are told too.
        return {.title = title,
                .line = std::format("You have {}. This copy can't update itself: it was unpacked from a .zip or "
                                    ".tar.gz, or built from the source.",
                                    version),
                .go = "DOWNLOAD PAGE",
                .go_action = update_action(UpdateAsked::RELEASE_PAGE),
                .later = "NOT NOW",
                .later_hint = "Not now"};
    }

    return {.title = title,
            .line = std::format("You have {}. The download is {}, and you can play on meanwhile.", version,
                                download_size(status.size)),
            .go = "UPDATE NOW",
            .go_action = update_action(UpdateAsked::DOWNLOAD),
            .whats_new = true,
            .later = "NOT NOW",
            .later_hint = "Not now"};
}

Words words_of(const updates::UpdateStatus& status, std::string_view version) {
    switch (status.state) {
    case UpdateState::AVAILABLE:
        return out_words(status, version);
    case UpdateState::DOWNLOADING:
        return {.title = std::format("Downloading Bait & Tackle {}", status.version),
                .line = "You can play on meanwhile. The menu says when it is ready.",
                .go = {},
                .go_action = {},
                .later = "PLAY ON",
                .later_hint = "Play on"};
    case UpdateState::READY:
        return {.title = std::format("Bait & Tackle {} is ready", status.version),
                .line = "To install it, Bait & Tackle closes and starts again. Or it installs as you quit.",
                .go = "RESTART NOW",
                .go_action = update_action(UpdateAsked::RESTART),
                .later = "WHEN I QUIT",
                .later_hint = "When I quit"};
    case UpdateState::IDLE:
    case UpdateState::CHECKING:
    case UpdateState::UP_TO_DATE:
    case UpdateState::FAILED:
        break;
    }

    return {};
}

bool puts_away(const ui::Event& event) {
    if (const auto* key = std::get_if<ui::KeyChanged>(&event)) {
        return key->down && !key->repeat && key->key == ui::Key::ESCAPE;
    }

    const auto* pad = std::get_if<ui::ActionChanged>(&event);
    return pad != nullptr && pad->down && pad->action == ui::UIAction::BACK;
}

}  // namespace

rmlui::PageValues update_window_values(const updates::UpdateStatus& status, std::string_view version) {
    const Words words = words_of(status, version);
    return {{"title", words.title},
            {"line", words.line},
            {"go", std::string(words.go)},
            {"go_action", std::string(words.go_action)},
            {"whats_new", words.whats_new},
            {"later", std::string(words.later)},
            {"later_hint", std::string(words.later_hint)}};
}

UpdateWindow::UpdateWindow(std::filesystem::path page_file) : page_file_(std::move(page_file)) {}

std::expected<void, std::string> UpdateWindow::add_model(rmlui::UI& ui) {
    return ui.add_model(MODEL, update_window_values({}, {}));
}

void UpdateWindow::follow(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version, bool on_menu) {
    // A check that runs again tells what it found once it is done.
    if (!shown_ && (!waiting_ || !on_menu || status.state == UpdateState::CHECKING)) {
        return;
    }

    if (shown_) {
        if (!on_menu) {
            close(ui);
            waiting_ = true;
        } else if (status.state != UpdateState::CHECKING && status != told_) {
            waiting_ = false;
            if (words_of(status, version).title.empty()) {
                close(ui);
            } else {
                show(ui, status, version);
            }
        }

        return;
    }

    // What the player saw to in the General section meanwhile is no news.
    if (status.state != UpdateState::AVAILABLE && status.state != UpdateState::READY) {
        waiting_ = false;
        return;
    }

    if (!ui.shows(rmlui::PageLayer::DIALOG) && !ui.text_field_focused()) {
        open(ui, status, version);
    }
}

void UpdateWindow::open(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version) {
    waiting_ = false;
    if (const auto opened = ui.show(PAGE_NAME, page_file_, rmlui::PageLayer::DIALOG); !opened) {
        spdlog::error("the update window doesn't show: {}", opened.error());
        return;
    }

    shown_ = true;
    show(ui, status, version);
}

void UpdateWindow::close(rmlui::UI& ui) {
    if (std::exchange(shown_, false)) {
        ui.hide(PAGE_NAME);
    }
}

void UpdateWindow::show(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version) {
    told_ = status;
    for (const auto& [name, value] : update_window_values(status, version)) {
        if (const auto set = ui.set_value(MODEL, name, value); !set) {
            spdlog::error("the update window can't show {}: {}", name, set.error());
        }
    }

    // Only a download is a harmless press: a window that comes up as the
    // player presses Enter never quits the app by it.
    ui.refresh();
    if (!ui.focus(PAGE_NAME, status.state == UpdateState::AVAILABLE ? GO_ID : LATER_ID)) {
        spdlog::warn("the update window has nothing lit");
    }
}

bool UpdateWindow::apply_input(const ui::Event& event, rmlui::UI& ui) {
    if (!shown_ || !puts_away(event)) {
        return false;
    }

    close(ui);
    return true;
}

bool UpdateWindow::apply_action(std::string_view action, rmlui::UI& ui) {
    if (action != CLOSE_ACTION) {
        return false;
    }

    close(ui);
    return true;
}

}  // namespace wh::app
