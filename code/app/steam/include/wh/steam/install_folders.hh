// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <vector>

namespace wh::steam {

// Where Steam may be on this machine: the folder the registry names on
// Windows; on macOS Steam's own and Steam for Windows in each CrossOver or
// Whisky bottle; on Linux Steam's own, the package's, the Flatpak's and the
// Snap's.
[[nodiscard]] std::vector<std::filesystem::path> install_folders();

}  // namespace wh::steam
