// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/manifest.hh>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace wh::updates {

namespace {

constexpr std::size_t SHA256_DIGITS = 64;
constexpr std::size_t VERSION_PARTS = 3;

using Parts = std::array<std::uint32_t, VERSION_PARTS>;

// The words of `line`, split at spaces and tabs.
std::vector<std::string_view> words_of(std::string_view line) {
    std::vector<std::string_view> words;
    std::size_t at = 0;
    while (at < line.size()) {
        at = line.find_first_not_of(" \t", at);
        if (at == std::string_view::npos) {
            break;
        }
        const std::size_t end = std::min(line.find_first_of(" \t", at), line.size());
        words.push_back(line.substr(at, end - at));
        at = end;
    }
    return words;
}

std::optional<Parts> version_parts(std::string_view version) {
    Parts parts{};
    std::size_t part = 0;
    for (const auto piece : std::views::split(version, '.')) {
        const std::string_view digits(piece.begin(), piece.end());
        if (part == VERSION_PARTS || digits.empty()) {
            return std::nullopt;
        }
        std::uint32_t number = 0;
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
        if (error != std::errc{} || end != digits.data() + digits.size()) {
            return std::nullopt;
        }
        parts.at(part) = number;
        ++part;
    }
    if (part != VERSION_PARTS) {
        return std::nullopt;
    }
    return parts;
}

bool is_sha256(std::string_view text) {
    return text.size() == SHA256_DIGITS && std::ranges::all_of(text, [](char letter) {
               return (letter >= '0' && letter <= '9') || (letter >= 'a' && letter <= 'f');
           });
}

std::expected<ManifestFile, std::string> file_line(const std::vector<std::string_view>& words) {
    if (words.size() != 4) {
        return std::unexpected("a file line is \"file NAME SIZE SHA-256\"");
    }
    ManifestFile file{.name = std::string(words[1]), .size = 0, .sha256 = std::string(words[3])};
    const std::string_view size = words[2];
    const auto [end, error] = std::from_chars(size.data(), size.data() + size.size(), file.size);
    if (error != std::errc{} || end != size.data() + size.size()) {
        return std::unexpected(std::format("the size of {} isn't a number", file.name));
    }
    if (!is_sha256(file.sha256)) {
        return std::unexpected(std::format("the SHA-256 of {} isn't 64 hex digits", file.name));
    }
    return file;
}

}  // namespace

std::optional<ManifestFile> Manifest::file(std::string_view name) const {
    const auto found = std::ranges::find(files, name, &ManifestFile::name);
    if (found == files.end()) {
        return std::nullopt;
    }
    return *found;
}

std::expected<Manifest, std::string> read_manifest(std::string_view text) {
    Manifest manifest;
    for (const auto piece : std::views::split(text, '\n')) {
        std::string_view line(piece.begin(), piece.end());
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        const std::vector<std::string_view> words = words_of(line);
        if (words.empty()) {
            continue;
        }
        const std::string_view key = words.front();
        if (key == "file") {
            auto file = file_line(words);
            if (!file) {
                return std::unexpected(file.error());
            }
            manifest.files.push_back(std::move(*file));
        } else if (key == "version" || key == "based-on" || key == "commit") {
            if (words.size() != 2) {
                return std::unexpected(std::format("a {} line names one thing", key));
            }
            std::string& field =
                key == "version" ? manifest.version : (key == "based-on" ? manifest.based_on : manifest.commit);
            field = std::string(words[1]);
        }
    }
    if (!version_parts(manifest.version)) {
        return std::unexpected("it names no version, MAJOR.MINOR.PATCH");
    }
    return manifest;
}

bool is_later(std::string_view version, std::string_view than) {
    const auto later = version_parts(version);
    const auto earlier = version_parts(than);
    return later && earlier && *later > *earlier;
}

}  // namespace wh::updates
