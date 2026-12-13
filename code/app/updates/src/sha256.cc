// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/sha256.hh>

#include <wh/utils/utf8.hh>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <vector>

namespace wh::updates {

namespace {

// The first 32 bits of the fractional parts of the cube roots of the first
// 64 primes (FIPS 180-4, 4.2.2).
constexpr std::array<std::uint32_t, 64> ROUND_CONSTANTS{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};

constexpr std::size_t SCHEDULE_WORDS = 64;
constexpr std::size_t BLOCK_WORDS = 16;
constexpr std::size_t LENGTH_AT = 56;
constexpr std::size_t BITS_A_BYTE = 8;
constexpr std::uint8_t END_MARK = 0x80;
constexpr std::size_t READ_PIECE = 1 << 16;

}  // namespace

void Sha256::add(std::span<const std::byte> bytes) {
    for (const std::byte byte : bytes) {
        length_bits_ += BITS_A_BYTE;
        add_byte(byte);
    }
}

void Sha256::add_byte(std::byte byte) {
    block_.at(used_) = std::to_integer<std::uint8_t>(byte);
    ++used_;
    if (used_ == BLOCK_BYTES) {
        compress();
        used_ = 0;
    }
}

void Sha256::compress() {
    std::array<std::uint32_t, SCHEDULE_WORDS> words{};
    for (std::size_t at = 0; at < BLOCK_WORDS; ++at) {
        words.at(at) = (std::uint32_t{block_.at(at * 4)} << 24U) | (std::uint32_t{block_.at((at * 4) + 1)} << 16U) |
                       (std::uint32_t{block_.at((at * 4) + 2)} << 8U) | std::uint32_t{block_.at((at * 4) + 3)};
    }
    for (std::size_t at = BLOCK_WORDS; at < SCHEDULE_WORDS; ++at) {
        const std::uint32_t before = words.at(at - 15);
        const std::uint32_t near = words.at(at - 2);
        const std::uint32_t mix_before = std::rotr(before, 7) ^ std::rotr(before, 18) ^ (before >> 3U);
        const std::uint32_t mix_near = std::rotr(near, 17) ^ std::rotr(near, 19) ^ (near >> 10U);
        words.at(at) = words.at(at - 16) + mix_before + words.at(at - 7) + mix_near;
    }
    auto [a, b, c, d, e, f, g, h] = state_;
    for (std::size_t at = 0; at < SCHEDULE_WORDS; ++at) {
        const std::uint32_t sum_e = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
        const std::uint32_t choice = (e & f) ^ (~e & g);
        const std::uint32_t first = h + sum_e + choice + ROUND_CONSTANTS.at(at) + words.at(at);
        const std::uint32_t sum_a = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
        const std::uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t second = sum_a + majority;
        h = g;
        g = f;
        f = e;
        e = d + first;
        d = c;
        c = b;
        b = a;
        a = first + second;
    }
    const std::array<std::uint32_t, 8> worked{a, b, c, d, e, f, g, h};
    for (std::size_t at = 0; at < state_.size(); ++at) {
        state_.at(at) += worked.at(at);
    }
}

std::string Sha256::finish() {
    const std::uint64_t length = length_bits_;
    add_byte(std::byte{END_MARK});
    while (used_ != LENGTH_AT) {
        add_byte(std::byte{0});
    }
    for (std::size_t shift = BITS_A_BYTE * 7;; shift -= BITS_A_BYTE) {
        add_byte(static_cast<std::byte>(static_cast<std::uint8_t>(length >> shift)));
        if (shift == 0) {
            break;
        }
    }
    std::string digest;
    for (const std::uint32_t word : state_) {
        digest += std::format("{:08x}", word);
    }
    return digest;
}

std::string sha256_of(std::span<const std::byte> bytes) {
    Sha256 sum;
    sum.add(bytes);
    return sum.finish();
}

std::expected<std::string, std::string> sha256_of_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::unexpected(std::format("{} doesn't open", utils::utf8_text(path)));
    }
    Sha256 sum;
    std::vector<char> piece(READ_PIECE);
    while (file) {
        file.read(piece.data(), static_cast<std::streamsize>(piece.size()));
        const auto read = static_cast<std::size_t>(file.gcount());
        sum.add(std::as_bytes(std::span(piece).first(read)));
    }
    if (file.bad()) {
        return std::unexpected(std::format("{} doesn't read", utils::utf8_text(path)));
    }
    return sum.finish();
}

}  // namespace wh::updates
