// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/picture_enlarger.hh>

#include <wh/assets/pictures/palette_registry.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/renderer/raster/indexed_surface.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <vector>

namespace wh::game {

namespace {

// The colours are looked up by the top six bits of each of their parts.
constexpr std::uint32_t KEPT_BITS = 6;
constexpr std::uint32_t DROPPED_BITS = 8 - KEPT_BITS;
constexpr std::size_t LOOKED_UP = std::size_t{1} << (3 * KEPT_BITS);
// The weights of a pixel's four colours come to this.
constexpr std::int32_t WEIGHTS = PictureEnlarger::WHOLE * PictureEnlarger::WHOLE;

std::uint8_t weighed(std::int32_t sum) { return static_cast<std::uint8_t>((sum + (WEIGHTS / 2)) / WEIGHTS); }

}  // namespace

PictureEnlarger::PictureEnlarger(const assets::PaletteRegistry* bank) {
    if (bank != nullptr) {
        bank_ = *bank;
        known_.resize(LOOKED_UP);
    }
}

std::int32_t PictureEnlarger::side(std::int32_t pixels, std::int32_t sixteenths) { return pixels * sixteenths / WHOLE; }

std::vector<PictureEnlarger::Cover> PictureEnlarger::covers(std::int32_t pixels, std::int32_t sixteenths,
                                                            std::int32_t most) {
    std::vector<Cover> all;
    const std::int32_t count = std::min(side(pixels, sixteenths), most);
    all.reserve(static_cast<std::size_t>(std::max(count, 0)));
    // On a line where each of the picture's pixels is `sixteenths` long, each
    // pixel drawn is WHOLE long, so it covers two at the most.
    for (std::int32_t at = 0; at < count; ++at) {
        const std::int32_t start = at * WHOLE;
        const std::int32_t first = start / sixteenths;
        const std::int32_t share = std::min(((first + 1) * sixteenths) - start, WHOLE);
        all.push_back({.first = first, .second = share == WHOLE ? first : first + 1, .share = share});
    }

    return all;
}

void PictureEnlarger::draw(const renderer::IndexedSurface& from, std::int32_t width, std::int32_t height,
                           std::int32_t sixteenths, renderer::IndexedSurface& to) {
    const std::vector<Cover> across = covers(std::min(width, from.width()), sixteenths, to.width());
    const std::vector<Cover> down = covers(std::min(height, from.height()), sixteenths, to.height());
    for (std::size_t y = 0; y < down.size(); ++y) {
        const Cover& rows = down[y];
        const auto drawn = to.row(0, static_cast<std::int32_t>(y), static_cast<std::int32_t>(across.size()));
        for (std::size_t x = 0; x < across.size(); ++x) {
            const Cover& columns = across[x];
            drawn[x] = mixed({from.at(columns.first, rows.first), from.at(columns.second, rows.first),
                              from.at(columns.first, rows.second), from.at(columns.second, rows.second)},
                             {columns.share * rows.share, (WHOLE - columns.share) * rows.share,
                              columns.share * (WHOLE - rows.share), (WHOLE - columns.share) * (WHOLE - rows.share)});
        }
    }
}

std::uint8_t PictureEnlarger::mixed(const std::array<std::uint8_t, 4>& indices,
                                    const std::array<std::int32_t, 4>& weights) {
    if (std::ranges::all_of(indices, [&indices](std::uint8_t index) { return index == indices.front(); })) {
        return indices.front();
    }

    // A colour that isn't the bank's, as the see-through one, never mixes.
    if (!bank_ || !std::ranges::all_of(indices, [this](std::uint8_t index) { return bank_->in_use(index); })) {
        const auto most = std::ranges::max_element(weights);
        return indices.at(static_cast<std::size_t>(std::distance(weights.begin(), most)));
    }

    std::int32_t red = 0;
    std::int32_t green = 0;
    std::int32_t blue = 0;
    for (std::size_t at = 0; at < indices.size(); ++at) {
        const assets::Rgb colour = bank_->colour(indices.at(at));
        red += colour.red * weights.at(at);
        green += colour.green * weights.at(at);
        blue += colour.blue * weights.at(at);
    }

    return nearest({.red = weighed(red), .green = weighed(green), .blue = weighed(blue)});
}

std::uint8_t PictureEnlarger::nearest(assets::Rgb colour) {
    const std::size_t red = std::uint32_t{colour.red} >> DROPPED_BITS;
    const std::size_t green = std::uint32_t{colour.green} >> DROPPED_BITS;
    const std::size_t blue = std::uint32_t{colour.blue} >> DROPPED_BITS;
    std::optional<std::uint8_t>& known = known_.at((((red << KEPT_BITS) | green) << KEPT_BITS) | blue);
    if (known) {
        return *known;
    }

    // A bank whose colours mix has one to find.
    const std::optional<assets::NearestColour> found = bank_ ? bank_->find_nearest(colour) : std::nullopt;
    const std::uint8_t index = found ? found->index : std::uint8_t{0};
    known = index;
    return index;
}

}  // namespace wh::game
