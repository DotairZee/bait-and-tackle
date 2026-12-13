// SPDX-License-Identifier: GPL-3.0-or-later
// Which kind of copy of Bait & Tackle this is, and how a new version takes its
// place as the app ends:
//   - the Linux AppImage: the new file takes the old one's place ($APPIMAGE);
//   - Windows, installed by BaitAndTackle-Setup.exe (its uninstaller is beside
//     the program): the new installer runs on its own, waits for the app to
//     close (the BaitAndTackleRunning mutex) and starts it again if asked;
//   - the Mac app: a small script waits for the app to close, copies the new
//     "Bait & Tackle.app" out of the disk image in place of the old one, and
//     opens it; if it cannot, it opens the disk image for the player.
// Any other copy (an archive unpacked, a build of one's own) can only be told
// a new version is out.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace wh::updates {

enum class InstallKind : std::uint8_t {
    NONE,
    APPIMAGE,
    WINDOWS_INSTALLER,
    MAC_APP,
};

enum class System : std::uint8_t {
    WINDOWS,
    MAC,
    LINUX,
};

// The release's downloads that install themselves (the release workflow's
// names).
inline constexpr std::string_view WINDOWS_SETUP = "BaitAndTackle-Setup.exe";
inline constexpr std::string_view MAC_DISK_IMAGE = "BaitAndTackle-macOS.dmg";
inline constexpr std::string_view APPIMAGE_64 = "BaitAndTackle-x86_64.AppImage";
inline constexpr std::string_view APPIMAGE_32 = "BaitAndTackle-i686.AppImage";
// The app bundle in the disk image.
inline constexpr std::string_view MAC_APP_NAME = "Bait & Tackle.app";
// The mutex the app holds while it runs, which the installer waits on.
inline constexpr std::wstring_view RUNNING_MUTEX = L"BaitAndTackleRunning";

// What the running app knows of where it is.
struct InstallClues {
    System system = System::LINUX;
    // Whether pointers are 64 bits: which AppImage replaces this one.
    bool wide = true;
    // The folder the executable is in (Contents/Resources in a Mac bundle,
    // SDL's base folder).
    std::filesystem::path program_folder;
    // $APPIMAGE, set by an AppImage's runtime to the file itself.
    std::optional<std::filesystem::path> appimage;
    // %ProgramFiles%: an installation under it is for every user.
    std::optional<std::filesystem::path> program_files;
};

struct Install {
    InstallKind kind = InstallKind::NONE;
    // The release's download that replaces it.
    std::string file;
    // The AppImage, the program's folder, or the .app.
    std::filesystem::path where;
    // Windows: installed for every user, so the installer asks for an
    // administrator.
    bool all_users = false;

    bool operator==(const Install&) const = default;
};

// The kind of copy the clues say this is.
[[nodiscard]] Install find_install(const InstallClues& clues);

// The installer's command line for an update: silent, waiting for the app,
// for the same users as before, and starting the app again after it with
// `restart`.
[[nodiscard]] std::wstring windows_installer_parameters(bool all_users, bool restart);

// The script that puts the app in the disk image `disk_image` in place of
// `app` once the program that started it has ended, and opens it with
// `restart`; if it cannot, it opens the disk image.
[[nodiscard]] std::string mac_install_script(const std::filesystem::path& app, const std::filesystem::path& disk_image,
                                             bool restart);

// Puts the AppImage `download` in the place of `appimage`, executable as the
// old one was. The running copy goes on from its own mounted image.
[[nodiscard]] std::expected<void, std::string> replace_appimage(const std::filesystem::path& download,
                                                                const std::filesystem::path& appimage);

// Installs `download` over `install`, as the app ends, and starts the new
// version with `restart`. `folder` is where the Mac's script is written.
[[nodiscard]] std::expected<void, std::string> install_update(const Install& install,
                                                              const std::filesystem::path& download,
                                                              const std::filesystem::path& folder, bool restart);

}  // namespace wh::updates
