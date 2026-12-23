// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/crash/crash_report.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include <zlib.h>

using wh::crash::LocalTime;
using wh::crash::ReportPart;
using wh::testing::TempFolder;

namespace {

constexpr std::array<ReportPart, 3> PARTS{{{.file = "crash.txt", .what = "the crash file"},
                                           {.file = "last.log", .what = "the last run's log"},
                                           {.file = "this.log", .what = "this run's log"}}};
constexpr LocalTime NOW{.year = 2026, .month = 12, .day = 16, .hour = 22, .minute = 18, .second = 34};

void write(const std::filesystem::path& file, std::string_view text) {
    std::ofstream out(file, std::ios::binary);
    out << text;
}

std::string read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::uint32_t u16(const std::string& bytes, std::size_t at) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes.at(at))) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes.at(at + 1))) << 8U);
}

std::uint32_t u32(const std::string& bytes, std::size_t at) { return u16(bytes, at) | (u16(bytes, at + 2) << 16U); }

// A zip's files, read through its central directory, each inflated and its
// check compared.
std::map<std::string, std::string> unzipped(const std::string& zip) {
    constexpr std::size_t END_RECORD_SIZE = 22;
    REQUIRE(zip.size() >= END_RECORD_SIZE);
    const std::size_t end = zip.size() - END_RECORD_SIZE;
    REQUIRE(u32(zip, end) == 0x06054b50U);
    const std::uint32_t count = u16(zip, end + 10);
    std::size_t at = u32(zip, end + 16);
    std::map<std::string, std::string> files;
    for (std::uint32_t index = 0; index < count; ++index) {
        REQUIRE(u32(zip, at) == 0x02014b50U);
        CHECK(u16(zip, at + 10) == 8);
        const std::uint32_t check = u32(zip, at + 16);
        const std::uint32_t packed_size = u32(zip, at + 20);
        const std::uint32_t size = u32(zip, at + 24);
        const std::uint32_t name_size = u16(zip, at + 28);
        const std::uint32_t local = u32(zip, at + 42);
        const std::string name = zip.substr(at + 46, name_size);
        REQUIRE(u32(zip, local) == 0x04034b50U);
        const std::size_t data = local + 30 + u16(zip, local + 26) + u16(zip, local + 28);

        std::string bytes(size, '\0');
        z_stream stream{};
        REQUIRE(inflateInit2(&stream, -15) == Z_OK);
        std::string packed = zip.substr(data, packed_size);
        stream.next_in = reinterpret_cast<Bytef*>(packed.data());
        stream.avail_in = packed_size;
        stream.next_out = reinterpret_cast<Bytef*>(bytes.data());
        stream.avail_out = size;
        CHECK(inflate(&stream, Z_FINISH) == Z_STREAM_END);
        inflateEnd(&stream);
        CHECK(crc32(0L, reinterpret_cast<const Bytef*>(bytes.data()), size) == check);
        files[name] = bytes;
        at += 46 + name_size + u16(zip, at + 30) + u16(zip, at + 32);
    }

    return files;
}

}  // namespace

TEST_CASE("a date is the player's words", "[app crash]") {
    CHECK(wh::crash::date_text(NOW) == "16 December 2026, 22:18");
    CHECK(wh::crash::date_text({.year = 2027, .month = 1, .day = 2, .hour = 8, .minute = 5}) ==
          "2 January 2027, 08:05");
    CHECK(wh::crash::local_now().year >= 2026);
}

TEST_CASE("a report's parts are those the user folder has, in order, each with its date", "[app crash]") {
    const TempFolder folder("wh-crash-report");
    write(folder.root() / "this.log", "this run");
    write(folder.root() / "crash.txt", "the crash");
    const auto found = wh::crash::found_parts(folder.root(), PARTS);
    REQUIRE(found.size() == 2);
    CHECK(found.at(0).what == "the crash file");
    CHECK(found.at(0).file == folder.root() / "crash.txt");
    CHECK(found.at(1).what == "this run's log");
    CHECK(found.at(1).written.contains(", "));
}

