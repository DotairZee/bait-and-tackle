// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer::match_view's drawing of a weapon's projectile (its message RENDER):
// the shot's sprite turned by its spin mode, a walker's walk and a burrower's
// dig, its fuse over it, and, when it flies off the map, the pointer from the
// map's edge with the distance to it.
#pragma once

#include <wh/math/fixed.hh>
#include <wh/renderer/list/draw_list.hh>
#include <wh/renderer/match_view/text/text_image.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/sentry_state.hh>

#include <array>
#include <cstdint>
#include <expected>
#include <string>

namespace wh::renderer::match_view {

// How a shot's sprite turns (the weapon's spin mode).
enum class ShotSpin : std::int32_t {
    FUSE = 0,     // by the fuse burnt, a turn over the whole fuse
    ENTITY = 1,   // with the entity's own angle, ahead by its spin
    HEADING = 2,  // toward where it flies
    ROLL = 3,     // up to three frames on with its speed, mirrored its way
};

// One of the shot's two looks (the second once a homing shot starts homing):
// its sprite and spin.
struct ShotLook {
    std::int32_t sprite = 0;  // +4
    ShotSpin spin = ShotSpin::FUSE;  // +8
};

// Where one of Bait & Tackle's shots is in what it does.
struct BtShotScene {
    std::int32_t age = 0;      // the frames it has been at it
    std::int32_t left = 0;     // the frames left, or for one put out, the flight it had
    std::int32_t face = 0;     // the Dice Bomb's
    std::int32_t lashed = 0;   // how far a tongue or a tail is out (sim::LASH_WHOLE)
    bool tail = false;         // a Worm Stinger's, not a tongue
    std::int32_t sway = 0;     // Boggy B's sight's, in pixels
    std::int32_t turns = 0;    // a W1 Rocket's, still to wait
    math::Fixed end_x{};       // where it lashes, falls or lands
    math::Fixed end_y{};
};

struct ProjectileScene {
    math::Fixed x{};
    math::Fixed y{};
    math::Fixed speed_x{};
    math::Fixed speed_y{};
    std::int32_t angle = 0;
    std::int32_t spin = 0;
    bool targetable = false;
    bool settle_hold = false;
    bool drowned = false;
    bool halve_impulse = false;
    std::int32_t handle = 0;      // draw_handle() of the shot's handle
    std::int32_t direction = 0;   // negative mirrors the sprite
    ShotLook look{};
    ShotLook homing_look{};
    bool homing_started = false;
    sim::Flight flight = sim::Flight::NONE;
    std::int32_t fuse_left_ms = 0;
    std::int32_t fuse_ms = 0;        // the shot's whole fuse
    std::int32_t fuse_shown_ms = 0;  // the fuse is shown below it
    // A walker: in the air (FLYING) at its heading with its two flying sprites,
    // else lifted by its own height in pixels.
    sim::WalkPhase walk_phase = sim::WalkPhase::WALKING;
    std::int32_t heading = 0;
    std::array<std::int32_t, 2> walk_sprites{};
    std::int32_t walk_lift = 0;
    bool alternate = false;            // its other sprite instead
    std::int32_t alternate_sprite = 0;
    // A burrower: digging through its three sprites, else its resting one.
    bool digging = false;
    std::array<std::int32_t, 4> dig_sprites{};
    std::int32_t between_frames = 0;
    // Bait & Tackle's Sentry Gun standing: what it is doing, and whether a
    // burst is on (its gun's angle is the heading).
    sim::SentryMode sentry_mode = sim::SentryMode::GUARDING;
    bool sentry_firing = false;
    // Bait & Tackle's phone battery's last shock, from one place to the other,
    // while it shows.
    bool shocking = false;
    math::Fixed shock_from_x{};
    math::Fixed shock_from_y{};
    math::Fixed shock_to_x{};
    math::Fixed shock_to_y{};
    // Where a weapon called down on the cursor's target acts.
    math::Fixed target_x{};
    math::Fixed target_y{};
    BtShotScene bt{};
    std::uint32_t frame = 0;
    std::int32_t water_level = 0;
    std::int32_t frame_count = 0;      // the fuse blinks every 25
    bool fuse_labels = false;          // fewer than 3 of the tags left off (2 compact), and the precise readouts
    std::int32_t background = 0;
    std::int32_t border = 0;
    std::int32_t highlight = 0;
    // The OMG Strike's beam's, from its middle to its edges.
    std::int32_t beam_core = 0;
    std::int32_t beam_pale = 0;
    std::int32_t beam_edge = 0;
};

// What a projectile keeps between frames: its sprite's last phase (outside the
// stream).
struct ProjectileLook {
    std::int32_t phase = 0;
};

enum class ProjectileText : std::uint8_t {
    FUSE,
    DISTANCE,
};

class ProjectilePictures {
public:
    virtual ~ProjectilePictures() = default;
    [[nodiscard]] virtual std::expected<TextResult, TextImageError> render(ProjectileText text,
                                                                           const TextRequest& request) = 0;

protected:
    ProjectilePictures() = default;
    ProjectilePictures(const ProjectilePictures&) = default;
    ProjectilePictures(ProjectilePictures&&) = default;
    ProjectilePictures& operator=(const ProjectilePictures&) = default;
    ProjectilePictures& operator=(ProjectilePictures&&) = default;
};

enum class ProjectileDrawError : std::uint8_t {
    // A fuse-spun shot with no fuse: WA.exe's division faults.
    FUSE_DIVIDE_FAULT,
    TEXT_FONT_OUT_OF_TABLE,
    TEXT_NO_FONT,
};

// A shot's drawing.
[[nodiscard]] std::expected<void, ProjectileDrawError> draw_projectile(const ProjectileScene& shot,
                                                                       ProjectileLook& look,
                                                                       ProjectilePictures& pictures,
                                                                       renderer::DrawList& list);

// The fuse's text: whole seconds, rounded up, or seconds to two places with
// the precise readouts.
[[nodiscard]] std::string projectile_fuse_text(std::int32_t fuse_left_ms, bool precise);

struct ProjectilePointerScene {
    math::Fixed x{};
    math::Fixed y{};
    math::Fixed speed_x{};
    math::Fixed speed_y{};
    std::int32_t handle = 0;
    std::int32_t team = 0;            // none for 0
    std::int32_t team_marker = 0;     // the team's marker byte in its settings record
    math::Fixed map_left{};
    math::Fixed map_right{};
    math::Fixed map_top{};
    std::int32_t logic_version = 0;   // the distance's
    std::int32_t background = 0;
    std::int32_t border = 0;
};

// A projectile past the map's sides or above its top is pointed at from 48
// pixels in (its team's marker), its distance in tens of pixels 32 pixels back
// along its flight.
[[nodiscard]] std::expected<void, ProjectileDrawError> draw_projectile_pointer(const ProjectilePointerScene& shot,
                                                                               ProjectilePictures& pictures,
                                                                               renderer::DrawList& list);

}  // namespace wh::renderer::match_view
