// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace wh::steam {

// Every folder Steam installed app `app_id` in, across the libraries of each
// of `install_folders`, in the order Steam lists them.
[[nodiscard]] std::vector<std::filesystem::path> app_folders(std::span<const std::filesystem::path> install_folders,
                                                             std::uint32_t app_id);

// Every depot of app `app_id` that Steam's console command download_depot
// fetched, under each of `install_folders`, in name order. Steam for macOS
// fetches an app made for Windows alone this way only.
[[nodiscard]] std::vector<std::filesystem::path> depot_folders(std::span<const std::filesystem::path> install_folders,
                                                               std::uint32_t app_id);

}  // namespace wh::steam
