// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/assets/maps/map.hh>
#include <wh/assets/pictures/colour_cut.hh>
#include <wh/assets/pictures/paletted_picture.hh>
#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/match_setup/quick_options.hh>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace wh::game {

// The bridges' and the objects' pictures have ten frames each: frame f is
// 100 * f / 9 percent.
inline constexpr std::int32_t PERCENT_FRAMES = 10;

// A map as the Map editor changes it: a land of its generator, whose
// settings and seeds always make the same land, or a colour map (a picture
// the editor loaded), its header and its picture.
class MapEdit {
public:
    // The match's map as a generated map: a landscape as it is; a seeded
    // map's own seeds, shape, objects, bridges and theme, rolled as the
    // game rolls them, or a generated map file's header, at Classic size. A map of the map library, a map file of
    // a picture, which the generator doesn't make, and a map file that
    // doesn't read have none: the editor opens on the random map seed 0
    // rolls, as Match setup does before it has a map.
    // A map file of a picture opens as a colour map.
    explicit MapEdit(const MatchMapSource& source);

    // The header; a colour map's spawn quota is the version its waLV chunk
    // carries (0 for a picture without one).
    [[nodiscard]] const assets::MapHeader& map() const { return map_; }

    // The generated map's type and size; a colour map has neither, and they
    // stay as they were before it was loaded.
    [[nodiscard]] LandscapeType type() const { return type_; }

    [[nodiscard]] LandscapeSize size() const { return size_; }

    // The size the map has: size(), or the one Auto gives it.
    [[nodiscard]] LandscapeSize fitted() const { return fitted_; }

    // The teams Auto sizes the map for.
    [[nodiscard]] MatchCrowd crowd() const { return crowd_; }

    // A colour map's picture; none for a generated map. Its own header is
    // not kept: map() is the one the editor writes.
    [[nodiscard]] const std::optional<assets::MapPicture>& picture() const { return picture_; }

    [[nodiscard]] bool colour() const { return picture_.has_value(); }

    // A .PNG as WA's map editor loads it, after read_map_png's editor path: its
    // header, but the bridges' and the objects' percents stay the editor's, and
    // water outside 0 to 100 is 0.
    void load_png(assets::MapPicture picture);
    // A .CUS: its header the same way, theme 0 of the version the editor
    // had, the version 0, and 1920 x 696 pixels of its 65 colours.
    void load_cus(assets::CusMap map);
    // An .IMG or a .DAT (read_editor_img, read_editor_dat): seeds, cavern
    // and shape 0, the border off, water 0, theme 0 of the version the
    // editor had, the version 0; the bridges' and the objects' percents
    // stay the editor's.
    void load_picture(assets::PalettedPicture picture);
    // A picture Import made (assets::import_picture), as a colour map. The
    // header stays as it was, as WA.exe's Import leaves it.
    void import_picture(assets::PalettedPicture picture);

    // The map the match plays: the header of a map WA.exe's generator makes
    // at its own size; a landscape; or a colour map as data\current.thm of
    // type 3.
    [[nodiscard]] const MatchMapSource& source() const { return source_; }

    // A colour map as the editor saves it (a .PNG); none for a generated map.
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> saved_png() const;
    // A colour map of more than assets::MOST_MAP_COLOURS colours, which
    // cut_colours cuts before the map is used or saved.
    [[nodiscard]] bool too_many_colours() const;
    // A colour map of too many colours cut to 112 and black
    // (assets::cut_map_colours), as WA.exe cuts it on OK and Save. Any other
    // map stays as it is.
    void cut_colours();
    // A colour map of a size no match plays (assets::map_size_error). An
    // .IMG or a .DAT loads at any size; a .PNG's size is checked as it loads.
    [[nodiscard]] bool unplayable_size() const;

    [[nodiscard]] bool indestructible_border() const { return map_.no_indestructible_border == 0; }

    // A generated map of other seeds, its other settings kept. In a colour
    // map's place, a new one, its size Auto's.
    void reseed(LandscapeSeeds seeds);
    // The types and the sizes, going round; a step keeps the seeds. A colour
    // map disables both.
    void step_type(match_setup::StepWay way);
    void step_size(match_setup::StepWay way);
    // The match's teams now, which Auto sizes the map for. Whether that
    // changed the map.
    bool fit(MatchCrowd crowd);
    // The next object seed, as WA.exe's Reseed steps it: the objects and bridges move,
    // the outline stays. A colour map steps its seed instead, which only the
    // island under the picture comes from.
    void step_objects_seed();
    // The game's 29 themes, going round. A colour map keeps its theme's
    // version.
    void step_theme(match_setup::StepWay way);
    // A picture's frame, going round; the percent the map came with stays
    // until it's stepped. A colour map disables both.
    void step_bridges(match_setup::StepWay way);
    void step_objects(match_setup::StepWay way);
    void step_border();

    bool operator==(const MapEdit&) const = default;

private:
    void take_header(const assets::MapHeader& header);
    // take_header, then theme 0 of the version the editor had, the last word
    // and the version 0, as the editor takes a .CUS, an .IMG or a .DAT.
    void take_header_theme_zero(const assets::MapHeader& header);
    void take_picture(assets::PalettedPicture&& loaded);
    void take_landscape(const Landscape& landscape);
    // A generated map as its settings make it.
    [[nodiscard]] Landscape landscape() const;
    // source_ written again after a change to the map.
    void changed();

    assets::MapHeader map_;
    LandscapeType type_;
    LandscapeSize size_ = LandscapeSize::CLASSIC;
    LandscapeSize fitted_ = LandscapeSize::CLASSIC;
    MatchCrowd crowd_;
    std::optional<assets::MapPicture> picture_;
    // A colour map's PNG less its header, deflated once as it loads.
    std::optional<assets::MapPngImage> image_;
    // The map as the app asks for it every frame, kept until it changes.
    MatchMapSource source_;
};

}  // namespace wh::game
