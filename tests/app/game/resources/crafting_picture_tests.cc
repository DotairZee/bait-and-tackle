// SPDX-License-Identifier: GPL-3.0-or-later
// The weapon panel's crafting tab as a match's panel shows it: what its scene
// holds, and when its picture is drawn anew.
#include <resources/crafting_picture.hh>
#include <resources/match_resources.hh>
#include <resources/panel_picture.hh>

#include <wh/assets/text/language.hh>
#include <wh/controls/focus/focus_stack.hh>
#include <wh/controls/panel/crafting_tab.hh>
#include <wh/controls/panel/panel_cell.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/renderer/match_view/hud/crafting_panel_picture.hh>
#include <wh/renderer/match_view/text/text_image.hh>
#include <wh/renderer/raster/indexed_surface.hh>
#include <wh/sim/crafting/recipes.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/settings.hh>

#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

using wh::controls::CraftingTab;
using wh::controls::PanelTab;
using wh::ids::Weapon;
using wh::renderer::match_view::CraftingCell;
using wh::renderer::match_view::CraftingPanelScene;
using wh::sim::PartSupply;

namespace {

constexpr std::int32_t SCREEN_WIDTH = 640;

// The synthetic match with crafting on, and its first player's panel open at
// the crafting tab.
struct Benched {
    explicit Benched(PartSupply parts)
        : match({.bt = {.on = true, .crafting = {.on = true, .starting_parts = parts}}})
        , resources(wh::game::MatchResources::load(match.folder(), wh::assets::BASE_LANGUAGE,
                                                   std::vector(match.land_dat), match.built->settings, SCREEN_WIDTH)
                        .value())
        , names(std::from_range, resources->language().weapon_names()) {
        player = match.built->settings.roster.at(0).player;
        panel.start(state(), player, false, resources->panel_line_height());
        panel.set_team(state(), 1);
        panel.open_panel(pointer);
        update();
        press({.crafting = true});
    }

    [[nodiscard]] wh::sim::MatchState& state() { return match.built->state; }

    [[nodiscard]] wh::sim::CraftingBench& bench() { return state().bt.crafting.benches.at(0); }

    void update() { panel.update(state(), player, false, wh::math::Fixed::ONE_RAW); }

    void press(const wh::controls::PanelPresses& presses) {
        static_cast<void>(panel.press(state(), presses, false));
        update();
    }

    void choose(Weapon base, std::int32_t in_family = 0) {
        const auto& bases = panel.crafting_tab().bases();
        const auto at = static_cast<std::int32_t>(std::ranges::find(bases, base) - bases.begin());
        panel.point_at({.column = at % CraftingTab::COLUMNS, .row = at / CraftingTab::COLUMNS});
        press({.pick = true});
        panel.point_at({.column = in_family, .row = CraftingTab::FAMILY_ROW});
        press({.pick = true});
    }

    [[nodiscard]] CraftingPanelScene scene() {
        constexpr std::array<std::int32_t, 1> COLOURS{3};
        return wh::game::crafting_scene(state(), panel, names, resources->panel_line_height(), COLOURS);
    }

    wh::testing::SyntheticMatch match;
    std::unique_ptr<wh::game::MatchResources> resources;
    std::vector<std::string_view> names;
    std::int32_t player = 0;
    wh::controls::WeaponPanel panel;
    wh::controls::FocusStack pointer;
};

const CraftingCell& cell_of(const std::vector<CraftingCell>& cells, Weapon kind) {
    return *std::ranges::find(cells, kind, &CraftingCell::kind);
}

}  // namespace

TEST_CASE("the panel's tabs are named, the shown one marked", "[game][crafting]") {
    const wh::game::PanelPages pages = wh::game::panel_pages(PanelTab::CRAFTING);
    CHECK(pages.at(0).name == "Weapons");
    CHECK_FALSE(pages.at(0).shown);
    CHECK(pages.at(1).name == "Crafting");
    CHECK(pages.at(1).shown);
    CHECK(pages.at(1).tab.left == pages.at(0).tab.left + pages.at(0).tab.width);
}

