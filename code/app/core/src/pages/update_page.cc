// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/update_page.hh>

#include <pages/settings_page.hh>

#include <spdlog/spdlog.h>

#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace wh::app {

namespace {

constexpr std::string_view CHECK_ACTION = "settings:update-check:";
constexpr std::string_view AUTOMATIC_ACTION = "settings:update-automatic:";

constexpr std::array<std::pair<std::string_view, UpdateAsked>, 4> ASKED{{
    {"settings:update:check", UpdateAsked::CHECK},
    {"settings:update:download", UpdateAsked::DOWNLOAD},
    {"settings:update:restart", UpdateAsked::RESTART},
    {"settings:update:release-page", UpdateAsked::RELEASE_PAGE},
}};

constexpr double BYTES_A_MEGABYTE = 1'000'000.0;

std::optional<bool> switched(std::string_view action, std::string_view named) {
    if (!action.starts_with(named)) {
        return std::nullopt;
    }
    const std::string_view to = action.substr(named.size());
    if (to == "on" || to == "off") {
        return to == "on";
    }
    return std::nullopt;
}

struct Shown {
    std::string line;
    std::string_view button;
    std::optional<UpdateAsked> asked;
};

Shown shown(const updates::UpdateStatus& status) {
    using updates::UpdateState;
    const std::string size = status.size == 0 ? std::string() : std::format(" ({})", download_size(status.size));
    switch (status.state) {
    case UpdateState::IDLE:
        return {.line = {}, .button = "CHECK", .asked = UpdateAsked::CHECK};
    case UpdateState::CHECKING:
        return {.line = "Looking for a new version", .button = "...", .asked = std::nullopt};
    case UpdateState::UP_TO_DATE:
        return {.line = "This is the newest version", .button = "CHECK", .asked = UpdateAsked::CHECK};
    case UpdateState::AVAILABLE:
        if (status.can_install) {
            return {.line = std::format("Version {} is out{}", status.version, size),
                    .button = "UPDATE",
                    .asked = UpdateAsked::DOWNLOAD};
        }
        return {.line = std::format("Version {} is out: download it from its page", status.version),
                .button = "PAGE",
                .asked = UpdateAsked::RELEASE_PAGE};
    case UpdateState::DOWNLOADING:
        return {.line = std::format("Downloading version {}{}", status.version, size),
                .button = "...",
                .asked = std::nullopt};
    case UpdateState::READY:
        return {.line = std::format("Version {} installs as you quit", status.version),
                .button = "RESTART",
                .asked = UpdateAsked::RESTART};
    case UpdateState::FAILED:
        return {.line = status.problem, .button = "TRY AGAIN", .asked = UpdateAsked::CHECK};
    }
    return {};
}

}  // namespace

rmlui::PageValues update_values(const updates::UpdateStatus& status, std::string_view version) {
    const Shown now = shown(status);
    const bool news = status.state == updates::UpdateState::AVAILABLE ||
                      status.state == updates::UpdateState::DOWNLOADING || status.state == updates::UpdateState::READY;
    return {
        {"this_version", std::string(version)},
        {"update_line", now.line},
        {"update_button", std::string(now.button)},
        {"update_action", now.asked ? std::string(update_action(*now.asked)) : std::string()},
        {"update_news", news},
    };
}

std::string download_size(std::uint64_t bytes) {
    return std::format("{:.1f} MB", static_cast<double>(bytes) / BYTES_A_MEGABYTE);
}

void show_update(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version) {
    for (const auto& [name, value] : update_values(status, version)) {
        if (const auto set = ui.set_value(SETTINGS_MODEL, name, value); !set) {
            spdlog::error("the General section can't show {}: {}", name, set.error());
        }
    }
}

std::optional<bool> update_check_chosen(std::string_view action) { return switched(action, CHECK_ACTION); }

std::optional<bool> update_automatic_chosen(std::string_view action) { return switched(action, AUTOMATIC_ACTION); }

std::string_view update_action(UpdateAsked asked) {
    for (const auto& [action, what] : ASKED) {
        if (what == asked) {
            return action;
        }
    }
    return {};
}

std::optional<UpdateAsked> update_asked(std::string_view action) {
    for (const auto& [named, asked] : ASKED) {
        if (action == named) {
            return asked;
        }
    }
    return std::nullopt;
}

}  // namespace wh::app
