// SPDX-License-Identifier: GPL-3.0-or-later
// Which Bait & Tackle a build is: its version, the WORMHEAD version it is
// based on, and the commit the build was made from (cmake/Version.cmake).
#pragma once

#include <string>
#include <string_view>

namespace wh::app {

struct Version {
    // MAJOR.MINOR.PATCH, Bait & Tackle's: BT_VERSION as the configure step
    // read it from BAIT_AND_TACKLE_VERSION.
    std::string_view number;
    // MAJOR.MINOR.PATCH, the WORMHEAD it is based on: WH_VERSION, from
    // WORMHEAD's greatest release tag. Empty where it isn't known.
    std::string_view based_on;
    // The commit's first 12 hex digits, and "-modified" after them when the
    // build had changes not committed. Empty for a build outside a git
    // checkout.
    std::string_view commit;
};

// This build's, written as it was built.
[[nodiscard]] Version build_version();

// "1.2.3 (1a2b3c4d5e6f)", or "1.2.3" without a commit.
[[nodiscard]] std::string version_text(const Version& version);

}  // namespace wh::app
