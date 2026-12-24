// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/controls/engine/chat_setup.hh>

#include <array>
#include <cstdint>
#include <string_view>

namespace wh::game {

// How large a match's weapon panel is drawn: WA's own size, half as large
// again, and twice as large, each as far as the screen has room for it.
enum class PanelSize : std::uint8_t {
    SMALL,
    MEDIUM,
    LARGE,
};

inline constexpr std::array PANEL_SIZES{PanelSize::SMALL, PanelSize::MEDIUM, PanelSize::LARGE};

// The size's name, as the settings keep it.
[[nodiscard]] constexpr std::string_view panel_size_name(PanelSize size) {
    switch (size) {
    case PanelSize::SMALL:
        return "small";
    case PanelSize::MEDIUM:
        return "medium";
    case PanelSize::LARGE:
        return "large";
    }

    return {};
}

// How a match is drawn, as the player sets it: WA's display options, with WA's
// own defaults, and the drop shadow, on at first. They change what is shown and
// never the match. A match's keys change them as it plays, and WA keeps them
// for the next match (saved to the registry after every match, read back at the
// start of the next).
struct MatchLook {
    // The detail level Insert steps through in a match: at 0 a flat sky and
    // the water's middle front row; from 1 all the water's front rows and
    // its front strip; from 2 the sky in colour bands, the water's back rows
    // and the band behind the land; from 3 the smooth sky gradient and
    // debris pushed by explosions; from 4 that debris moved and drawn; at 5
    // the backdrop's sprites and the drifting decor.
    static constexpr std::int32_t MOST_DETAIL = 5;

    std::int32_t detail = MOST_DETAIL;
    // The worms' name and health tags and the crates' labels drawn
    // see-through (Options\InfoTransparency), off out of the box.
    bool see_through_tags = false;
    // While a recording plays: the clocks to parts of a second, the game
    // speed to more digits, every mine's fuse and every shot's in flight,
    // and what each crate holds (Options\InfoSpy). A match played live shows
    // none of it.
    bool replay_info = true;
    // The teams' energy bars slid into sight (Options\EnergyBar), which
    // Shift+Delete slides out and back in.
    bool energy_bars = true;
    // The land and the things in the world cast a darker copy of themselves
    // on the sky and the scenery behind them.
    bool drop_shadow = true;
    PanelSize weapon_panel = PanelSize::MEDIUM;
    // The chat's lines, open and with the history, and whether the history
    // is pinned (Options\ChatLines, PinnedChatLines and ChatPinned), which
    // Ctrl with the arrows and Ctrl with PageDown or PageUp change. Out of
    // the box the open lines are the screen's own.
    controls::ChatOptions chat{};

    bool operator==(const MatchLook&) const = default;
};

}  // namespace wh::game
