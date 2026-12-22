// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/game/maps/landscape.hh>

#include <wh/assets/landgen/land_builder.hh>
#include <wh/assets/landgen/landscape.hh>
#include <wh/assets/maps/map.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/match_setup/game_data_loader.hh>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace wh::game {

namespace {

constexpr std::int32_t OUTLINES = 4;
constexpr char SEED_SEPARATOR = ':';
constexpr std::string_view SPACES = " \t";

// Auto's sizes, the smallest first.
constexpr std::array<LandscapeSize, 4> AUTO_SIZES{LandscapeSize::CLASSIC, LandscapeSize::LARGE,
                                                  LandscapeSize::VERY_LARGE, LandscapeSize::GIANT};

// The ground of each shape at Auto's sizes, in pixels across: the length
// worms can stand on, with room over their heads and no slope they slide off.
// The mean over eight seeds and themes of what the generator made, at 60
// percent objects and bridges.
constexpr std::array<std::array<std::int32_t, AUTO_SIZES.size()>, assets::LANDSCAPE_SHAPES> GROUND{{
    {2'240, 6'900, 10'970, 19'480},  // SINGLE_ISLAND
    {2'760, 6'070, 10'190, 15'750},  // TWO_ISLANDS
    {1'900, 4'630, 6'940, 10'970},  // LOW_ISLAND
    {2'500, 6'020, 9'680, 17'370},  // VALLEY
    {2'760, 5'390, 9'580, 15'300},  // CAVE
    {3'910, 7'610, 11'620, 19'160},  // TUNNELS
    {3'310, 5'950, 10'350, 16'470},  // FUNNEL
    {2'350, 4'660, 6'650, 10'040},  // OPEN_CAVERN
    {3'200, 6'870, 11'430, 21'620},  // MANY_ISLANDS
    {2'720, 6'000, 10'940, 23'120},  // SKY_ISLANDS
    {3'680, 7'370, 12'000, 16'780},  // FORTS
    {1'690, 3'660, 6'400, 11'650},  // TOWERS
    {1'610, 4'140, 10'510, 13'570},  // FLAT
}};

// The ground Auto finds for each worm, and for each team besides: two teams
// of four have 190 pixels a worm, and ten teams of eight 160.
constexpr std::size_t GROUND_A_WORM = 130;
constexpr std::size_t GROUND_A_TEAM = 240;
// The places Auto leaves for the mines and barrels a scheme puts on the map.
constexpr std::size_t PLACES_FOR_OBJECTS = 8;

// Whether WA.exe's own generator makes a land of this shape and size.
bool original(assets::LandscapeShape shape, LandscapeSize size) {
    return size == LandscapeSize::CLASSIC && shape <= assets::LandscapeShape::OPEN_CAVERN;
}

// The places the match finds at least.
std::uint16_t worm_places(assets::LandscapeShape shape, LandscapeSize size) {
    return original(shape, size) ? assets::DEFAULT_SPAWN_QUOTA : landscape_extent(size).worm_places;
}

std::optional<std::uint32_t> read_seed(std::string_view text) {
    std::uint32_t seed = 0;
    const auto [stopped, error] = std::from_chars(text.data(), text.data() + text.size(), seed);
    return error == std::errc() && stopped == text.data() + text.size() ? std::optional(seed) : std::nullopt;
}

}  // namespace

LandscapeSize fitting_size(assets::LandscapeShape shape, MatchCrowd crowd) {
    const std::size_t wanted = crowd.worms * GROUND_A_WORM + crowd.teams * GROUND_A_TEAM;
    const auto& ground = GROUND.at(static_cast<std::size_t>(shape));
    for (std::size_t step = 0; step < AUTO_SIZES.size(); ++step) {
        const LandscapeSize size = AUTO_SIZES.at(step);
        if (std::cmp_greater_equal(ground.at(step), wanted) &&
            crowd.worms + PLACES_FOR_OBJECTS <= worm_places(shape, size)) {
            return size;
        }
    }

    return LandscapeSize::GIANT;
}

LandscapeExtent landscape_extent(LandscapeSize size) {
    switch (size) {
    case LandscapeSize::SMALL:
        return {.width = 1280, .height = 464, .worm_places = assets::DEFAULT_SPAWN_QUOTA};
    case LandscapeSize::LARGE:
        return {.width = 2880, .height = 1040, .worm_places = 48};
    case LandscapeSize::VERY_LARGE:
        return {.width = 3840, .height = 1392, .worm_places = 72};
    case LandscapeSize::GIANT:
        return {.width = 5120, .height = 1856, .worm_places = 96};
    case LandscapeSize::WIDE:
        return {.width = 3840, .height = 696, .worm_places = 48};
    case LandscapeSize::TALL:
        return {.width = 1440, .height = 1600, .worm_places = 48};
    case LandscapeSize::AUTO:
    case LandscapeSize::CLASSIC:
        break;
    }

    return {.width = assets::RANDOM_TERRAIN_WIDTH, .height = assets::RANDOM_TERRAIN_HEIGHT, .worm_places = 26};
}

