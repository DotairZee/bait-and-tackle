// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/game/match/match.hh>
#include <wh/ids/weapon.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>
#include <wh/ui/input.hh>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wh::app {

// The crafting page over a match this machine plays (pages/crafting.rml): it
// opens from the weapon panel, in anyone's turn, and the match plays on under
// it. Its orders go to the match's engine (game::Match::craft).
class CraftingBench {
public:
    explicit CraftingBench(std::filesystem::path page_file);

    // The page's data model. Made once, before the page shows.
    [[nodiscard]] static std::expected<void, std::string> add_model(rmlui::UI& ui);

    // Every frame: the page opens once the match's panel asks for it, shows
    // the bench as the match has it, and goes with the match or its team.
    // None is no match.
    void follow(rmlui::UI& ui, game::Match* match);

    [[nodiscard]] bool shown() const { return shown_; }

    // Whether the page took `event`: Escape and a gamepad's B close it, and so
    // do the keys that open it, C and the right shoulder button. None while it
    // isn't shown.
    [[nodiscard]] bool apply_input(const ui::Event& event, rmlui::UI& ui);
    // Whether `action` was the page's: a tile pressed goes on to the card's
    // button for it, and a button gives its order.
    [[nodiscard]] bool apply_action(std::string_view action, game::Match& match, rmlui::UI& ui);

private:
    void open(rmlui::UI& ui, game::Match& match);
    void close(rmlui::UI& ui);
    // The page's values that changed since the last call.
    void show(rmlui::UI& ui, const game::Match& match);

    std::filesystem::path page_file_;
    bool shown_ = false;
    // The team it orders for, and the tile the card tells about.
    std::int32_t team_ = 0;
    ids::Weapon lit_ = ids::Weapon::NONE;
    // The number of the order given that the bench hasn't taken yet.
    std::optional<std::int32_t> asked_;
    std::vector<std::string> names_;
    rmlui::PageValues values_;
};

}  // namespace wh::app
