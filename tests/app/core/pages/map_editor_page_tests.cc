// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/map_editor_page.hh>

#include <wh/assets/maps/map.hh>
#include <wh/assets/pictures/colour_cut.hh>
#include <wh/game/maps/map_edit.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/rmlui/page_values.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

using wh::app::change_map;
using wh::app::map_editor_values;
using wh::app::map_seed_typed;
using wh::app::map_step;
using wh::app::MapChange;
using wh::app::MapStep;
using wh::app::refused_map_change;
using wh::assets::MapHeader;
using wh::game::MapEdit;
using wh::match_setup::StepWay;
using wh::rmlui::PageValue;
using wh::rmlui::PageValues;

namespace {

constexpr std::uint32_t FOREST = 11;

MapEdit cavern_edit() {
    return MapEdit(MapHeader{.seed = 1,
                             .object_seed = 2,
                             .cavern = 1,
                             .variant = 2,
                             .no_indestructible_border = 0,
                             .objects_percent = 44,
                             .bridges_percent = 100,
                             .water_percent = 0,
                             .terrain_word = wh::assets::pack_terrain({.index = FOREST, .version = 0}),
                             .reserved = 0,
                             .spawn_quota = wh::assets::DEFAULT_SPAWN_QUOTA});
}

PageValue text(std::string_view value) { return std::string(value); }

// The cavern as a colour map of `colours` colours.
MapEdit colour_edit(std::uint16_t colours) {
    MapEdit edit = cavern_edit();
    wh::assets::MapPicture picture;
    picture.header = edit.map();
    picture.width = 640;
    picture.height = 32;
    picture.palette_count = colours;
    picture.pixels.assign(std::size_t{picture.width} * picture.height, 1);
    edit.load_png(picture);
    return edit;
}

}  // namespace

TEST_CASE("the Map editor shows the map's type, size, seed, theme, bridges, objects and border", "[app]") {
    CHECK(map_editor_values(cavern_edit()) == PageValues{{"type", text("Funnel")},
                                                         {"land_size", text("Classic")},
                                                         {"extent", text("1920 x 696")},
                                                         {"seed", text("1:2")},
                                                         {"seed_refused", PageValue{false}},
                                                         {"theme", text("Forest")},
                                                         {"bridges", text("100 %")},
                                                         {"objects", text("44 %")},
                                                         {"border", text("On")},
                                                         {"colour", PageValue{false}},
                                                         {"too_many_colours", PageValue{false}},
                                                         {"unplayable_size", PageValue{false}}});

    // A seeded map's border is the match's: the editor starts it with none.
    CHECK(map_editor_values(MapEdit(wh::game::seeded_map(0))).at("border") == text("Off"));
}

TEST_CASE("Auto's size says which it is and for how many teams, as the teams come and go", "[app]") {
    MapEdit edit = cavern_edit();
    // Classic, Small, Auto.
    edit.step_size(StepWay::DOWN);
    edit.step_size(StepWay::DOWN);
    CHECK(map_editor_values(edit).at("land_size") == text("Auto: Classic"));
    CHECK(edit.fit({.teams = 6, .worms = 48}));
    CHECK(map_editor_values(edit).at("land_size") == text("Auto: Huge, 6 teams"));
    CHECK(map_editor_values(edit).at("extent") == text("3840 x 1392"));
    CHECK(edit.fit({.teams = 1, .worms = 1}));
    CHECK(map_editor_values(edit).at("land_size") == text("Auto: Classic, 1 team"));
}

TEST_CASE("the Map editor's actions name the change they ask for", "[app]") {
    CHECK(map_step("mapedit:use") == MapStep{});
    CHECK(map_step("mapedit:generate") == MapStep{.change = MapChange::GENERATE, .way = StepWay::UP});
    CHECK(map_step("mapedit:new-objects") == MapStep{.change = MapChange::NEW_OBJECTS, .way = StepWay::UP});
    CHECK(map_step("mapedit:type:down") == MapStep{.change = MapChange::TYPE, .way = StepWay::DOWN});
    CHECK(map_step("mapedit:size:up") == MapStep{.change = MapChange::SIZE, .way = StepWay::UP});
    CHECK(map_step("mapedit:theme:up") == MapStep{.change = MapChange::THEME, .way = StepWay::UP});
    CHECK(map_step("mapedit:bridges:down") == MapStep{.change = MapChange::BRIDGES, .way = StepWay::DOWN});
    CHECK(map_step("mapedit:objects:up") == MapStep{.change = MapChange::OBJECTS, .way = StepWay::UP});
    CHECK(map_step("mapedit:border:down") == MapStep{.change = MapChange::BORDER, .way = StepWay::DOWN});

    const std::string_view other =
        GENERATE(as<std::string_view>{}, "", "map:new", "mapedit:", "mapedit:type:", "mapedit:type:left",
                 "mapedit:water:up", "mapedit:usee", "editor:save");
    CAPTURE(other);
    CHECK(map_step(other) == std::nullopt);
}