LandscapeType header_type(const assets::MapHeader& header) {
    return static_cast<LandscapeType>((header.cavern != 0 ? OUTLINES : 0) +
                                      std::clamp(header.variant, 0, OUTLINES - 1));
}

Landscape new_landscape(const assets::MapHeader& header, MatchCrowd crowd) {
    Landscape landscape{
        .header = header, .type = header_type(header), .size = LandscapeSize::AUTO, .fitted = LandscapeSize::CLASSIC};
    fit_landscape(landscape, crowd);
    return landscape;
}

bool fit_landscape(Landscape& landscape, MatchCrowd crowd) {
    const LandscapeSize fitted =
        landscape.size == LandscapeSize::AUTO ? fitting_size(landscape_shape(landscape), crowd) : landscape.size;
    return std::exchange(landscape.fitted, fitted) != fitted;
}

assets::LandscapeShape landscape_shape(const Landscape& landscape) {
    if (landscape.type != LandscapeType::RANDOM) {
        return static_cast<assets::LandscapeShape>(landscape.type);
    }

    return static_cast<assets::LandscapeShape>(assets::roll_seed(landscape.header.seed) %
                                               std::uint32_t{assets::LANDSCAPE_SHAPES});
}

bool original_landscape(const Landscape& landscape) { return original(landscape_shape(landscape), landscape.fitted); }

assets::MapHeader landscape_header(const Landscape& landscape) {
    const assets::LandscapeShape shape = landscape_shape(landscape);
    assets::MapHeader header = landscape.header;
    header.cavern = assets::cavern_shape(shape) ? 1 : 0;
    header.variant = shape <= assets::LandscapeShape::OPEN_CAVERN ? static_cast<std::int32_t>(shape) % OUTLINES : 0;
    header.spawn_quota = worm_places(shape, landscape.fitted);
    return header;
}

std::expected<std::vector<std::uint8_t>, std::string> landscape_thm(const Landscape& landscape,
                                                                    const std::filesystem::path& game_folder) {
    const assets::MapHeader header = landscape_header(landscape);
    if (original_landscape(landscape)) {
        return assets::write_generated_thm(header);
    }

    // The theme a generated map is built with, objects and all; the match
    // takes the picture's from the colour maps' own copy of it.
    const auto path = assets::land_level_archive_path(assets::ThmType::GENERATED, header.terrain().index);
    const auto level = path ? match_setup::open_archive(filesystem::GameFolder(game_folder), *path) : std::nullopt;
    if (!level) {
        return std::unexpected(std::string("the map's theme isn't in the game's folder"));
    }

    const LandscapeExtent extent = landscape_extent(landscape.fitted);
    auto picture = assets::draw_landscape(assets::LandscapeRequest{.shape = landscape_shape(landscape),
                                                                   .width = extent.width,
                                                                   .height = extent.height,
                                                                   .seed = header.seed,
                                                                   .object_seed = header.object_seed,
                                                                   .objects_percent = header.objects_percent,
                                                                   .bridges_percent = header.bridges_percent},
                                          *level);
    if (!picture) {
        return std::unexpected(std::format("the map can't be drawn: {}", picture.error().detail));
    }

    picture->header = header;
    return assets::write_png_thm(*picture).value();
}

std::string seed_text(const assets::MapHeader& header) {
    return header.object_seed == assets::roll_seed(header.seed)
               ? std::format("{}", header.seed)
               : std::format("{}{}{}", header.seed, SEED_SEPARATOR, header.object_seed);
}

std::optional<LandscapeSeeds> read_seed_text(std::string_view text) {
    const std::size_t from = std::min(text.find_first_not_of(SPACES), text.size());
    const std::string_view typed = text.substr(from, text.find_last_not_of(SPACES) + 1 - from);
    const std::size_t colon = typed.find(SEED_SEPARATOR);
    const auto seed = read_seed(typed.substr(0, colon));
    if (!seed) {
        return std::nullopt;
    }

    if (colon == std::string_view::npos) {
        return LandscapeSeeds{.seed = *seed, .object_seed = assets::roll_seed(*seed)};
    }

    const auto object_seed = read_seed(typed.substr(colon + 1));
    return object_seed ? std::optional(LandscapeSeeds{.seed = *seed, .object_seed = *object_seed}) : std::nullopt;
}

}  // namespace wh::game
