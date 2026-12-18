// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/bt_files.hh>

#include <wh/filesystem/game_folder.hh>
#include <wh/sdl/files/folders.hh>

#include <spdlog/spdlog.h>

#include <cstdint>
#include <utility>
#include <vector>

namespace wh::game {

std::optional<assets::DirArchive> open_bt_files(const std::filesystem::path& program_folder) {
    auto bytes = filesystem::GameFolder(program_folder).read(BT_FILES_PATH);
    if (!bytes) {
        spdlog::warn(
            "{} isn't beside the program: Bait & Tackle's weapons borrow WA's looks and play no sounds of "
            "their own",
            BT_FILES_PATH);
        return std::nullopt;
    }

    auto archive = assets::DirArchive::open(std::move(*bytes));
    if (!archive) {
        spdlog::warn("{} doesn't read: Bait & Tackle's weapons borrow WA's looks and play no sounds of their own",
                     BT_FILES_PATH);
        return std::nullopt;
    }

    return *std::move(archive);
}

std::optional<assets::DirArchive> open_bt_files() {
    const auto folder = sdl::base_folder();
    if (!folder) {
        spdlog::warn("the program's folder isn't known, so {} isn't read: {}", BT_FILES_PATH, folder.error());
        return std::nullopt;
    }

    return open_bt_files(*folder);
}

audio::FileSource bt_sound_files(const assets::DirArchive& bt) {
    return [&bt](std::string_view path) -> std::optional<std::vector<std::uint8_t>> {
        const auto entry = bt.find(path);
        if (!entry) {
            return std::nullopt;
        }

        const auto record = bt.record(*entry);
        if (!record) {
            return std::nullopt;
        }

        return std::vector<std::uint8_t>(record->begin(), record->end());
    };
}

}  // namespace wh::game
