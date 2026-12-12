// SPDX-License-Identifier: GPL-3.0-or-later
#include <bottles.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <vector>

using wh::steam::bottle_install_folders;
using wh::testing::TempFolder;

TEST_CASE("Steam for Windows is found in each bottle that has it, in the bottles' name order") {
    const TempFolder folder("wh-bottles");
    const std::filesystem::path bottles = folder.root() / "Bottles";
    const std::filesystem::path games = bottles / "Games/drive_c/Program Files (x86)/Steam";
    const std::filesystem::path sixty_four = bottles / "64-bit/drive_c/Program Files/Steam";
    std::filesystem::create_directories(games);
    std::filesystem::create_directories(sixty_four);
    std::filesystem::create_directories(bottles / "Office/drive_c/Program Files");
    std::ofstream(bottles / "a file, not a bottle") << "text";

    CHECK(bottle_install_folders(bottles) == std::vector<std::filesystem::path>{sixty_four, games});
}

TEST_CASE("A bottle with Steam in both Program Files folders gives both, the x86 one first") {
    const TempFolder folder("wh-bottles");
    const std::filesystem::path drive_c = folder.root() / "Bottles/Steam/drive_c";
    std::filesystem::create_directories(drive_c / "Program Files (x86)/Steam");
    std::filesystem::create_directories(drive_c / "Program Files/Steam");

    CHECK(bottle_install_folders(folder.root() / "Bottles") ==
          std::vector<std::filesystem::path>{drive_c / "Program Files (x86)/Steam", drive_c / "Program Files/Steam"});
}

TEST_CASE("No bottles folder gives no Steam folders") {
    const TempFolder folder("wh-bottles");

    CHECK(bottle_install_folders(folder.root() / "Bottles").empty());
}
