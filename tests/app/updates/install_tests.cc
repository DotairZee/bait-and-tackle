// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/install.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using wh::updates::find_install;
using wh::updates::Install;
using wh::updates::InstallKind;
using wh::updates::System;

namespace {

std::string contents(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

}  // namespace

TEST_CASE("a Windows copy the installer put there updates with the installer, for the users it was for", "[app]") {
    const wh::testing::TempFolder temp("wh-install");
    const std::filesystem::path program_files = temp.root() / "Program Files";
    const std::filesystem::path everyone = program_files / "Bait and Tackle";
    const std::filesystem::path mine = temp.root() / "AppData" / "Local" / "Programs" / "Bait and Tackle";
    std::filesystem::create_directories(everyone);
    std::filesystem::create_directories(mine);
    std::ofstream(everyone / "unins000.exe") << "uninstaller";
    std::ofstream(mine / "unins000.exe") << "uninstaller";

    CHECK(find_install({.system = System::WINDOWS,
                        .wide = true,
                        .program_folder = everyone,
                        .appimage = {},
                        .program_files = program_files}) == Install{.kind = InstallKind::WINDOWS_INSTALLER,
                                                                    .file = "BaitAndTackle-Setup.exe",
                                                                    .where = everyone,
                                                                    .all_users = true});
    const Install own = find_install({.system = System::WINDOWS,
                                      .wide = true,
                                      .program_folder = mine,
                                      .appimage = {},
                                      .program_files = program_files});
    CHECK(own.kind == InstallKind::WINDOWS_INSTALLER);
    CHECK_FALSE(own.all_users);
    // A folder whose name only starts as Program Files' does isn't in it.
    const std::filesystem::path beside = temp.root() / "Program Files Extra";
    std::filesystem::create_directories(beside);
    std::ofstream(beside / "unins000.exe") << "uninstaller";
    CHECK_FALSE(find_install({.system = System::WINDOWS,
                              .wide = true,
                              .program_folder = beside,
                              .appimage = {},
                              .program_files = program_files})
                    .all_users);
    // Unpacked from the zip: no uninstaller beside it.
    CHECK(find_install({.system = System::WINDOWS,
                        .wide = true,
                        .program_folder = temp.root(),
                        .appimage = {},
                        .program_files = program_files})
              .kind == InstallKind::NONE);
}

TEST_CASE("a Mac copy is the app bundle its program is in", "[app]") {
    const std::filesystem::path app = "/Applications/Bait & Tackle.app";
    CHECK(find_install({.system = System::MAC,
                        .wide = true,
                        .program_folder = app / "Contents" / "Resources",
                        .appimage = {},
                        .program_files = {}}) ==
          Install{.kind = InstallKind::MAC_APP, .file = "BaitAndTackle-macOS.dmg", .where = app, .all_users = false});
    CHECK(find_install({.system = System::MAC,
                        .wide = true,
                        .program_folder = "/Users/me/build/Release",
                        .appimage = {},
                        .program_files = {}})
              .kind == InstallKind::NONE);
}

TEST_CASE("a Linux copy updates itself only as an AppImage, of its own width", "[app]") {
    const std::filesystem::path image = "/home/me/Applications/BaitAndTackle-x86_64.AppImage";
    CHECK(find_install({.system = System::LINUX,
                        .wide = true,
                        .program_folder = "/tmp/.mount_Bait/usr/bin",
                        .appimage = image,
                        .program_files = {}}) == Install{.kind = InstallKind::APPIMAGE,
                                                         .file = "BaitAndTackle-x86_64.AppImage",
                                                         .where = image,
                                                         .all_users = false});
    CHECK(
        find_install(
            {.system = System::LINUX, .wide = false, .program_folder = "/tmp", .appimage = image, .program_files = {}})
            .file == "BaitAndTackle-i686.AppImage");
    CHECK(find_install(
              {.system = System::LINUX, .wide = true, .program_folder = "/tmp", .appimage = "", .program_files = {}})
              .kind == InstallKind::NONE);
    CHECK(find_install(
              {.system = System::LINUX, .wide = true, .program_folder = "/tmp", .appimage = {}, .program_files = {}})
              .kind == InstallKind::NONE);
}

TEST_CASE("the Windows installer runs silently, for the same users, and starts the app again when asked", "[app]") {
    CHECK(wh::updates::windows_installer_parameters(false, false) ==
          L"/SILENT /SUPPRESSMSGBOXES /NORESTART /NOCANCEL /CURRENTUSER");
    CHECK(wh::updates::windows_installer_parameters(true, true) ==
          L"/SILENT /SUPPRESSMSGBOXES /NORESTART /NOCANCEL /ALLUSERS /RELAUNCH=1");
}

TEST_CASE("the Mac's script waits for the app, swaps the bundle from the disk image, and opens it when asked",
          "[app]") {
    const std::string script =
        wh::updates::mac_install_script("/Applications/Bait & Tackle.app", "/Users/o'neil/Updates/x.dmg", true);
    CHECK(script.starts_with("#!/bin/sh\n"));
    CHECK(script.contains("while kill -0 \"$PPID\""));
    CHECK(
        script.contains("hdiutil attach -nobrowse -readonly -mountpoint \"$mount\" '/Users/o'\\''neil/Updates/x.dmg'"));
    CHECK(script.contains("ditto \"$mount/Bait & Tackle.app\" '/Applications/Bait & Tackle.app.new'"));
    CHECK(script.contains("mv '/Applications/Bait & Tackle.app.new' '/Applications/Bait & Tackle.app'"));
    CHECK(script.contains("  open '/Applications/Bait & Tackle.app'\n"));
    CHECK(script.contains("else\n"));
    CHECK_FALSE(wh::updates::mac_install_script("/A.app", "/x.dmg", false).contains("  open '/A.app'"));
}

TEST_CASE("an AppImage downloaded takes the old one's place, executable, and the download goes", "[app]") {
    const wh::testing::TempFolder temp("wh-install");
    const std::filesystem::path old_image = temp.root() / "BaitAndTackle-x86_64.AppImage";
    const std::filesystem::path download = temp.root() / "Updates-BaitAndTackle-x86_64.AppImage";
    std::ofstream(old_image) << "old";
    std::ofstream(download) << "new";
    std::filesystem::permissions(old_image, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write |
                                                std::filesystem::perms::owner_exec);
    const Install install{
        .kind = InstallKind::APPIMAGE, .file = "BaitAndTackle-x86_64.AppImage", .where = old_image, .all_users = false};
    REQUIRE(wh::updates::install_update(install, download, temp.root(), false).has_value());
    CHECK(contents(old_image) == "new");
    CHECK_FALSE(std::filesystem::exists(download));
    CHECK((std::filesystem::status(old_image).permissions() & std::filesystem::perms::owner_exec) !=
          std::filesystem::perms::none);

    // A download gone missing leaves the old one as it was.
    const auto failed = wh::updates::replace_appimage(download, old_image);
    REQUIRE_FALSE(failed.has_value());
    CHECK(failed.error().contains("isn't copied"));
    CHECK(contents(old_image) == "new");
}

TEST_CASE("a copy that can't install updates itself says so", "[app]") {
    const auto none = wh::updates::install_update({}, "download", "folder", false);
    REQUIRE_FALSE(none.has_value());
    CHECK(none.error().contains("can't install"));
#ifndef _WIN32
    const auto windows = wh::updates::install_update(
        {.kind = InstallKind::WINDOWS_INSTALLER, .file = "BaitAndTackle-Setup.exe", .where = "x", .all_users = false},
        "download", "folder", false);
    REQUIRE_FALSE(windows.has_value());
    CHECK(windows.error().contains("Windows alone"));
#endif
}
