// SPDX-License-Identifier: GPL-3.0-or-later
// An invitation to a hosted game as one line of text, which a player sends
// a friend in any chat: a wa:// link, as WA.exe's lobby copies for /url.
//
//   wa://ADDRESS:PORT?gameid=ID&game=NAME&host=NICK
//
// WA's own part is the address, the port and the game's id on WormNET; a
// game on the local network has the id "extern", as its joins name it. The
// names, for the lobby to show before the host's word comes, are ours.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace wh::protocol::lobby {

// The longest address, a host name's most, and the longest name in a link.
inline constexpr std::size_t MOST_LINK_ADDRESS = 253;
inline constexpr std::size_t MOST_LINK_NAME = 64;

struct InviteLink {
    // Where the game takes players: a host name or an IPv4 address.
    std::string address;
    std::uint16_t port = 0;
    // The game's id on WormNET; none for one on the local network.
    std::optional<std::int32_t> id;
    // The game's name and its host's nick, in the wire's code page.
    std::string name;
    std::string host;

    friend bool operator==(const InviteLink&, const InviteLink&) = default;
};

[[nodiscard]] std::string link_text(const InviteLink& link);

// The first link in `text`, which may have words around it, as a line
// copied from a chat has. None without one that names where to join: an
// address of letters, digits, dots and hyphens, a port, and an id. A name
// that is too long is cut, and one with a control character is left out.
[[nodiscard]] std::optional<InviteLink> read_link(std::string_view text);

}  // namespace wh::protocol::lobby