TEST_CASE("the crafting tab shows the parts, the chosen weapon and what each button does", "[game][crafting]") {
    Benched bench(PartSupply::LOTS);
    REQUIRE(bench.panel.tab() == PanelTab::CRAFTING);
    bench.choose(Weapon::SHOTGUN, 1);
    const CraftingPanelScene scene = bench.scene();
    REQUIRE(scene.parts.size() == wh::sim::CRAFTING_PARTS);
    CHECK(scene.parts.front().held.count == wh::sim::starting_parts(PartSupply::LOTS).front());
    CHECK(scene.weapons.size() == bench.panel.crafting_tab().bases().size());
    CHECK(cell_of(scene.weapons, Weapon::SHOTGUN).chosen);
    CHECK_FALSE(cell_of(scene.weapons, Weapon::BAZOOKA).chosen);
    REQUIRE(scene.family.size() == 3);
    CHECK(scene.family.at(1).chosen);
    CHECK(scene.chosen.text == "Triple Barrel Shotgun");
    CHECK(scene.chosen.end.empty());
    CHECK_FALSE(scene.about.empty());
    CHECK(scene.status.text == "The bench makes or dismantles one thing a turn.");

    REQUIRE(scene.buttons.size() == 2);
    const auto& craft = scene.buttons.front();
    CHECK(craft.label == "Craft");
    CHECK_FALSE(craft.off);
    CHECK(craft.note.empty());
    REQUIRE(craft.parts.size() == 2);
    CHECK_FALSE(craft.parts.front().too_few);
    // Its rarest part is lost.
    const auto& dismantle = scene.buttons.back();
    CHECK(dismantle.label == "Dismantle");
    CHECK(dismantle.off);
    CHECK(dismantle.note == "You have none");
    CHECK(dismantle.parts.size() == 1);
}

TEST_CASE("the crafting tab shows what the bench can't make, and why", "[game][crafting]") {
    Benched bench(PartSupply::NONE);
    auto& counts = bench.state().data.teams.inventories.at(0).counts;
    counts.fill(0);
    counts.at(wh::ids::weapon_index(Weapon::GRENADE)) = 2;
    bench.choose(Weapon::SHOTGUN, 1);
    const CraftingPanelScene scene = bench.scene();
    CHECK(scene.buttons.front().off);
    CHECK(scene.buttons.front().note == "Not enough parts");
    CHECK(scene.buttons.front().parts.front().too_few);
    CHECK(cell_of(scene.weapons, Weapon::SHOTGUN).off);
    // One to dismantle.
    CHECK_FALSE(cell_of(scene.weapons, Weapon::GRENADE).off);
    // One crafted after it to dismantle lights the weapon too.
    bench.state().bt.inventories[0].counts[wh::ids::bt_weapon_index(Weapon::LASER_SHOTGUN)] = 1;
    CHECK_FALSE(cell_of(bench.scene().weapons, Weapon::SHOTGUN).off);
}

TEST_CASE("the crafting tab names what is under the cursor, and how many there are", "[game][crafting]") {
    Benched bench(PartSupply::SOME);
    bench.state().data.teams.inventories.at(0).counts.at(wh::ids::weapon_index(Weapon::BAZOOKA)) = 3;
    bench.panel.point_at({.column = 0, .row = 0});
    CraftingPanelScene scene = bench.scene();
    CHECK(scene.named.text == bench.names.at(wh::ids::weapon_index(Weapon::BAZOOKA)));
    CHECK(scene.named.end == "x3");
    CHECK(cell_of(scene.weapons, Weapon::BAZOOKA).hovered);
    bench.panel.point_at({.column = 1, .row = CraftingTab::FAMILY_ROW});
    CHECK(bench.scene().named.text == "Bazooka Pie");
    bench.panel.point_at({.column = CraftingTab::TABS, .row = CraftingTab::TAB_ROW});
    scene = bench.scene();
    CHECK(scene.named.text == "Scrap");
    CHECK(scene.named.end == "x" + std::to_string(scene.parts.front().held.count));
    CHECK(scene.hovered_page == -1);
    bench.panel.point_at({.column = 0, .row = CraftingTab::TAB_ROW});
    scene = bench.scene();
    CHECK(scene.hovered_page == 0);
    CHECK(scene.named.text.empty());
    bench.panel.point_at({.column = 1, .row = CraftingTab::BUTTON_ROW});
    CHECK(bench.scene().buttons.back().hovered);
}