TEST_CASE("the seed typed is the action's rest, whatever it holds", "[app]") {
    CHECK(map_seed_typed("mapedit:seed:42:7") == "42:7");
    CHECK(map_seed_typed("mapedit:seed:") == "");
    CHECK(map_seed_typed("mapedit:use") == std::nullopt);
}

TEST_CASE("the Map editor's steppers change the map, but a new map waits for the app's seeds", "[app]") {
    const MapEdit before = cavern_edit();

    MapEdit theme = before;
    CHECK(change_map(theme, MapStep{.change = MapChange::THEME, .way = StepWay::UP}));
    CHECK(map_editor_values(theme).at("theme") != map_editor_values(before).at("theme"));

    MapEdit bridges = before;
    CHECK(change_map(bridges, MapStep{.change = MapChange::BRIDGES, .way = StepWay::UP}));
    CHECK(map_editor_values(bridges).at("bridges") == text("0 %"));

    MapEdit objects = before;
    CHECK(change_map(objects, MapStep{.change = MapChange::OBJECTS, .way = StepWay::DOWN}));
    CHECK(map_editor_values(objects).at("objects") == text("33 %"));

    // A percent between frames shows as it is, until it's stepped.
    MapHeader between = before.map();
    between.objects_percent = 30;
    MapEdit stepped{wh::game::MatchMapSource(between)};
    CHECK(map_editor_values(stepped).at("objects") == text("30 %"));
    CHECK(change_map(stepped, MapStep{.change = MapChange::OBJECTS, .way = StepWay::UP}));
    CHECK(map_editor_values(stepped).at("objects") == text("44 %"));

    MapEdit border = before;
    CHECK(change_map(border, MapStep{.change = MapChange::BORDER, .way = StepWay::DOWN}));
    CHECK(map_editor_values(border).at("border") == text("Off"));

    MapEdit type = before;
    CHECK(change_map(type, MapStep{.change = MapChange::TYPE, .way = StepWay::UP}));
    CHECK(map_editor_values(type).at("type") == text("Open cavern"));

    MapEdit size = before;
    CHECK(change_map(size, MapStep{.change = MapChange::SIZE, .way = StepWay::UP}));
    CHECK(map_editor_values(size).at("land_size") == text("Large"));
    CHECK(size.map().seed == before.map().seed);

    MapEdit reseeded = before;
    CHECK(change_map(reseeded, MapStep{.change = MapChange::NEW_OBJECTS, .way = StepWay::UP}));
    CHECK(reseeded.map().object_seed != before.map().object_seed);
    CHECK(reseeded.map().seed == before.map().seed);

    const MapChange waits = GENERATE(MapChange::GENERATE, MapChange::USE);
    CAPTURE(waits);
    MapEdit same = before;
    CHECK_FALSE(change_map(same, MapStep{.change = waits, .way = StepWay::UP}));
    CHECK(same == before);
}

TEST_CASE("a colour map is a picture, its type, size and sliders are off, and at a size no match plays it isn't used",
          "[app]") {
    const MapEdit colour = colour_edit(2);
    const PageValues values = map_editor_values(colour);
    CHECK(values.at("type") == text("Picture"));
    CHECK(values.at("land_size") == text("Its own"));
    CHECK(values.at("extent") == text("640 x 32"));
    CHECK(values.at("colour") == PageValue{true});
    CHECK(values.at("too_many_colours") == PageValue{false});
    CHECK(values.at("unplayable_size") == PageValue{false});

    const auto refused = [](const MapEdit& edit, MapChange change) {
        return refused_map_change(edit, MapStep{.change = change, .way = StepWay::UP});
    };
    for (const MapChange off : {MapChange::TYPE, MapChange::SIZE, MapChange::BRIDGES, MapChange::OBJECTS}) {
        CHECK(refused(colour, off));
        CHECK_FALSE(refused(cavern_edit(), off));
    }
    for (const MapChange on :
         {MapChange::NEW_OBJECTS, MapChange::GENERATE, MapChange::THEME, MapChange::BORDER, MapChange::USE}) {
        CHECK_FALSE(refused(colour, on));
    }

    const MapEdit many = colour_edit(static_cast<std::uint16_t>(wh::assets::MOST_MAP_COLOURS + 1));
    CHECK(map_editor_values(many).at("too_many_colours") == PageValue{true});
    CHECK_FALSE(refused(many, MapChange::USE));

    MapEdit small = cavern_edit();
    wh::assets::PalettedPicture picture{.width = 16, .height = 8, .palette = {}, .palette_count = 2, .pixels = {}};
    picture.pixels.assign(std::size_t{16} * 8, 1);
    small.load_picture(picture);
    CHECK(map_editor_values(small).at("too_many_colours") == PageValue{false});
    CHECK(map_editor_values(small).at("unplayable_size") == PageValue{true});
    CHECK(refused(small, MapChange::USE));
    CHECK_FALSE(refused(cavern_edit(), MapChange::USE));
}
