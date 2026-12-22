// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/renderer/art/team_colours.hh>

#include <wh/assets/text/font.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/renderer/art/held_poses.hh>

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace wh::renderer {

namespace {

constexpr std::size_t FIRST_TEAM_ENTRY = 1;
constexpr std::size_t CHANNELS = 3;
constexpr auto SIX = static_cast<std::int64_t>(ids::WA_TEAM_COLOURS);

using Channels = std::array<std::int64_t, CHANNELS>;
using SixPixels = std::array<std::uint8_t, ids::WA_TEAM_COLOURS>;

Channels channels(assets::Rgb colour) { return {colour.red, colour.green, colour.blue}; }

Channels bank_channels(const assets::PaletteRegistry& bank, std::int32_t index) {
    return channels(bank.colour(static_cast<std::uint8_t>(index)));
}

std::size_t added_entry(std::size_t added) { return WA_UI_PALETTE_SIZE + added; }

// The frames of a family in one of the added colours; none when the six are
// not alike.
std::optional<PoseFrames> team_frames(std::span<const PoseFrames> six, const UiPalette& ui, std::size_t entry,
                                      const assets::PaletteRegistry& bank) {
    const auto pixels_of = [](const PoseFrames& pose) {
        return static_cast<std::size_t>(pose.width) * static_cast<std::size_t>(pose.height);
    };
    const bool alike = std::ranges::all_of(six, [&](const PoseFrames& pose) {
        return pose.width == six.front().width && pose.height == six.front().height &&
               pose.frames.size() == six.front().frames.size();
    });
    if (!alike) {
        return std::nullopt;
    }

    PoseFrames made = six.front();
    for (std::size_t frame = 0; frame < made.frames.size(); ++frame) {
        for (std::size_t pixel = 0; pixel < pixels_of(made); ++pixel) {
            SixPixels across{};
            std::ranges::transform(six, across.begin(),
                                   [&](const PoseFrames& pose) { return pose.frames[frame][pixel]; });
            made.frames[frame][pixel] = team_pixel(across, ui, entry, bank);
        }
    }

    return made;
}

// A style's font in one of the added colours; none when one of the six is
// missing or they are not alike.
std::optional<assets::Font> team_font(const FontTable& fonts, std::size_t style, const UiPalette& ui, std::size_t entry,
                                      const assets::PaletteRegistry& bank) {
    // Each style's first eight fonts are the six teams', grey's and white's.
    constexpr std::size_t STYLE_FONTS = 8;
    std::vector<const assets::Font*> six;
    for (std::size_t colour = 0; colour < ids::WA_TEAM_COLOURS; ++colour) {
        const std::optional<assets::Font>& font = fonts.at((style * STYLE_FONTS) + colour);
        if (!font || (!six.empty() && font->glyphs().size() != six.front()->glyphs().size())) {
            return std::nullopt;
        }

        six.push_back(&*font);
    }

    std::vector<std::vector<std::uint8_t>> painted;
    for (std::size_t glyph = 0; glyph < six.front()->glyphs().size(); ++glyph) {
        std::vector<assets::GlyphImage> images;
        std::ranges::transform(six, std::back_inserter(images),
                               [glyph](const assets::Font* font) { return font->glyph_image(glyph); });
        std::vector<std::uint8_t>& pixels = painted.emplace_back(images.front().pixels);
        if (std::ranges::any_of(
                images, [&](const assets::GlyphImage& image) { return image.pixels.size() != pixels.size(); })) {
            return std::nullopt;
        }

        for (std::size_t pixel = 0; pixel < pixels.size(); ++pixel) {
            SixPixels across{};
            std::ranges::transform(images, across.begin(),
                                   [pixel](const assets::GlyphImage& image) { return image.pixels[pixel]; });
            pixels[pixel] = team_pixel(across, ui, entry, bank);
        }
    }

    return assets::repainted(*six.front(), std::move(painted));
}

}  // namespace

void add_team_colours(UiPalette& ui, assets::PaletteRegistry& bank) {
    for (std::size_t added = 0; added < ids::ADDED_TEAM_COLOURS; ++added) {
        const assets::Rgb colour = ADDED_TEAM_RGB.at(added);
        const auto own = bank.find_or_add(colour);
        ui.at(added_entry(added)) = own ? *own : bank.find_nearest(colour).value_or(assets::NearestColour{}).index;
    }
}

// The least squares fit of six colours to a fixed colour and a share of the
// team's: the share is the colours' spread along the teams' over the teams'
// own, and the fixed colour is what the means leave.
std::uint8_t team_pixel(std::span<const std::uint8_t, ids::WA_TEAM_COLOURS> six, const UiPalette& ui, std::size_t entry,
                        const assets::PaletteRegistry& bank) {
    if (std::ranges::all_of(six, [&](std::uint8_t pixel) { return pixel == six.front(); })) {
        return six.front();
    }

    Channels pixel_sum{};
    Channels team_sum{};
    std::int64_t together = 0;
    std::int64_t spread = 0;
    for (std::size_t team = 0; team < six.size(); ++team) {
        const Channels pixel = bank_channels(bank, six[team]);
        const Channels colour = bank_channels(bank, ui.at(FIRST_TEAM_ENTRY + team));
        for (std::size_t channel = 0; channel < CHANNELS; ++channel) {
            pixel_sum.at(channel) += pixel.at(channel);
            team_sum.at(channel) += colour.at(channel);
            together += SIX * pixel.at(channel) * colour.at(channel);
            spread += SIX * colour.at(channel) * colour.at(channel);
        }
    }

    for (std::size_t channel = 0; channel < CHANNELS; ++channel) {
        together -= pixel_sum.at(channel) * team_sum.at(channel);
        spread -= team_sum.at(channel) * team_sum.at(channel);
    }

    if (spread == 0) {
        return six.front();
    }

    const Channels wanted = bank_channels(bank, ui.at(entry));
    std::array<std::uint8_t, CHANNELS> mixed{};
    for (std::size_t channel = 0; channel < CHANNELS; ++channel) {
        constexpr std::int64_t MOST = 255;
        const std::int64_t share = together * ((SIX * wanted.at(channel)) - team_sum.at(channel)) / spread;
        mixed.at(channel) =
            static_cast<std::uint8_t>(std::clamp((pixel_sum.at(channel) + share) / SIX, std::int64_t{0}, MOST));
    }

    const auto nearest = bank.find_nearest({.red = mixed[0], .green = mixed[1], .blue = mixed[2]});
    return nearest ? nearest->index : six.front();
}

std::expected<void, SpriteLoadFailure> add_team_sprites(SpriteSet& sprites, const UiPalette& ui,
                                                        assets::PaletteRegistry& bank) {
    for (std::size_t family = 0; family < ids::TEAM_SPRITES.size(); ++family) {
        const std::uint32_t first = std::to_underlying(ids::TEAM_SPRITES.at(family));
        std::vector<PoseFrames> six;
        for (std::uint32_t colour = 0; colour < ids::WA_TEAM_COLOURS; ++colour) {
            if (const StaticSprite* const sprite = sprites.find_static(first + colour)) {
                six.push_back(pose_frames(*sprite));
            }
        }

        if (six.size() != ids::WA_TEAM_COLOURS) {
            continue;
        }

        for (std::size_t added = 0; added < ids::ADDED_TEAM_COLOURS; ++added) {
            const auto frames = team_frames(six, ui, added_entry(added), bank);
            if (!frames) {
                break;
            }

            const std::uint16_t id = ids::added_team_sprite(family, added);
            auto sprite = pose_sprite(*frames, *sprites.find_static(first), bank);
            if (!sprite) {
                return std::unexpected(SpriteLoadFailure{.id = id, .error = sprite.error()});
            }

            if (const auto registered = sprites.add_static(id, std::move(*sprite)); !registered) {
                return std::unexpected(SpriteLoadFailure{.id = id, .error = registered.error()});
            }
        }
    }

    return {};
}

void add_team_fonts(FontTable& fonts, const UiPalette& ui, const assets::PaletteRegistry& bank) {
    for (std::size_t style = 0; style < TEAM_FONT_STYLES; ++style) {
        for (std::size_t added = 0; added < ids::ADDED_TEAM_COLOURS; ++added) {
            fonts.at(static_cast<std::size_t>(added_team_font(style, added)) - 1) =
                team_font(fonts, style, ui, added_entry(added), bank);
        }
    }
}

}  // namespace wh::renderer
