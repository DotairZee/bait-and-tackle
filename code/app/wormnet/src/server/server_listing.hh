// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <server/http_fetch.hh>

#include <wh/network/tcp_stream.hh>
#include <wh/protocol/wormnet/browse.hh>
#include <wh/protocol/wormnet/listing.hh>

#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace wh::wormnet {

// A hosted game's place on WormNET's list, kept as
// protocol::wormnet::Listing keeps it, over the app's sockets: one request
// to the server at a time, and the connection to its chat server while the
// game's channel is joined.
class ServerListing {
public:
    // Asks the server to list the game.
    ServerListing(protocol::wormnet::ListingOptions&& options, std::int64_t now);

    void update(std::int64_t now);

    // The match starts, or the host leaves: the game is taken off the list.
    void close_game();
    void leave();

    [[nodiscard]] const protocol::wormnet::Listing& listing() const { return listing_; }

    // Whether a request runs or waits its turn. The chat connection is not
    // waited for: the server ends a host's IRC side when it goes.
    [[nodiscard]] bool busy() const { return request_.has_value() || !waiting_.empty(); }

private:
    void carry_out();
    void move_request(std::int64_t now);
    void move_chat(std::int64_t now);
    void move_leaving();

    protocol::wormnet::Listing listing_;
    std::deque<protocol::wormnet::HttpGet> waiting_;
    std::optional<HttpFetch> request_;
    std::optional<network::TcpStream> chat_;
    bool chat_open_ = false;
    // The chat connections closing behind their last lines.
    std::vector<network::TcpStream> leaving_;
};

}  // namespace wh::wormnet
