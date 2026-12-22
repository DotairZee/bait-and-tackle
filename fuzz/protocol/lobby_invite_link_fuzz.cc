// SPDX-License-Identifier: GPL-3.0-or-later
// libFuzzer target for wh::protocol::lobby::read_link. The input is the text
// a player pastes. Checks: no crash or sanitizer report, a link names a
// place to join within its bounds, and the text written of it reads back
// the same.
#include <wh/protocol/lobby/invite_link.hh>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>

namespace lobby = wh::protocol::lobby;

namespace {

// A broken invariant ends the run; libFuzzer reports it as a crash.
void require(bool condition) {
    if (!condition) {
        std::terminate();
    }
}

}  // namespace

// libFuzzer calls it; declared first for -Wmissing-prototypes.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string text(data, data + size);
    const auto link = lobby::read_link(text);
    if (!link) {
        return 0;
    }

    require(!link->address.empty() && link->address.size() <= lobby::MOST_LINK_ADDRESS);
    require(link->port != 0);
    require(link->id.value_or(0) >= 0);
    require(link->name.size() <= lobby::MOST_LINK_NAME && link->host.size() <= lobby::MOST_LINK_NAME);
    require(lobby::read_link(lobby::link_text(*link)) == link);
    return 0;
}