TEST_CASE("a report zips the parts with an about.txt, named for its time, in the folder it is made in", "[app crash]") {
    const TempFolder folder("wh-crash-report");
    const TempFolder desktop("wh-crash-desktop");
    std::string log(100'000, 'x');
    log += "\n* CRASH: the end\n";
    write(folder.root() / "last.log", log);
    write(folder.root() / "this.log", "started again\n");
    const auto made = wh::crash::make_report({.folder = folder.root(),
                                              .parts = PARTS,
                                              .about = "Bait & Tackle 1.2.3 on Linux",
                                              .out_folder = desktop.root(),
                                              .now = NOW});
    REQUIRE(made.has_value());
    CHECK(*made == desktop.root() / "Bait and Tackle problem report 2026-12-16 2218.zip");

    const std::string zip = read(*made);
    CHECK(zip.size() < log.size() / 10);
    const auto files = unzipped(zip);
    REQUIRE(files.size() == 3);
    CHECK(files.at("last.log") == log);
    CHECK(files.at("this.log") == "started again\n");
    const std::string& about = files.at("about.txt");
    CHECK(about.starts_with("Bait & Tackle 1.2.3 on Linux\n"));
    CHECK(about.contains("last.log: "));
    CHECK(about.contains("this.log: "));
    CHECK_FALSE(about.contains("crash.txt"));
}

TEST_CASE("with nothing to send, or nowhere to put it, no report is made", "[app crash]") {
    const TempFolder folder("wh-crash-report");
    const auto empty = wh::crash::make_report(
        {.folder = folder.root(), .parts = PARTS, .about = "", .out_folder = folder.root(), .now = NOW});
    REQUIRE_FALSE(empty.has_value());
    CHECK(empty.error() == "there is no crash file or log to send");

    write(folder.root() / "this.log", "a log");
    const auto nowhere = wh::crash::make_report({.folder = folder.root(),
                                                 .parts = PARTS,
                                                 .about = "",
                                                 .out_folder = folder.root() / "no such folder",
                                                 .now = NOW});
    REQUIRE_FALSE(nowhere.has_value());
    CHECK(nowhere.error().ends_with("couldn't be written"));
}

TEST_CASE("a report is made when nothing crashed, of the logs alone", "[app crash]") {
    const TempFolder folder("wh-crash-report");
    write(folder.root() / "this.log", "it looked wrong\n");
    const auto made = wh::crash::make_report({.folder = folder.root(),
                                              .parts = PARTS,
                                              .about = "Bait & Tackle 1.2.3 on Linux",
                                              .out_folder = folder.root(),
                                              .now = NOW});
    REQUIRE(made.has_value());
    const auto files = unzipped(read(*made));
    REQUIRE(files.size() == 2);
    CHECK(files.at("this.log") == "it looked wrong\n");
    CHECK(files.at("about.txt").starts_with("Bait & Tackle 1.2.3 on Linux\n"));
}

TEST_CASE("the report page's link opens the problem form, its version and its report filled in", "[app crash]") {
    CHECK(wh::crash::issue_url("Bait and Tackle problem report 2026-12-16 2218.zip", "B&T 1.2.3 on Linux, 64-bit") ==
          "https://github.com/DotairZee/bait-and-tackle/issues/new?template=1-problem.yml"
          "&version=B%26T%201.2.3%20on%20Linux%2C%2064-bit"
          "&report=Drag%20%22Bait%20and%20Tackle%20problem%20report%202026-12-16%202218.zip%22%20from%20your%20Desktop"
          "%20into%20this%20box.");
}

TEST_CASE("before a report is made, the link leaves the form to ask for one", "[app crash]") {
    CHECK(wh::crash::issue_url("", "B&T 1.2.3") ==
          "https://github.com/DotairZee/bait-and-tackle/issues/new?template=1-problem.yml&version=B%26T%201.2.3");
}

TEST_CASE("the form the link opens has the fields it fills in", "[app crash]") {
    const std::filesystem::path form = std::filesystem::path(WH_ISSUE_FORMS_DIR) / wh::crash::PROBLEM_FORM;
    REQUIRE(std::filesystem::exists(form));
    const std::string text = read(form);
    CHECK(text.contains("  - type: input\n    id: " + std::string(wh::crash::VERSION_FIELD) + "\n"));
    CHECK(text.contains("  - type: textarea\n    id: " + std::string(wh::crash::REPORT_FIELD) + "\n"));
}
