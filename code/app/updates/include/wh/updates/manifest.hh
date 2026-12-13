// SPDX-License-Identifier: GPL-3.0-or-later
// What a release offers: its bait-and-tackle-update.txt, which the release
// workflow (.github/workflows/bait-and-tackle-release.yml) puts beside the
// downloads, a line each:
//
//   version 0.3.0
//   based-on 0.1.1
//   commit 0123456789abcdef0123456789abcdef01234567
//   file BaitAndTackle-Setup.exe 31456789 <its SHA-256, 64 hex digits>
//   ...
//
// A file line names a download built for that version, with its size in
// bytes; a download kept from an older release is left out.
#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wh::updates {

struct ManifestFile {
    std::string name;
    std::uint64_t size = 0;
    // 64 lowercase hex digits.
    std::string sha256;

    bool operator==(const ManifestFile&) const = default;
};

struct Manifest {
    // MAJOR.MINOR.PATCH.
    std::string version;
    // The WORMHEAD it is based on, MAJOR.MINOR.PATCH; empty when not said.
    std::string based_on;
    std::string commit;
    std::vector<ManifestFile> files;

    // The download `name`, when the release has one built for it.
    [[nodiscard]] std::optional<ManifestFile> file(std::string_view name) const;

    bool operator==(const Manifest&) const = default;
};

// The manifest `text` holds. Lines it doesn't know are passed over, so a
// later release can say more; one it knows that is malformed, or no version,
// is refused with the reason.
[[nodiscard]] std::expected<Manifest, std::string> read_manifest(std::string_view text);

// Whether `version` (MAJOR.MINOR.PATCH) is a later one than `than`: 0.10.0 is
// later than 0.9.3. A version that isn't three numbers is never later.
[[nodiscard]] bool is_later(std::string_view version, std::string_view than);

}  // namespace wh::updates
