// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/crash/crash_report.hh>

#include <zip_writer.hh>

#include <wh/utils/utf8.hh>

#include <algorithm>
#include <array>
#include <chrono>  // NOLINT(portability-restrict-system-includes): a file's date, shown to the player
#include <cstddef>
#include <ctime>  // NOLINT(portability-restrict-system-includes): the computer's own clock and time zone, shown to the player
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace wh::crash {

namespace {

constexpr std::array<std::string_view, 12> MONTHS{"January",   "February", "March",    "April",
                                                  "May",       "June",     "July",     "August",
                                                  "September", "October",  "November", "December"};
constexpr std::int32_t TM_FIRST_YEAR = 1900;
constexpr std::string_view ABOUT_FILE = "about.txt";

LocalTime local_time_of(std::time_t time) {
    std::tm parts{};
#ifdef _WIN32
    localtime_s(&parts, &time);
#else
    localtime_r(&time, &parts);
#endif
    return {.year = parts.tm_year + TM_FIRST_YEAR,
            .month = parts.tm_mon + 1,
            .day = parts.tm_mday,
            .hour = parts.tm_hour,
            .minute = parts.tm_min,
            .second = parts.tm_sec};
}

// A file's last write, on this computer's clock: the file clock's distance
// from now, taken from the system clock's now (MSVC's file clock has no
// to_sys).
std::optional<LocalTime> written_at(const std::filesystem::path& file) {
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(file, error);
    if (error) {
        return std::nullopt;
    }

    const auto since = std::chrono::duration_cast<std::chrono::system_clock::duration>(
        written - std::filesystem::file_time_type::clock::now());
    return local_time_of(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now() + since));
}

// The text's bytes, each char taken as the byte it holds.
std::vector<std::uint8_t> text_bytes(std::string_view text) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(text.size());
    std::ranges::transform(text, std::back_inserter(bytes), [](char c) { return static_cast<std::uint8_t>(c); });
    return bytes;
}

std::vector<std::uint8_t> file_bytes(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return text_bytes(text);
}

bool unreserved(char each) {
    return (each >= 'a' && each <= 'z') || (each >= 'A' && each <= 'Z') || (each >= '0' && each <= '9') ||
           each == '-' || each == '_' || each == '.' || each == '~';
}

std::string url_encoded(std::string_view text) {
    std::string encoded;
    for (const char each : text) {
        if (unreserved(each)) {
            encoded += each;
        } else {
            encoded += std::format("%{:02X}", static_cast<unsigned char>(each));
        }
    }

    return encoded;
}

}  // namespace

LocalTime local_now() { return local_time_of(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now())); }

std::string date_text(const LocalTime& time) {
    const auto month = static_cast<std::size_t>(std::clamp(time.month, 1, static_cast<std::int32_t>(MONTHS.size())));
    return std::format("{} {} {}, {:02}:{:02}", time.day, MONTHS.at(month - 1), time.year, time.hour, time.minute);
}

std::vector<FoundPart> found_parts(const std::filesystem::path& folder, std::span<const ReportPart> parts) {
    std::vector<FoundPart> found;
    for (const ReportPart& part : parts) {
        const std::filesystem::path file = folder / part.file;
        if (const auto written = written_at(file)) {
            found.push_back({.file = file, .what = part.what, .written = date_text(*written)});
        }
    }

    return found;
}

std::expected<std::filesystem::path, std::string> make_report(const ReportOptions& options) {
    const std::vector<FoundPart> found = found_parts(options.folder, options.parts);
    if (found.empty()) {
        return std::unexpected("there is no crash file or log to send");
    }

    std::vector<ZipEntry> entries;
    std::string about = options.about + "\n";
    for (const FoundPart& part : found) {
        const std::string name = part.file.filename().string();
        entries.push_back({.name = name, .bytes = file_bytes(part.file)});
        about += std::format("{}: {}\n", name, part.written);
    }

    entries.push_back({.name = std::string(ABOUT_FILE), .bytes = text_bytes(about)});
    const auto zip = zip_bytes(entries, options.now);
    if (!zip) {
        return std::unexpected(zip.error());
    }

    const LocalTime& now = options.now;
    std::filesystem::path out =
        options.out_folder / std::format("Bait and Tackle problem report {}-{:02}-{:02} {:02}{:02}.zip", now.year,
                                         now.month, now.day, now.hour, now.minute);
    std::ofstream file(out, std::ios::binary);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the zip's bytes to a stream of char
    const auto* bytes = reinterpret_cast<const char*>(zip->data());
    file.write(bytes, static_cast<std::streamsize>(zip->size()));
    file.close();
    if (!file) {
        return std::unexpected(std::format("{} couldn't be written", utils::utf8_text(out)));
    }

    return out;
}

std::string issue_url(std::string_view report, std::string_view about) {
    std::string url = std::format("{}?template={}&{}={}", ISSUE_PAGE, PROBLEM_FORM, VERSION_FIELD, url_encoded(about));
    if (!report.empty()) {
        url += std::format("&{}={}", REPORT_FIELD,
                           url_encoded(std::format("Drag \"{}\" from your Desktop into this box.", report)));
    }

    return url;
}

}  // namespace wh::crash
