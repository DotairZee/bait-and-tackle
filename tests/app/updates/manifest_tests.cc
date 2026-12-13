// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/manifest.hh>

#include <catch2/catch_test_macros.hpp>

#include <string>

using wh::updates::is_later;
using wh::updates::Manifest;
using wh::updates::ManifestFile;
using wh::updates::read_manifest;

namespace {

const std::string SHA_A(64, 'a');
const std::string SHA_B = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

}  // namespace

TEST_CASE("a release's manifest names its version, what it is based on, its commit and its downloads", "[app]") {
    const std::string text =
        "version 0.3.0\n"
        "based-on 0.1.1\r\n"
        "commit 0123456789abcdef0123456789abcdef01234567\n"
        "\n"
        "file BaitAndTackle-Setup.exe 31456789 " +
        SHA_A + "\n" + "file BaitAndTackle-macOS.dmg 12 " + SHA_B + "\n";
    const auto manifest = read_manifest(text);
    REQUIRE(manifest.has_value());
    CHECK(manifest->version == "0.3.0");
    CHECK(manifest->based_on == "0.1.1");
    CHECK(manifest->commit == "0123456789abcdef0123456789abcdef01234567");
    REQUIRE(manifest->files.size() == 2);
    CHECK(manifest->file("BaitAndTackle-Setup.exe") ==
          ManifestFile{.name = "BaitAndTackle-Setup.exe", .size = 31456789, .sha256 = SHA_A});
    CHECK(manifest->file("BaitAndTackle-macOS.dmg") ==
          ManifestFile{.name = "BaitAndTackle-macOS.dmg", .size = 12, .sha256 = SHA_B});
    CHECK_FALSE(manifest->file("BaitAndTackle-x86_64.AppImage").has_value());
}

TEST_CASE("a manifest's lines it doesn't know are passed over, so a later release can say more", "[app]") {
    const auto manifest = read_manifest("released 2026-12-13\nversion 1.0.0\nchannel nightly\n");
    REQUIRE(manifest.has_value());
    CHECK(manifest == Manifest{.version = "1.0.0", .based_on = "", .commit = "", .files = {}});
}

TEST_CASE("a manifest without a version, or with a line it knows malformed, is refused with the reason", "[app]") {
    CHECK(read_manifest("").error().contains("no version"));
    CHECK(read_manifest("version 1.2\n").error().contains("no version"));
    CHECK(read_manifest("version 1.2.x\n").error().contains("no version"));
    CHECK(read_manifest("version 1.2.3.4\n").error().contains("no version"));
    CHECK(read_manifest("version 1..3\n").error().contains("no version"));
    CHECK(read_manifest("version 1.2.3 and more\n").error().contains("one thing"));
    CHECK(read_manifest("version 1.2.3\nfile only-a-name\n").error().contains("file NAME SIZE"));
    CHECK(read_manifest("version 1.2.3\nfile a.exe big " + SHA_A + "\n").error().contains("isn't a number"));
    CHECK(read_manifest("version 1.2.3\nfile a.exe 12x " + SHA_A + "\n").error().contains("isn't a number"));
    CHECK(read_manifest("version 1.2.3\nfile a.exe 12 abc\n").error().contains("64 hex digits"));
    CHECK(read_manifest("version 1.2.3\nfile a.exe 12 " + std::string(64, 'A') + "\n").error().contains("64 hex"));
}

TEST_CASE("a version is later by its numbers, not its letters", "[app]") {
    CHECK(is_later("0.3.0", "0.2.0"));
    CHECK(is_later("0.10.0", "0.9.3"));
    CHECK(is_later("1.0.0", "0.99.99"));
    CHECK(is_later("0.2.1", "0.2.0"));
    CHECK_FALSE(is_later("0.2.0", "0.2.0"));
    CHECK_FALSE(is_later("0.1.9", "0.2.0"));
    CHECK_FALSE(is_later("not a version", "0.2.0"));
    CHECK_FALSE(is_later("0.3.0", "not a version"));
}
