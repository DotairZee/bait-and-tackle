// SPDX-License-Identifier: GPL-3.0-or-later
// Other programs and the web browser, through SDL: what the updater uses to
// fetch with the system's curl, to start an installer, and to open a page.
#pragma once

#include <expected>
#include <optional>
#include <span>
#include <string>

namespace wh::sdl {

// Runs the program `arguments` names first, with the rest as its arguments,
// and waits for it to end: what it returned. Its output is the app's own.
[[nodiscard]] std::expected<int, std::string> run_program(std::span<const std::string> arguments);

// Starts the program `arguments` names first and lets it run on its own,
// past the app's end.
[[nodiscard]] std::expected<void, std::string> start_program(std::span<const std::string> arguments);

// The environment variable `name`'s text, when the app was started with it.
[[nodiscard]] std::optional<std::string> environment_text(const char* name);

// Opens `url` in the system's web browser.
[[nodiscard]] std::expected<void, std::string> open_url(const std::string& url);

}  // namespace wh::sdl
