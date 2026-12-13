// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/sha256.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>

using wh::updates::Sha256;
using wh::updates::sha256_of;
using wh::updates::sha256_of_file;

namespace {

std::span<const std::byte> bytes_of(std::string_view text) { return std::as_bytes(std::span(text)); }

}  // namespace

// The test vectors of FIPS 180-4's examples (NIST's "SHA256.pdf").
TEST_CASE("SHA-256 gives the standard's digests", "[app]") {
    CHECK(sha256_of(bytes_of("")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256_of(bytes_of("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256_of(bytes_of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // A million a's: many blocks.
    const std::string million(1'000'000, 'a');
    CHECK(sha256_of(bytes_of(million)) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE("SHA-256 taken in pieces is the digest of the whole", "[app]") {
    const std::string text = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    Sha256 sum;
    sum.add(bytes_of(std::string_view(text).substr(0, 7)));
    sum.add(bytes_of(std::string_view(text).substr(7)));
    CHECK(sum.finish() == sha256_of(bytes_of(text)));
}

TEST_CASE("a file's SHA-256 is its bytes', and a file that isn't there says so", "[app]") {
    const wh::testing::TempFolder temp("wh-sha256");
    const std::filesystem::path file = temp.root() / "download.bin";
    const std::string contents(200'000, 'z');
    std::ofstream(file, std::ios::binary) << contents;
    CHECK(sha256_of_file(file) == sha256_of(bytes_of(contents)));
    const auto missing = sha256_of_file(temp.root() / "missing.bin");
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().contains("doesn't open"));
}
