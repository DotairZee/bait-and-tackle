// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/windows/single_run.hh>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <expected>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

// NOLINTNEXTLINE(portability-restrict-system-includes): this library is the app's way into Windows
#include <windows.h>
// After <windows.h>, which it needs.
#include <shellapi.h>

namespace wh::windows {

RunningMark::RunningMark(std::wstring_view name) {
    const std::wstring text(name);
    handle_ = CreateMutexW(nullptr, FALSE, text.c_str());
}

RunningMark::~RunningMark() {
    if (handle_ != nullptr) {
        CloseHandle(handle_);
    }
}

std::expected<void, std::string> shell_start(const std::filesystem::path& program, std::wstring_view parameters) {
    const std::wstring file = program.wstring();
    const std::wstring arguments(parameters);
    SHELLEXECUTEINFOW start{};
    start.cbSize = sizeof(start);
    // No message box of the shell's own when it fails: the app ends as it
    // starts the installer, and the failure is logged. The administrator's
    // consent is asked all the same.
    start.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    start.lpVerb = L"open";
    start.lpFile = file.c_str();
    start.lpParameters = arguments.c_str();
    start.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&start) == FALSE) {
        return std::unexpected(std::format("the shell didn't start it (error {})", GetLastError()));
    }
    return {};
}

}  // namespace wh::windows
