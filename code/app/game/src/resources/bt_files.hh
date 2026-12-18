// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's own art and sounds for its matches: bt.dir, in art\ beside
// the program, where the build and the packages put it. A WA match reads
// none of it.
#pragma once

#include <wh/assets/dir_archive.hh>
#include <wh/audio/bank/classic_bank.hh>

#include <filesystem>
#include <optional>
#include <string_view>

namespace wh::game {

// bt.dir's place, as a path from the program's folder.
inline constexpr std::string_view BT_FILES_PATH = "art\\bt.dir";

// bt.dir from `program_folder`, or nothing (and a warning) when it is not
// there or doesn't read: the match then plays with the borrowed looks and
// without its own sounds.
[[nodiscard]] std::optional<assets::DirArchive> open_bt_files(const std::filesystem::path& program_folder);

// The same, from the folder the program runs from.
[[nodiscard]] std::optional<assets::DirArchive> open_bt_files();

// bt.dir's records by name, as the match's sound reads its files; `bt` must
// outlive what is read with it.
[[nodiscard]] audio::FileSource bt_sound_files(const assets::DirArchive& bt);

}  // namespace wh::game
