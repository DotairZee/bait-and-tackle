// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/wormnet/listed_game.hh>

#include <wire_text.hh>

#include <wh/protocol/lobby/invite_link.hh>

namespace wh::wormnet {

ListedGame invited_game(const protocol::lobby::InviteLink& link) {
    ListedGame game;
    game.name = link.name.empty() ? "A friend's game" : utf8_from_wire(link.name);
    game.host = utf8_from_wire(link.host);
    game.local_network = !link.id.has_value();
    game.address = link.address;
    game.port = link.port;
    game.id = link.id.value_or(0);
    return game;
}

}  // namespace wh::wormnet
