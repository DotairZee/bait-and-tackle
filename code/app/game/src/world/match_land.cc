// SPDX-License-Identifier: GPL-3.0-or-later
#include <world/match_land.hh>

#include <resources/art_pictures.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/renderer/art/match_art.hh>
#include <wh/renderer/driver/display_driver.hh>
#include <wh/renderer/driver/sources.hh>
#include <wh/renderer/match_view/world/land_art.hh>
#include <wh/renderer/raster/image_view.hh>
#include <wh/sim/events/land_edit.hh>
#include <wh/sim/events/match_event.hh>
#include <wh/sim/state/match_state.hh>

#include <spdlog/spdlog.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace wh::game {

namespace {

namespace match_view = renderer::match_view;

// WA's restore queue holds this many changes; one more restores them all.
constexpr std::size_t MOST_WAITING = 256;

// A picture to land, and the point its middle lands on.
struct Landing {
    renderer::ImageView picture{};
    std::int32_t x = 0;
    std::int32_t y = 0;
};

// The Boomerang stuck in land: the first frame of its landed sprite, placed
// in the sprite as the sprite is centred on the point; none without the
// sprite (bt.dir lacks it).
std::optional<Landing> landed_boomerang(const renderer::MatchArt& art, const sim::LandImaged& landed) {
    constexpr auto LANDED = std::to_underlying(ids::BtSprite::BOOMERANG_LANDED);
    if (art.sprites->kind(LANDED) != renderer::SpriteKind::STATIC) {
        return std::nullopt;
    }

    const auto frame = art.sprites->static_frame(LANDED, 0);
    if (!frame) {
        return std::nullopt;
    }

    const std::int32_t left = landed.x - (frame->full_width / 2) + frame->left;
    const std::int32_t top = landed.y - (frame->full_height / 2) + frame->top;
    return Landing{
        .picture = frame->pixels, .x = left + (frame->pixels.width / 2), .y = top + (frame->pixels.height / 2)};
}

// The picture a girder (by its target picture's handle), an arrow (by its
// sector) or the Boomerang lands as; none past the art's.
std::optional<Landing> landed_picture(const renderer::MatchArt& art, const sim::LandImaged& landed) {
    if (landed.kind == sim::LandImageKind::BOOMERANG) {
        return landed_boomerang(art, landed);
    }

    const auto at_point = [&landed](std::optional<renderer::ImageView> picture) -> std::optional<Landing> {
        if (!picture) {
            return std::nullopt;
        }

        return Landing{.picture = *picture, .x = landed.x, .y = landed.y};
    };
    const auto index = static_cast<std::size_t>(landed.index);
    if (landed.kind == sim::LandImageKind::GIRDER) {
        return index < TARGET_PICTURE_COUNT
                   ? at_point(
                         art_picture(art, art_picture_id(ArtPicture::FIRST_TARGET, static_cast<std::uint32_t>(index))))
                   : std::nullopt;
    }

    if (index < art.aim_arrows.size()) {
        if (const auto& arrow = art.aim_arrows.at(index)) {
            return at_point(renderer::view_of(*arrow));
        }
    }

    return std::nullopt;
}

}  // namespace

MatchLand::MatchLand(const renderer::MatchArt& art, const sim::MatchState& match, renderer::DisplayDriver& driver)
    : art_(art)
    , driver_(driver)
    , land_(art.land, match) {
    warn_once(driver_.build_landscape(art.land.land.art.width, art.land.land.art.height));
    // The land view's first change is the whole land.
    restore(land_.take_changes());
}

void MatchLand::on_event(const sim::MatchEvent& event) {
    land_.on_event(event);
    if (const auto* landed = std::get_if<sim::LandImaged>(&event)) {
        land_picture(*landed);
    }
}

void MatchLand::land_picture(const sim::LandImaged& landed) {
    if (landed.index < 0) {
        return;
    }

    const auto landing = landed_picture(art_, landed);
    if (landing && !land_.land(landing->picture, landing->x, landing->y) && !std::exchange(warned_, true)) {
        spdlog::warn("a picture landed at {}, {} doesn't fit its rows: the land is left as it was", landed.x, landed.y);
    }
}

void MatchLand::after_step(const sim::MatchState& match) {
    land_.after_step(match);
    queue_changes();
    if (!match.terrain_undo.armed) {
        kept_.reset();
    }
}

void MatchLand::keep() { kept_ = land_.keep(); }

void MatchLand::put_back() {
    if (kept_) {
        land_.put_back(*kept_);
        queue_changes();
    } else {
        // The undo is armed again with the landscape as it is, for the next
        // reload.
        keep();
    }
}

void MatchLand::queue_changes() {
    for (const match_view::LandRect& change : land_.take_changes()) {
        if (waiting_.size() >= MOST_WAITING) {
            show_changes();
        }

        waiting_.push_back(change);
    }
}

void MatchLand::show_changes() { restore(std::exchange(waiting_, {})); }

void MatchLand::restore(std::span<const match_view::LandRect> changes) {
    for (const match_view::LandRect& change : changes) {
        warn_once(driver_.restore_landscape(
            {.left = change.left, .top = change.top, .right = change.right, .bottom = change.bottom}, land_.art()));
    }
}

void MatchLand::warn_once(const std::expected<void, renderer::RasterError>& done) {
    if (!done && !std::exchange(warned_, true)) {
        spdlog::warn("the display's landscape doesn't take the land (display error {})",
                     std::to_underlying(done.error()));
    }
}

}  // namespace wh::game
