// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sdl/files/programs.hh>

#include <wh/sdl/messages.hh>

#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace wh::sdl {

namespace {

// SDL's list of arguments: the texts, then a null.
std::vector<const char*> argument_list(std::span<const std::string> arguments) {
    std::vector<const char*> list;
    list.reserve(arguments.size() + 1);
    for (const std::string& argument : arguments) {
        list.push_back(argument.c_str());
    }
    list.push_back(nullptr);
    return list;
}

}  // namespace

std::expected<int, std::string> run_program(std::span<const std::string> arguments) {
    if (arguments.empty()) {
        return std::unexpected("no program to run");
    }
    const std::vector<const char*> list = argument_list(arguments);
    SDL_Process* process = SDL_CreateProcess(list.data(), false);
    if (process == nullptr) {
        return std::unexpected(arguments.front() + ": " + last_error());
    }
    int returned = 0;
    const bool waited = SDL_WaitProcess(process, true, &returned);
    SDL_DestroyProcess(process);
    if (!waited) {
        return std::unexpected(arguments.front() + ": " + last_error());
    }
    return returned;
}

std::expected<void, std::string> start_program(std::span<const std::string> arguments) {
    if (arguments.empty()) {
        return std::unexpected("no program to start");
    }
    const std::vector<const char*> list = argument_list(arguments);
    SDL_Process* process = SDL_CreateProcess(list.data(), false);
    if (process == nullptr) {
        return std::unexpected(arguments.front() + ": " + last_error());
    }
    // Letting go of it leaves it running.
    SDL_DestroyProcess(process);
    return {};
}

std::optional<std::string> environment_text(const char* name) {
    const char* text = SDL_GetEnvironmentVariable(SDL_GetEnvironment(), name);
    if (text == nullptr) {
        return std::nullopt;
    }
    return std::string(text);
}

std::expected<void, std::string> open_url(const std::string& url) {
    if (!SDL_OpenURL(url.c_str())) {
        return std::unexpected(url + ": " + last_error());
    }
    return {};
}

}  // namespace wh::sdl
