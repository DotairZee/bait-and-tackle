// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer's Bait & Tackle art: the sprites and panel icons of its own
// weapons, from bt.dir, an archive in the game's own formats that only a
// Bait & Tackle match loads.
//
// The art is loaded last, when the sprites' bank is all but full, so each of
// its colours becomes the bank's nearest one (find_nearest) and the bank
// gains none: the game's own pictures keep their indices.
#pragma once

#include <wh/assets/dir_archive.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/art/hud_art.hh>
#include <wh/renderer/art/match_sprites.hh>
#include <wh/renderer/driver/sprite_set.hh>

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

namespace wh::renderer {

struct BtSpriteFile {
    ids::BtSprite id = ids::BtSprite::BOOMERANG;
    std::string_view name{};  // its record in bt.dir
};

// bt.dir's sprites, by id.
[[nodiscard]] std::span<const BtSpriteFile> bt_sprite_files();

// bt.dir's panel icons: lo\<name>.img and hi\<name>.img, as the game's.
[[nodiscard]] std::span<const WeaponIcon> bt_weapon_icons();

// The crafting tab's: its two icons, by the same names, and the parts' pictures,
// hi\<name>.img, by sim::CraftingPart.
inline constexpr std::string_view DOUBLE_TIME_ICON = "doubletime";
inline constexpr std::string_view CRATE_SHOWER_ICON = "crateshower";
inline constexpr std::array<std::string_view, CRAFTING_PART_COUNT> PART_PICTURES{"part-scrap", "part-tape", "part-fuse",
                                                                                 "part-cog"};

// A record's palette, every colour replaced by the bank's nearest. The .spr
// and the 8-bit .img records keep their colour count at byte 10 and the
// colours from byte 12; a record too short for them is left as it is.
[[nodiscard]] std::vector<std::uint8_t> nearest_colours(std::span<const std::uint8_t> record,
                                                        const assets::PaletteRegistry& bank);

// Registers bt.dir's sprites into `sprites` and puts its icons into
// `panel`, in the colours `bank` already has. A record bt.dir lacks is left
// out, as is an icon that does not read; a sprite that does not read stops
// the loading.
[[nodiscard]] std::expected<void, SpriteLoadFailure> load_bt_art(const assets::DirArchive& bt,
                                                                 assets::PaletteRegistry& bank, SpriteSet& sprites,
                                                                 PanelArt& panel);

}  // namespace wh::renderer
