// SPDX-License-Identifier: GPL-3.0-or-later
// A zip file's bytes, each file in it deflated: what a problem report is
// sent as (crash_report.hh).
#pragma once

#include <wh/crash/crash_report.hh>

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace wh::crash {

struct ZipEntry {
    std::string name;
    std::vector<std::uint8_t> bytes;
};

// The zip of `entries`, each dated `when`, or why it couldn't be made: a
// file too large for a zip without its 64-bit records.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> zip_bytes(std::span<const ZipEntry> entries,
                                                                              const LocalTime& when);

}  // namespace wh::crash
