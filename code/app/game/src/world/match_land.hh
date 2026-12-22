// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/renderer/art/match_art.hh>
#include <wh/renderer/driver/display_driver.hh>
#include <wh/renderer/match_view/world/land_art.hh>
#include <wh/renderer/match_view/world/land_view.hh>
#include <wh/sim/events/land_edit.hh>
#include <wh/sim/events/match_event.hh>
#include <wh/sim/state/match_state.hh>

#include <expected>
#include <optional>
#include <span>
#include <vector>

namespace wh::game {

// A match's land as the display shows it. The match's craters, cuts, landed
// girders and arrows, and a Bait & Tackle Boomerang stuck in land change the
// land's art here; the display driver draws the
// land from cells of its own, which take each change after the frame it
// happened in, so it shows from the next frame, as in WA.
class MatchLand {
public:
    // The land of `match` as set up, all of it on `driver`'s landscape. The
    // art and the driver outlive it.
    MatchLand(const renderer::MatchArt& art, const sim::MatchState& match, renderer::DisplayDriver& driver);

    // A crater, a cut, or a girder, an arrow or the Boomerang landed.
    void on_event(const sim::MatchEvent& event);
    // The step's changes wait for the frame's end.
    void after_step(const sim::MatchState& match);
    // After a frame is drawn: the changes waiting reach the driver's landscape.
    void show_changes();

    // The turn's snapshot is taken: the land as it is now is what the instant
    // replay puts back.
    void keep();
    // The instant replay's reload: the land as the match put its landscape
    // back, all of it waiting for the frame's end. Once Space gave the
    // landscape's undo up, the match's landscape stays as it is, and the land
    // with it.
    void put_back();

    // The land as the match has it now.
    [[nodiscard]] const renderer::match_view::LandView& view() const { return land_; }

private:
    void land_picture(const sim::LandImaged& landed);
    // The land view's changes wait for the frame's end.
    void queue_changes();
    void restore(std::span<const renderer::match_view::LandRect> changes);
    void warn_once(const std::expected<void, renderer::RasterError>& done);

    const renderer::MatchArt& art_;
    renderer::DisplayDriver& driver_;
    renderer::match_view::LandView land_;
    std::vector<renderer::match_view::LandRect> waiting_;
    // The land at the turn's snapshot; none before the first, and none while
    // the landscape's undo is given up.
    std::optional<renderer::match_view::LandSnapshot> kept_;
    bool warned_ = false;
};

}  // namespace wh::game
