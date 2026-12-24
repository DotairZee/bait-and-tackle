// SPDX-License-Identifier: GPL-3.0-or-later
// The hands: a plan's steps, a frame at a time.
#include <wh/bot/hands.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/vehicle_plans.hh>
#include <wh/bot/walkers.hh>
#include <wh/controls/events/key_event.hh>
#include <wh/controls/events/pointer_button_event.hh>
#include <wh/controls/events/pointer_motion.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/vehicle.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

namespace wh::bot {

namespace {

void key(wh::controls::Devices& devices, Key which, bool down) {
    static_cast<void>(devices.apply(wh::controls::KeyEvent{.key = which, .down = down}));
}

constexpr std::array ARROWS{std::pair{ARROW_LEFT, Key::LEFT}, std::pair{ARROW_RIGHT, Key::RIGHT},
                            std::pair{ARROW_UP, Key::UP}, std::pair{ARROW_DOWN, Key::DOWN}};

std::int32_t arrows_down(const wh::controls::Devices& devices) {
    std::int32_t arrows = 0;
    for (const auto& [bit, arrow] : ARROWS) {
        arrows |= devices.down(arrow) ? bit : 0;
    }

    return arrows;
}

// A frame of an aim key moves a vehicle's gun this much.
constexpr std::int32_t VEHICLE_AIM_STEP = 0x2C0;
// A vehicle that gains fewer pixels than this between two looks this many
// frames apart is against something, and jumps on it.
constexpr std::int32_t DRIVE_LOOK = 14;
constexpr std::int32_t BLOCKED_PIXELS = 3;

// Whether the worm stands with its last shot over, so that the fire key fires
// its next one of the turn: the match lets it once every worm the last shot
// knocked away has come to rest, a second or more after the shot.
bool shot_over(const wh::sim::MatchState& state, Turn turn) {
    const wh::sim::WormRecord& record = state.data.teams.teams.at(turn.team - 1).worms.at(turn.worm - 1);
    return (record.control_state == WormState::AIMING || record.control_state == WormState::IDLE ||
            record.control_state == WormState::RIDING) &&
           record.turn_running == 0 &&
           state.objects.get<wh::sim::Manager>(state.objects.root()).turn.worm_turn_ended == 0;
}

}  // namespace

void Hands::act(const wh::sim::MatchState& state, wh::controls::MatchInput& input, wh::controls::Devices& devices) {
    const wh::controls::Cursor& cursor = input.cursor();
    if (!started_) {
        started_ = true;
        arrows_ = arrows_down(devices);
    }

    watch_walkers(state, devices);

    if (pending_up_ != Key::NONE) {
        key(devices, pending_up_, false);
        pending_up_ = Key::NONE;
        wait_ = KEY_GAP;
        return;
    }

    if (button_down_) {
        static_cast<void>(devices.apply(wh::controls::PointerButtonEvent{.button = *button_down_, .down = false}));
        // The panel slides open over a few frames after its button.
        wait_ = *button_down_ == wh::controls::MouseButton::RIGHT ? PANEL_GAP : KEY_GAP;
        button_down_.reset();
        return;
    }

    if (wait_ > 0) {
        --wait_;
        return;
    }

    if (done()) {
        return;
    }

    // The arrows of KEYS steps come up as another kind of step starts; a tap
    // goes down in the same frame (on the Ninja Rope, letting go as a swing
    // ends), anything else after the gap.
    if (arrows_ != 0 && steps_[index_].what != Do::KEYS && steps_[index_].what != Do::DRIVE) {
        set_arrows(devices, 0);
        if (steps_[index_].what != Do::TAP) {
            wait_ = KEY_GAP;
            return;
        }
    }

    // A network match opens its chat line as it starts, and the line
    // takes the function keys: Page Up shuts it, as a player does before
    // the turn's keys.
    if (input.chat().open && closes_ < MOST_CHAT_CLOSES) {
        ++closes_;
        tap(devices, Key::PAGE_UP);
        return;
    }

    const Step& step = steps_[index_];
    const wh::sim::Worm* const worm = worm_of(state, turn_.team, turn_.worm);
    switch (step.what) {
    case Do::SELECT: {
        if (weapon_of(state, turn_.team) == step.weapon) {
            next();
            return;
        }

        const std::int32_t group = hotkey_group(state, step.weapon);
        if (!grouped(step.weapon, group)) {
            // A utility used as it is picked (the Damage x2) never comes
            // to hand: its count goes down instead.
            const std::int32_t count = ammo_of(state, step.weapon);
            if (tries_ == 0) {
                count_at_pick_ = count;
            } else if (count != count_at_pick_) {
                next();
                return;
            }

            if (++tries_ > MOST_PANEL_TRIES) {
                stop();
                return;
            }

            pick_from_panel(input.panel(), step.weapon, devices);
            return;
        }

        if (++tries_ > 12) {
            stop();
            return;
        }

        tap(devices, GROUP_KEYS[static_cast<std::size_t>(group)]);
        return;
    }
    case Do::FACE:
        if (worm == nullptr || worm->block.facing == step.a || ++tries_ > 3) {
            next();
            return;
        }

        tap(devices, step.a < 0 ? Key::LEFT : Key::RIGHT);
        return;
    case Do::AIM: {
        const sim::Vehicle* const vehicle = vehicle_ridden(state, turn_);
        const std::int32_t aim = vehicle != nullptr ? vehicle->block.aim
                                 : worm != nullptr  ? worm->block.aim_angle
                                                    : step.a;
        const std::int32_t moves = vehicle != nullptr ? VEHICLE_AIM_STEP : AIM_STEP;
        const Key wanted = std::abs(aim - step.a) <= moves / 2 ? Key::NONE : aim < step.a ? Key::UP : Key::DOWN;
        if (held_ != wanted && held_ != Key::NONE) {
            key(devices, held_, false);
            held_ = Key::NONE;
        }

        if (wanted == Key::NONE || ++tries_ > 200) {
            if (held_ != Key::NONE) {
                key(devices, held_, false);
                held_ = Key::NONE;
            }

            next();
            wait_ = KEY_GAP;
            return;
        }

        if (held_ == Key::NONE) {
            key(devices, wanted, true);
            held_ = wanted;
        }

        return;
    }
    case Do::TAP:
        tap(devices, step.key);
        next();
        return;
    case Do::HOLD:
        if (tries_ == 0) {
            key(devices, step.key, true);
        }

        if (++tries_ > step.a) {
            key(devices, step.key, false);
            next();
            wait_ = KEY_GAP;
        }

        return;
    case Do::HOLD_TWO:
        if (tries_ == 0) {
            key(devices, step.key, true);
            key(devices, step.other, true);
        }

        if (++tries_ > step.a) {
            key(devices, step.key, false);
            key(devices, step.other, false);
            next();
            wait_ = KEY_GAP;
        }

        return;
    case Do::POINT: {
        const std::int32_t dx = step.a - (cursor.x >> 16);
        const std::int32_t dy = step.b - (cursor.y >> 16);
        if ((dx == 0 && dy == 0) || ++tries_ > 6) {
            next();
            return;
        }

        static_cast<void>(devices.apply(wh::controls::PointerMotion{.dx = dx, .dy = dy}));
        return;
    }
    case Do::POINT_CRATE: {
        const Place at =
            worm != nullptr ? Place{.x = worm->entity.block.x.whole(), .y = worm->entity.block.y.whole()} : Place{};
        std::vector<Place> found = crates(state, step.weapon);
        if (found.empty() || ++tries_ > 6) {
            next();
            return;
        }

        const Place crate = *std::ranges::min_element(
            found, [at](Place one, Place other) { return distance(one, at) < distance(other, at); });
        const std::int32_t dx = crate.x + step.a - (cursor.x >> 16);
        const std::int32_t dy = crate.y + step.b - (cursor.y >> 16);
        if (dx == 0 && dy == 0) {
            next();
            return;
        }

        static_cast<void>(devices.apply(wh::controls::PointerMotion{.dx = dx, .dy = dy}));
        return;
    }
    case Do::CLICK:
        click(devices, wh::controls::MouseButton::LEFT);
        next();
        return;
    case Do::WAIT_STATE:
        if (state_of(state, turn_.team, turn_.worm) == static_cast<WormState>(step.a)) {
            next();
            return;
        }

        if (++tries_ > step.b) {
            stop();
        }

        return;
    case Do::WAIT_SHOT:
        if (shot_over(state, turn_)) {
            next();
            return;
        }

        if (++tries_ > step.a) {
            stop();
        }

        return;
    case Do::WAIT:
        if (++tries_ > step.a) {
            next();
        }

        return;
    case Do::KEYS:
        // A key tapped with the arrows goes down on the step's first frame
        // and comes up on its second, the arrows held all the while.
        if (tries_ == 0) {
            set_arrows(devices, step.b);
            if (step.key != Key::NONE) {
                key(devices, step.key, true);
            }
        } else if (tries_ == 1 && step.key != Key::NONE) {
            key(devices, step.key, false);
        }

        if (++tries_ >= step.a) {
            if (step.a == 1 && step.key != Key::NONE) {
                pending_up_ = step.key;
            }

            next();
        }

        return;
    case Do::WATCH:
        watch_ = step;
        best_ = 0;
        watched_ = 0;
        next();
        return;
    case Do::DRIVE:
        if (drive(state, step, devices)) {
            next();
        }

        return;
    }
}

void Hands::watch_walkers(const sim::MatchState& state, controls::Devices& devices) {
    // What setting them off is worth has started to fall once it is less than
    // this many hundredths of its most.
    constexpr std::int64_t FALLEN = 90;
    constexpr std::int64_t HUNDREDTHS = 100;
    // The longer they run the less is enough, down to a hit worth having.
    constexpr std::int32_t PATIENT_FRAMES = 600;
    constexpr std::int32_t LEAST_WORTH = 100;
    if (fire_down_) {
        key(devices, Key::SPACE, false);
        fire_down_ = false;
        return;
    }

    // A step of the plan's own has the key down.
    if (!watch_ || devices.down(Key::SPACE)) {
        return;
    }

    const std::optional<SetOff> now = set_off_now(state, turn_.team);
    if (!now) {
        due_.reset();
        firing_ = false;
        return;
    }

    if (!due_ && !firing_) {
        best_ = std::max(best_, now->value);
        const std::int64_t enough = std::max<std::int64_t>(
            watch_->a - (std::int64_t{watch_->a} * watched_ / PATIENT_FRAMES), std::min(watch_->a, LEAST_WORTH));
        ++watched_;
        if (best_ < enough || now->value * HUNDREDTHS >= best_ * FALLEN) {
            return;
        }

        due_ = watch_->b;
    }

    if (due_ && *due_ > 0) {
        --*due_;
        return;
    }

    // Another let go after it is watched afresh.
    due_.reset();
    best_ = 0;
    firing_ = now->roped;
    key(devices, Key::SPACE, true);
    fire_down_ = true;
}

bool Hands::drive(const sim::MatchState& state, const Step& step, controls::Devices& devices) {
    const sim::Vehicle* const vehicle = vehicle_ridden(state, turn_);
    if (vehicle == nullptr) {
        stop();
        return false;
    }

    const Place to{.x = step.a, .y = step.b};
    const bool bores = vehicle->block.action == sim::VehicleAction::DRILL;
    const bool stays = step.within == 0;
    const bool flies = vehicle->block.kind == sim::VehicleKind::HELICOPTER;
    const std::int32_t x = vehicle->entity.block.x.whole();
    if (tries_ == 0) {
        driven_x_ = x;
        blocked_ = 0;
    }

    ++tries_;
    // The drill starts the frame after its key.
    const bool over =
        stays ? tries_ > step.frames || (!flies && !bores && tries_ > 1) : arrived(*vehicle, to, step.within);
    if (over) {
        return true;
    }

    if (tries_ > step.frames) {
        set_arrows(devices, 0);
        stop();
        return false;
    }

    set_arrows(devices, arrows_to(state, *vehicle, to, step.within));
    if (flies || bores || tries_ % DRIVE_LOOK != 0) {
        return false;
    }

    if (std::abs(x - driven_x_) < BLOCKED_PIXELS && vehicle->block.crouch == 0 && vehicle->block.falling == 0 &&
        ++blocked_ > 1) {
        // Down for this frame: it comes up before the next key.
        tap(devices, Key::RETURN);
        blocked_ = 0;
    }

    driven_x_ = x;
    return false;
}

void Hands::set_arrows(wh::controls::Devices& devices, std::int32_t arrows) {
    for (const auto& [bit, arrow] : ARROWS) {
        const bool down = (arrows & bit) != 0;
        if (devices.down(arrow) != down) {
            key(devices, arrow, down);
        }
    }

    arrows_ = arrows;
}

void Hands::tap(wh::controls::Devices& devices, Key which) {
    key(devices, which, true);
    pending_up_ = which;
}

void Hands::click(wh::controls::Devices& devices, wh::controls::MouseButton button) {
    static_cast<void>(devices.apply(wh::controls::PointerButtonEvent{.button = button, .down = true}));
    button_down_ = button;
}

void Hands::pick_from_panel(const wh::controls::WeaponPanel& panel, Weapon weapon, wh::controls::Devices& devices) {
    if (!panel.open()) {
        click(devices, wh::controls::MouseButton::RIGHT);
        return;
    }

    if (panel.hovered_weapon() == weapon) {
        click(devices, wh::controls::MouseButton::LEFT);
        return;
    }

    const wh::controls::WeaponGrid& grid = panel.grid();
    for (std::int32_t row = 0; row < grid.row_count; ++row) {
        for (std::int32_t column = 0; column < grid.column_count; ++column) {
            if (grid.cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] == weapon) {
                const auto [x, y] = panel.cell_center({.column = column, .row = row});
                static_cast<void>(devices.apply(wh::controls::PointerMotion{.dx = (x - panel.cursor_x()) >> 16,
                                                                            .dy = (y - panel.cursor_y()) >> 16}));
                return;
            }
        }
    }
}

void Hands::next() {
    ++index_;
    tries_ = 0;
}

void Hands::stop() {
    index_ = steps_.size();
    stopped_ = true;
}

}  // namespace wh::bot
