// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/game/menu/menu_icon.hh>

namespace wh::game {

// A weapon panel's icon, 8 bits a pixel, as a page shows it: in its colours
// in `colours`, see-through where its pixel is 0 and where it is the black
// the panel has behind it.
[[nodiscard]] MenuIcon icon_of(const assets::Image& image, const assets::PaletteRegistry& colours);

}  // namespace wh::game
