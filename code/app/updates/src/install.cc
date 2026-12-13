// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/install.hh>

#include <wh/sdl/files/programs.hh>
#include <wh/utils/utf8.hh>

#ifdef _WIN32
#include <wh/windows/single_run.hh>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace wh::updates {

namespace {

// Inno Setup's uninstaller, which sits beside a program it installed.
constexpr std::string_view UNINSTALLER = "unins000.exe";
constexpr std::string_view MAC_SCRIPT = "install-update.sh";

// `text` quoted for the shell: in single quotes, each of its own as '\''.
std::string shell_quoted(std::string_view text) {
    std::string out = "'";
    for (const char letter : text) {
        if (letter == '\'') {
            out += "'\\''";
        } else {
            out += letter;
        }
    }
    return out + "'";
}

// Whether `folder` is `under` or inside it, letters compared without case,
// as Windows compares paths.
bool inside(const std::filesystem::path& folder, const std::filesystem::path& under) {
    const auto lower = [](const std::filesystem::path& path) {
        std::string text = utils::utf8_text(path.lexically_normal());
        std::ranges::transform(text, text.begin(), [](char letter) {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
        });
        while (text.size() > 1 && (text.back() == '\\' || text.back() == '/')) {
            text.pop_back();
        }
        return text;
    };
    const std::string inner = lower(folder);
    const std::string outer = lower(under);
    return !outer.empty() && inner.starts_with(outer) &&
           (inner.size() == outer.size() || inner[outer.size()] == '\\' || inner[outer.size()] == '/');
}

}  // namespace

Install find_install(const InstallClues& clues) {
    std::error_code error;
    switch (clues.system) {
    case System::WINDOWS:
        if (std::filesystem::exists(clues.program_folder / UNINSTALLER, error)) {
            return {.kind = InstallKind::WINDOWS_INSTALLER,
                    .file = std::string(WINDOWS_SETUP),
                    .where = clues.program_folder,
                    .all_users = clues.program_files && inside(clues.program_folder, *clues.program_files)};
        }
        break;
    case System::MAC:
        for (std::filesystem::path folder = clues.program_folder; folder.has_relative_path();
             folder = folder.parent_path()) {
            if (folder.extension() == ".app") {
                return {.kind = InstallKind::MAC_APP,
                        .file = std::string(MAC_DISK_IMAGE),
                        .where = folder,
                        .all_users = false};
            }
        }
        break;
    case System::LINUX:
        if (clues.appimage && !clues.appimage->empty()) {
            return {.kind = InstallKind::APPIMAGE,
                    .file = std::string(clues.wide ? APPIMAGE_64 : APPIMAGE_32),
                    .where = *clues.appimage,
                    .all_users = false};
        }
        break;
    }
    return {};
}

std::wstring windows_installer_parameters(bool all_users, bool restart) {
    std::wstring parameters = L"/SILENT /SUPPRESSMSGBOXES /NORESTART /NOCANCEL ";
    parameters += all_users ? L"/ALLUSERS" : L"/CURRENTUSER";
    if (restart) {
        parameters += L" /RELAUNCH=1";
    }
    return parameters;
}

std::string mac_install_script(const std::filesystem::path& app, const std::filesystem::path& disk_image,
                               bool restart) {
    const std::string target = shell_quoted(utils::utf8_text(app));
    const std::string next = shell_quoted(utils::utf8_text(app) + ".new");
    const std::string image = shell_quoted(utils::utf8_text(disk_image));
    std::string script = "#!/bin/sh\n";
    // The app started the script: it is the script's parent until it ends.
    script += "while kill -0 \"$PPID\" 2>/dev/null; do sleep 0.5; done\n";
    script += "mount=$(mktemp -d)\n";
    script += std::format(
        "if hdiutil attach -nobrowse -readonly -mountpoint \"$mount\" {} >/dev/null"
        " && rm -rf {} && ditto \"$mount/{}\" {} && rm -rf {} && mv {} {}; then\n",
        image, next, MAC_APP_NAME, next, target, next, target);
    script += std::format("  hdiutil detach \"$mount\" >/dev/null 2>&1; rmdir \"$mount\"; rm -f {}\n", image);
    if (restart) {
        script += std::format("  open {}\n", target);
    }
    script += "else\n";
    script += std::format("  hdiutil detach \"$mount\" >/dev/null 2>&1; rmdir \"$mount\"; open {}\n", image);
    script += "fi\n";
    return script;
}

std::expected<void, std::string> replace_appimage(const std::filesystem::path& download,
                                                  const std::filesystem::path& appimage) {
    std::error_code error;
    std::filesystem::path next = appimage;
    next += ".new";
    std::filesystem::copy_file(download, next, std::filesystem::copy_options::overwrite_existing, error);
    if (error) {
        return std::unexpected(std::format("{} isn't copied: {}", utils::utf8_text(next), error.message()));
    }
    const auto old_permissions = std::filesystem::status(appimage, error).permissions();
    const auto permissions = error ? std::filesystem::perms::owner_all : old_permissions;
    std::filesystem::permissions(next, permissions | std::filesystem::perms::owner_exec, error);
    if (!error) {
        std::filesystem::rename(next, appimage, error);
    }
    if (error) {
        std::filesystem::remove(next, error);
        return std::unexpected(std::format("{} isn't replaced", utils::utf8_text(appimage)));
    }
    std::filesystem::remove(download, error);
    return {};
}

std::expected<void, std::string> install_update(const Install& install, const std::filesystem::path& download,
                                                const std::filesystem::path& folder, bool restart) {
    switch (install.kind) {
    case InstallKind::APPIMAGE: {
        if (auto replaced = replace_appimage(download, install.where); !replaced) {
            return replaced;
        }
        if (restart) {
            const std::array<std::string, 1> start{utils::utf8_text(install.where)};
            return sdl::start_program(start);
        }
        return {};
    }
    case InstallKind::WINDOWS_INSTALLER:
#ifdef _WIN32
        return windows::shell_start(download, windows_installer_parameters(install.all_users, restart));
#else
        return std::unexpected("a Windows installer runs on Windows alone");
#endif
    case InstallKind::MAC_APP: {
        const std::filesystem::path script = folder / MAC_SCRIPT;
        std::ofstream file(script, std::ios::binary | std::ios::trunc);
        file << mac_install_script(install.where, download, restart);
        file.close();
        if (!file) {
            return std::unexpected(std::format("{} isn't written", utils::utf8_text(script)));
        }
        const std::array<std::string, 2> start{"/bin/sh", utils::utf8_text(script)};
        return sdl::start_program(start);
    }
    case InstallKind::NONE:
        break;
    }
    return std::unexpected("this copy can't install an update itself");
}

}  // namespace wh::updates
