// SPDX-License-Identifier: GPL-3.0-or-later
// wh::app::SteamInvites -- Steam's invitations, through the Steam helper: a
// program of its own beside the app's, which alone talks with Steam
// (wh/steam/friends.hh). A copy of the app without the helper has none.
#pragma once

#include <wh/sdl/files/helper_program.hh>
#include <wh/steam/friends.hh>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace wh::app {

// How often the friends are asked for while their window shows, in
// milliseconds.
inline constexpr std::uint64_t ASK_FRIENDS_EVERY = 5000;

class SteamInvites {
public:
    // Starts the helper at `helper`; with none there, nothing.
    void start(const std::filesystem::path& helper);

    // Once a frame at `now_ms`: `link` joins the game the player hosts,
    // empty with none, and `listing` while the friends' window shows.
    void follow(std::string_view link, bool listing, std::uint64_t now_ms);

    // Whether the player's friends can be invited.
    [[nodiscard]] bool ready() const { return helper_ && steam_.step() == steam::SteamStep::READY; }

    [[nodiscard]] steam::Friends& friends() { return steam_; }

private:
    std::optional<sdl::HelperProgram> helper_;
    steam::Friends steam_;
    std::uint64_t ask_at_ = 0;
};

}  // namespace wh::app
