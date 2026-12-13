// SPDX-License-Identifier: GPL-3.0-or-later
// SHA-256 (FIPS 180-4), which checks that a download is the file the release
// names before it is installed.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>

namespace wh::updates {

class Sha256 {
public:
    // Takes in `bytes`, after those before.
    void add(std::span<const std::byte> bytes);
    // The digest of everything taken in, as 64 lowercase hex digits. Takes
    // nothing in after it.
    [[nodiscard]] std::string finish();

private:
    static constexpr std::size_t BLOCK_BYTES = 64;

    void add_byte(std::byte byte);
    void compress();

    std::array<std::uint32_t, 8> state_{0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                                        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};
    std::array<std::uint8_t, BLOCK_BYTES> block_{};
    std::size_t used_ = 0;
    std::uint64_t length_bits_ = 0;
};

// The SHA-256 of `bytes`, as 64 lowercase hex digits.
[[nodiscard]] std::string sha256_of(std::span<const std::byte> bytes);

// The SHA-256 of the file at `path`, read a piece at a time.
[[nodiscard]] std::expected<std::string, std::string> sha256_of_file(const std::filesystem::path& path);

}  // namespace wh::updates
