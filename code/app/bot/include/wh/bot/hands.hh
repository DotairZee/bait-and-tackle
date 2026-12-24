// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot::Hands -- carry out a plan's steps one frame at a time, as a player
// at the keyboard and the mouse does: keys, buttons and the pointer's moves
// go to the devices, and the hands read the match and its input as they go
// (the item in hand, the aim, the worm's state, the cursor, the weapon panel).
#pragma once

#include <wh/bot/plan.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/mouse_button.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace wh::bot {

class Hands {
public:
    Hands(const Plan& plan, Turn turn) : steps_(plan.steps), turn_(turn) {}

    // The frame's keys, buttons and pointer moves, before the match's frame
    // reads them.
    void act(const sim::MatchState& state, controls::MatchInput& input, controls::Devices& devices);

    [[nodiscard]] bool done() const { return index_ >= steps_.size(); }

    // Whether a step could not be done and the plan stopped there.
    [[nodiscard]] bool stopped() const { return stopped_; }

    // Whether every step is done and the hands rest, but for the finger a WATCH
    // step keeps on the fire key: no key still to let up,
    // no gap after a key still to wait out. The steps of a plan that follows
    // start in a copy of the match taken now as they would in this one; the
    // arrow keys a last KEYS step left down stay down in the copy's devices,
    // and the next hands find them there.
    [[nodiscard]] bool idle() const {
        return done() && wait_ == 0 && pending_up_ == Key::NONE && held_ == Key::NONE && !button_down_ && !fire_down_;
    }

    // The step the hands are at.
    [[nodiscard]] std::size_t at() const { return index_; }

private:
    void tap(controls::Devices& devices, Key which);
    // The arrow keys down to just those of `arrows`.
    void set_arrows(controls::Devices& devices, std::int32_t arrows);
    void click(controls::Devices& devices, controls::MouseButton button);
    // An item with no function key, picked from the weapon panel: the second
    // button opens it, the pointer goes to the item's cell, the first button
    // picks it.
    void pick_from_panel(const controls::WeaponPanel& panel, Weapon weapon, controls::Devices& devices);
    // A frame of a DRIVE step: whether the step is over.
    bool drive(const sim::MatchState& state, const Step& step, controls::Devices& devices);
    // A frame of the watch a WATCH step began.
    void watch_walkers(const sim::MatchState& state, controls::Devices& devices);
    void next();
    void stop();

    std::vector<Step> steps_;
    Turn turn_;
    std::size_t index_ = 0;
    std::int32_t tries_ = 0;
    std::int32_t closes_ = 0;  // the taps of Page Up given an open chat line
    std::int32_t wait_ = 0;
    Key pending_up_ = Key::NONE;
    Key held_ = Key::NONE;
    std::optional<controls::MouseButton> button_down_;
    // The arrow keys KEYS steps hold down, read off the devices as the hands
    // start.
    std::int32_t arrows_ = 0;
    bool started_ = false;
    std::int32_t count_at_pick_ = 0;
    // While a DRIVE step drives: where the vehicle was at its last look, and
    // the looks since it got anywhere.
    std::int32_t driven_x_ = 0;
    std::int32_t blocked_ = 0;
    // The watch a WATCH step began: the most setting the walkers off has been
    // worth, the frames until the key goes down once it is time, and whether
    // it is pressed until they are gone (SetOff::roped).
    std::optional<Step> watch_;
    std::int64_t best_ = 0;
    std::int32_t watched_ = 0;
    std::optional<std::int32_t> due_;
    bool firing_ = false;
    bool fire_down_ = false;
    bool stopped_ = false;
};

}  // namespace wh::bot
