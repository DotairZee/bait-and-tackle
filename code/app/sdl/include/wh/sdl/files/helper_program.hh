// SPDX-License-Identifier: GPL-3.0-or-later
// A program the app starts and talks to in lines of text, over its standard
// input and output, while both run.
#pragma once

#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct SDL_Process;

namespace wh::sdl {

// Owns the program: destroyed, it closes the program's input, which tells it
// to end, and lets go of it.
class HelperProgram {
public:
    // Starts the program `arguments` names first, with the rest as its
    // arguments.
    [[nodiscard]] static std::expected<HelperProgram, std::string> start(std::span<const std::string> arguments);

    // Writes `line`, and its end; false when the program takes no more.
    [[nodiscard]] bool say(std::string_view line);

    // The whole lines it wrote since the last call, never waiting for more.
    [[nodiscard]] std::vector<std::string> heard();

    // Whether it still runs.
    [[nodiscard]] bool running() const;

private:
    struct Release {
        void operator()(SDL_Process* process) const;
    };

    explicit HelperProgram(SDL_Process* process) : process_(process) {}

    std::unique_ptr<SDL_Process, Release> process_;
    // What it wrote of a line not ended yet.
    std::string begun_;
};

}  // namespace wh::sdl
