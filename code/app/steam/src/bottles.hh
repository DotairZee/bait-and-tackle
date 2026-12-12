// SPDX-License-Identifier: GPL-3.0-or-later
// Steam for Windows inside Wine bottles, as CrossOver and Whisky keep them
// on macOS, where the original game's Windows-only copy is installed.
#pragma once

#include <filesystem>
#include <vector>

namespace wh::steam {

// The Steam folder of each bottle in `bottles` that has one, in the bottles'
// name order: the bottle's C: drive is its drive_c folder, and Steam for
// Windows installs in Program Files (x86), or Program Files in a 64-bit-only
// bottle.
[[nodiscard]] std::vector<std::filesystem::path> bottle_install_folders(const std::filesystem::path& bottles);

}  // namespace wh::steam
