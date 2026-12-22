// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/protocol/lobby/invite_link.hh>

#include <wh/protocol/lan/discovery.hh>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace wh::protocol::lobby {

namespace {

constexpr std::string_view SCHEME = "wa://";
constexpr std::string_view ID_FIELD = "gameid=";
constexpr std::string_view NAME_FIELD = "game=";
constexpr std::string_view HOST_FIELD = "host=";
constexpr int HEX = 16;
constexpr std::size_t ESCAPE_DIGITS = 2;

bool letter_or_digit(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           (character >= '0' && character <= '9');
}

bool address_character(char character) { return letter_or_digit(character) || character == '.' || character == '-'; }

bool control_character(char character) {
    constexpr unsigned char SPACE = 0x20;
    constexpr unsigned char DELETE = 0x7F;
    const auto byte = static_cast<unsigned char>(character);
    return byte < SPACE || byte == DELETE;
}

// `text` with all but letters, digits, '.' and '-' as %XX.
std::string escaped(std::string_view text) {
    std::string written;
    for (const char character : text) {
        if (address_character(character)) {
            written += character;
        } else {
            std::format_to(std::back_inserter(written), "%{:02X}", static_cast<unsigned char>(character));
        }
    }

    return written;
}

// `text` whole as a number of `base`.
template <typename Number>
std::optional<Number> number(std::string_view text, int base = 10) {
    Number value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }

    return value;
}

// A name field read back: a '%' that no two hexadecimal digits follow is
// itself.
std::string name_of(std::string_view field) {
    std::string name;
    while (!field.empty() && name.size() < MOST_LINK_NAME) {
        std::size_t taken = 1;
        char character = field.front();
        if (character == '%' && field.size() > ESCAPE_DIGITS) {
            if (const auto byte = number<std::uint8_t>(field.substr(1, ESCAPE_DIGITS), HEX)) {
                character = static_cast<char>(*byte);
                taken += ESCAPE_DIGITS;
            }
        }

        name += character;
        field.remove_prefix(taken);
    }

    return std::ranges::any_of(name, control_character) ? std::string() : name;
}

// The link `text` starts with, past its "wa://".
std::optional<InviteLink> read_past_scheme(std::string_view text) {
    const auto stop = std::ranges::find_if(text, [](char character) {
        return character == ' ' || character == '"' || character == '<' || character == '>' ||
               control_character(character);
    });
    text = text.substr(0, static_cast<std::size_t>(std::distance(text.begin(), stop)));

    const std::size_t question = text.find('?');
    if (question == std::string_view::npos) {
        return std::nullopt;
    }

    const std::string_view place = text.substr(0, question);
    const std::size_t colon = place.find(':');
    if (colon == std::string_view::npos || colon == 0 || colon > MOST_LINK_ADDRESS ||
        !std::ranges::all_of(place.substr(0, colon), address_character)) {
        return std::nullopt;
    }

    const auto port = number<std::uint16_t>(place.substr(colon + 1));
    if (!port || *port == 0) {
        return std::nullopt;
    }

    InviteLink link{.address = std::string(place.substr(0, colon)), .port = *port, .id = {}, .name = {}, .host = {}};
    bool identified = false;
    std::string_view fields = text.substr(question + 1);
    while (!fields.empty()) {
        const std::string_view field = fields.substr(0, fields.find('&'));
        fields.remove_prefix(std::min(field.size() + 1, fields.size()));
        if (field.starts_with(ID_FIELD)) {
            const std::string_view id = field.substr(ID_FIELD.size());
            link.id = number<std::int32_t>(id);
            identified = link.id.value_or(-1) >= 0 || id == lan::GAME_ID;
        } else if (field.starts_with(NAME_FIELD)) {
            link.name = name_of(field.substr(NAME_FIELD.size()));
        } else if (field.starts_with(HOST_FIELD)) {
            link.host = name_of(field.substr(HOST_FIELD.size()));
        }
    }

    return identified ? std::optional(link) : std::nullopt;
}

}  // namespace

std::string link_text(const InviteLink& link) {
    return std::format("{}{}:{}?{}{}&{}{}&{}{}", SCHEME, link.address, link.port, ID_FIELD,
                       link.id ? std::format("{}", *link.id) : std::string(lan::GAME_ID), NAME_FIELD,
                       escaped(link.name), HOST_FIELD, escaped(link.host));
}

std::optional<InviteLink> read_link(std::string_view text) {
    for (std::size_t at = text.find(SCHEME); at != std::string_view::npos; at = text.find(SCHEME, at + 1)) {
        if (const auto link = read_past_scheme(text.substr(at + SCHEME.size()))) {
            return link;
        }
    }

    return std::nullopt;
}

}  // namespace wh::protocol::lobby
