// SPDX-License-Identifier: GPL-3.0-or-later
#include <bottles.hh>

#include <algorithm>
#include <array>
#include <filesystem>
#include <string_view>
#include <system_error>
#include <vector>

namespace wh::steam {

namespace {

// Where Steam for Windows installs on a bottle's C: drive.
constexpr std::array<std::string_view, 2> STEAM_ON_DRIVE_C{"drive_c/Program Files (x86)/Steam",
                                                           "drive_c/Program Files/Steam"};

}  // namespace

std::vector<std::filesystem::path> bottle_install_folders(const std::filesystem::path& bottles) {
    std::vector<std::filesystem::path> each;
    std::error_code error;
    for (std::filesystem::directory_iterator entry(bottles, error), end; !error && entry != end;
         entry.increment(error)) {
        if (entry->is_directory(error)) {
            each.push_back(entry->path());
        }
    }

    std::ranges::sort(each);
    std::vector<std::filesystem::path> found;
    for (const std::filesystem::path& bottle : each) {
        for (const std::string_view steam : STEAM_ON_DRIVE_C) {
            if (std::filesystem::is_directory(bottle / steam, error)) {
                found.push_back(bottle / steam);
            }
        }
    }

    return found;
}

}  // namespace wh::steam
