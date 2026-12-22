// SPDX-License-Identifier: GPL-3.0-or-later
#include <online/steam_invites.hh>

#include <wh/sdl/files/helper_program.hh>
#include <wh/steam/friends.hh>
#include <wh/utils/utf8.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace wh::app {

void SteamInvites::start(const std::filesystem::path& helper) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(helper, error)) {
        return;
    }

    auto started = sdl::HelperProgram::start(std::vector<std::string>{utils::utf8_text(helper)});
    if (!started) {
        spdlog::warn("the Steam helper doesn't start: {}", started.error());
        return;
    }

    helper_.emplace(std::move(started).value());
    steam_ = {};
}

void SteamInvites::follow(std::string_view link, bool listing, std::uint64_t now_ms) {
    if (!helper_) {
        return;
    }

    const steam::SteamStep before = steam_.step();
    // Its last lines are read before its end is.
    const bool running = helper_->running();
    for (const std::string& line : helper_->heard()) {
        steam_.heard(line);
    }

    if (steam_.step() != before) {
        spdlog::info("Steam {}: {}", steam_.step() == steam::SteamStep::READY ? "is ready" : "can't be reached",
                     steam_.word());
    }

    steam_.offer(link);
    if (!listing) {
        ask_at_ = 0;
    } else if (now_ms >= ask_at_) {
        ask_at_ = now_ms + ASK_FRIENDS_EVERY;
        steam_.ask();
    }

    const std::vector<std::string> lines = steam_.take_lines();
    const bool told = std::ranges::all_of(lines, [this](const std::string& line) { return helper_->say(line); });
    if (!running || !told) {
        spdlog::info("the Steam helper ended");
        helper_.reset();
    }
}

}  // namespace wh::app