TEST_CASE("the crafting tab shows what is on the bench, and takes nothing while an order waits", "[game][crafting]") {
    Benched bench(PartSupply::LOTS);
    bench.panel.set_order_waits(true);
    CraftingPanelScene scene = bench.scene();
    CHECK(scene.buttons.front().off);
    CHECK(std::ranges::all_of(scene.weapons, &CraftingCell::off));
    bench.panel.set_order_waits(false);
    bench.bench().making = Weapon::BAZOOKA_PIE;
    bench.bench().used = 1;
    scene = bench.scene();
    CHECK(cell_of(scene.weapons, Weapon::BAZOOKA).making);
    CHECK(cell_of(scene.family, Weapon::BAZOOKA_PIE).making);
    CHECK_FALSE(cell_of(scene.family, Weapon::BAZOOKA).making);
    CHECK(scene.status.text == "Making: Bazooka Pie. You have it when your next turn starts.");
}

TEST_CASE("a player without a team sees the tabs and nothing on the crafting one", "[game][crafting]") {
    Benched bench(PartSupply::LOTS);
    bench.panel.rebuild(bench.state(), wh::sim::SPECTATOR_PLAYER, false);
    const CraftingPanelScene scene = bench.scene();
    CHECK(scene.pages.size() == 2);
    CHECK(scene.weapons.empty());
    CHECK(scene.parts.empty());
    CHECK(scene.buttons.empty());
}

namespace {

// Text drawn as nothing, each string kept.
class KeptText final : public wh::renderer::match_view::TextDriver {
public:
    std::optional<Drawn> draw_string(std::int32_t /*font*/, wh::renderer::IndexedSurface& /*surface*/,
                                     std::int32_t /*x*/, std::int32_t /*y*/, std::string_view text) override {
        drawn.emplace_back(text);
        return Drawn{.stopped_at = static_cast<std::int32_t>(text.size()), .width = 0, .height = 0};
    }

    std::optional<std::int32_t> char_advance(std::int32_t /*font*/, std::uint8_t /*character*/) override { return 1; }

    std::vector<std::string> drawn;
};

}  // namespace

TEST_CASE("the panel's picture is the tab shown, drawn anew only when something on it is another", "[game][crafting]") {
    Benched bench(PartSupply::LOTS);
    wh::game::PanelPicture picture({.ui = bench.resources->art().ui,
                                    .sprites = &bench.resources->art().banks.sprites,
                                    .art = &bench.resources->art().panel,
                                    .util_label = "Util",
                                    .weapon_names = bench.names,
                                    .line_height = bench.resources->panel_line_height()});
    KeptText text;
    const auto drawn = [&] {
        text.drawn.clear();
        static_cast<void>(picture.follow(bench.state(), bench.panel, bench.pointer, text));
        return text.drawn;
    };
    CHECK(std::ranges::contains(drawn(), "Dismantle"));
    CHECK(drawn().empty());
    ++bench.bench().parts.front();
    CHECK(std::ranges::contains(drawn(), std::to_string(bench.bench().parts.front())));
    CHECK(drawn().empty());

    // The other tab, and back.
    bench.press({.crafting = true});
    REQUIRE(bench.panel.tab() == PanelTab::WEAPONS);
    const std::vector<std::string> weapons = drawn();
    CHECK(std::ranges::contains(weapons, "Crafting"));
    CHECK_FALSE(std::ranges::contains(weapons, "Dismantle"));
    bench.press({.crafting = true});
    CHECK(std::ranges::contains(drawn(), "Dismantle"));
}
