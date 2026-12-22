// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sdl/files/helper_program.hh>

#include <wh/sdl/messages.hh>

#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_process.h>

#include <array>
#include <cstddef>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wh::sdl {

namespace {

// A line longer than this is not one the app reads: a program that never
// ends its line is not kept in memory without end.
constexpr std::size_t MOST_LINE = 4096;

}  // namespace

void HelperProgram::Release::operator()(SDL_Process* process) const {
    if (SDL_IOStream* const input = SDL_GetProcessInput(process); input != nullptr) {
        SDL_CloseIO(input);
    }

    SDL_DestroyProcess(process);
}

std::expected<HelperProgram, std::string> HelperProgram::start(std::span<const std::string> arguments) {
    if (arguments.empty()) {
        return std::unexpected("no program to start");
    }

    std::vector<const char*> list;
    list.reserve(arguments.size() + 1);
    for (const std::string& argument : arguments) {
        list.push_back(argument.c_str());
    }

    list.push_back(nullptr);
    SDL_Process* const process = SDL_CreateProcess(list.data(), true);
    if (process == nullptr) {
        return std::unexpected(std::format("{}: {}", arguments.front(), last_error()));
    }

    return HelperProgram(process);
}

bool HelperProgram::say(std::string_view line) {
    SDL_IOStream* const input = SDL_GetProcessInput(process_.get());
    const std::string text = std::format("{}\n", line);
    if (input == nullptr || SDL_WriteIO(input, text.data(), text.size()) != text.size()) {
        return false;
    }

    // What was written is the program's to read. macOS flushes no pipe and
    // says so, which is not the line lost.
    static_cast<void>(SDL_FlushIO(input));
    return true;
}

std::vector<std::string> HelperProgram::heard() {
    std::vector<std::string> lines;
    SDL_IOStream* const output = SDL_GetProcessOutput(process_.get());
    if (output == nullptr) {
        return lines;
    }

    std::array<char, MOST_LINE> bytes{};
    for (std::size_t read = SDL_ReadIO(output, bytes.data(), bytes.size()); read > 0;
         read = SDL_ReadIO(output, bytes.data(), bytes.size())) {
        for (const char byte : std::span(bytes).first(read)) {
            if (byte == '\n') {
                if (begun_.ends_with('\r')) {
                    begun_.pop_back();
                }

                lines.push_back(begun_);
                begun_.clear();
            } else if (begun_.size() < MOST_LINE) {
                begun_ += byte;
            }
        }
    }

    return lines;
}

bool HelperProgram::running() const {
    int returned = 0;
    return !SDL_WaitProcess(process_.get(), false, &returned);
}

}  // namespace wh::sdl
