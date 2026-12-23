// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <match/bot_teams.hh>
#include <pages/lobby_window.hh>
#include <pages/team_steps.hh>

#include <wh/match_setup/quick_options.hh>
#include <wh/protocol/lobby/client.hh>
#include <wh/protocol/lobby/host.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/sim/state/vehicle_kind.hh>
#include <wh/steam/friends.hh>
#include <wh/wormnet/hosted_game.hh>
#include <wh/wormnet/lobby/lobby_rows.hh>
#include <wh/wormnet/lobby/lobby_start.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace wh::app {

// The data model the lobby page (pages/lobby.rml) reads.
inline constexpr std::string_view LOBBY_MODEL = "lobby";
// The Chat panel's field the player types its lines in, and what Y, the
// page's foot hint, asks for: the focus there.
inline constexpr std::string_view SAY_ID = "lobby-say";
inline constexpr std::string_view SAY_ACTION = "lobby:chat";
// The open team's first stepper, its Colour.
inline constexpr std::string_view OPEN_TEAM_COLOUR_ID = "lobby-team-colour";
// The player's ready switch, and the host's START.
inline constexpr std::string_view READY_ACTION = "lobby:ready";
inline constexpr std::string_view START_ACTION = "lobby:start";
// The player's ready switch, the host's START, and under it on the end
// screen its Back to the lobby.
inline constexpr std::string_view READY_ID = "lobby-ready";
inline constexpr std::string_view START_ID = "lobby-start";
inline constexpr std::string_view BACK_TO_LOBBY_ID = "lobby-back";
inline constexpr std::string_view BACK_TO_LOBBY_ACTION = "lobby:back-to-lobby";
// The password window's box, and its CANCEL, which leaves the game as back
// does.
inline constexpr std::string_view PASSWORD_ID = "lobby-password";
inline constexpr std::string_view CANCEL_JOIN_ACTION = "lobby:cancel";
// The window that asks before leaving the game between rounds: its CANCEL,
// which puts it away, and its CLOSE THE GAME or LEAVE THE GAME, which goes
// back as back does in the lobby.
inline constexpr std::string_view STAY_ID = "lobby-leave-stay";
inline constexpr std::string_view STAY_ACTION = "lobby:stay";
inline constexpr std::string_view LEAVE_ACTION = "lobby:leave";
// The window that asks the host before a player is sent away: its CANCEL,
// lit as it opens, and its REMOVE.
inline constexpr std::string_view KEEP_PLAYER_ID = "lobby-remove-cancel";
inline constexpr std::string_view KEEP_PLAYER_ACTION = "lobby:keep-player";
inline constexpr std::string_view REMOVE_PLAYER_ACTION = "lobby:remove-player";
// What the host's Map row asks for, in the lobby: the Map window, which
// opens lit on its first row, New random map.
inline constexpr std::string_view MAP_WINDOW_ACTION = "lobby:map";
// And its Sudden death row, for the window of its rows (sudden_death_rows.hh).
inline constexpr std::string_view SUDDEN_DEATH_WINDOW_ACTION = "lobby:sudden-death";

struct LobbyWindowIds {
    // The row that opens the window, and the control it opens lit on.
    std::string_view row;
    std::string_view first;
};

[[nodiscard]] LobbyWindowIds lobby_window_ids(LobbyWindow window);

// The host's Invite friends, while the game is open on WormNET: the Friends
// window with the player's friends on Steam, or without Steam the game's
// link copied at once. In the window, Copy the link, lit as it opens, and a
// friend's row, by its place.
inline constexpr std::string_view INVITE_ACTION = "lobby:invite";
inline constexpr std::string_view INVITE_ID = "lobby-invite";
inline constexpr std::string_view COPY_INVITE_ACTION = "lobby:copy-invite";
inline constexpr std::string_view COPY_INVITE_ID = "lobby-copy-invite";
inline constexpr std::string_view INVITE_FRIEND_ACTION = "lobby:invite-friend:";

// The host's Scheme row, in the lobby: a press takes Match setup's scheme and
// weapons, and Left and Right go through the schemes as Match setup's row does.
inline constexpr std::string_view LOBBY_SCHEME_ACTION = "lobby:scheme";
inline constexpr std::string_view LOBBY_SCHEME_DOWN_ACTION = "lobby:scheme:down";
inline constexpr std::string_view LOBBY_SCHEME_UP_ACTION = "lobby:scheme:up";

// The host's B&T weapons row turned on or off.
inline constexpr std::string_view LOBBY_BT_WEAPONS_ACTION = "lobby:bt-weapons";
// And its Crafting row: the match has crafting, or no longer.
inline constexpr std::string_view LOBBY_CRAFTING_ACTION = "lobby:crafting";

// What only the host of a game has on the lobby page: how the game stands
// on WormNET, the open team's controls, Say and START.
struct LobbyHosting {
    wormnet::HostedStatus status = wormnet::HostedStatus::REACHING_PROXY;
    wormnet::HostedError error = wormnet::HostedError::NONE;
    // What WormNET said as it refused the game, when it said something.
    std::string_view server_message;
    bool proxy_lost = false;
    // Where WormNET lists a game hosted directly, once it is asked to: the
    // address the players connect to. Empty through the proxy.
    std::string_view listed_at;
    // Whether a friend can be sent a link to join by.
    bool can_invite = false;
    // How many players the lobby takes.
    std::size_t most_players = 0;
    // The place of the team whose colour, worms and handicap show.
    std::optional<std::size_t> open_team;
    // How the bot plays each team, by its place among the teams: none for a
    // team it doesn't play, or past the last.
    std::span<const std::optional<BotTeam>> bots = {};
    // What the host has typed in Say and not sent, in UTF-8.
    std::string_view typed;
    // The host's START as the lobby stands.
    wormnet::LobbyStart start;
    // Which of the host's screens is up: the lobby, a round that plays, or
    // between the rounds. A game started goes back to its lobby off the
    // lists, and its lobby takes changes and starts again.
    protocol::lobby::HostStage stage = protocol::lobby::HostStage::LOBBY;
};

// How the join of a game the player joined stands, the player's own nick,
// whose row it marks, and its Say and ready switch.
struct LobbyJoin {
    protocol::lobby::Step step = protocol::lobby::Step::CONNECTING;
    protocol::lobby::End end = protocol::lobby::End::NONE;
    std::string_view nick;
    // What the player has typed in Say and not sent, in UTF-8.
    std::string_view typed;
    // Whether a press turns the ready switch over now, and whether the host
    // started and waits for the player's ready.
    bool ready_takes = false;
    bool start_pending = false;
    // Whether the host asks for the game's password, which the password
    // window takes: what the player typed in its box, in UTF-8, and the
    // milliseconds left to give it, while they count down. Then whether
    // the password went, and the join waits for the host's answer.
    bool password_asked = false;
    std::string_view password;
    std::optional<std::int64_t> password_left_ms;
    bool password_sent = false;
    // The host's country in two letters, as the game's list named it; empty
    // when it named none.
    std::string_view country;
    // Whether the host's game takes the colours the player gives its own
    // teams, as a B&T host does and WA.exe's doesn't: a press on a team of
    // the player's shows its colour then, in place of taking it back.
    bool own_colours = false;
    // The place of the player's team whose colour shows.
    std::optional<std::size_t> open_team = std::nullopt;
};

// Between the rounds of a match: the end screen, from which the next round
// starts, or the match-over screen, from which the host takes everyone back
// to the lobby.
struct LobbyRounds {
    bool match_over = false;
    // The rounds played since the lobby, and how the last one ended.
    wormnet::PlayedRounds played;
    // The host's: whether its back to the lobby takes everyone there now
    // (wormnet::HostedLobby::can_go_back_to_lobby), and on the end screen
    // the players whose game is too old to go back to the lobby between
    // rounds (wormnet::HostedLobby::too_old_to_go_back).
    bool can_go_back = false;
    std::vector<std::string> too_old;
    // The host's, on the end screen: whether its ready switch takes a press
    // (wormnet::HostedLobby::ready_takes), and START ROUND
    // (wormnet::HostedLobby::can_start_next_round): everyone is back, and
    // for START everyone is ready too.
    bool ready_takes = false;
    bool can_start = false;
    // The host's, on the end screen: whether its ready switch and START
    // ROUND show at all (wormnet::HostedLobby::next_round_shows), while
    // enough sides have a team in for the next round.
    bool next_round_shows = true;
};

// What the lobby page shows of the game the player hosts, or joined.
struct LobbyShown {
    // The game's name, and its room, as "#AnythingGoes"; none on the local
    // network.
    std::string_view name;
    std::optional<std::string_view> room;
    // The host's nick, whose row is the lobby's only one until it opens.
    std::string_view host;
    // The players, the host's row first.
    std::span<const wormnet::LobbyPlayer> players;
    // The teams in the game, in the lobby's order, and its chat lines, the
    // oldest first.
    std::span<const wormnet::LobbyTeamRow> teams;
    // How many teams it takes: ten while everyone in it plays B&T, and
    // WA.exe's six with another in.
    std::size_t team_slots = protocol::lobby::TEAM_SLOTS;
    // Whether the player may bring one of its saved teams into the lobby:
    // the host's game is open, or the player is in the game joined. Add
    // your team takes the first free place, so none shows once the lobby's
    // teams fill them.
    bool can_add = false;
    // How many of the lobby's teams the player brought, with those on their
    // way there.
    std::size_t own_teams = 0;
    // And how many are on their way.
    std::size_t teams_coming = 0;
    std::span<const wormnet::LobbyChatLine> chat;
    // The scheme the game plays by, as its lobby holds it: none in a game
    // joined until the player is in, and the Match panel's values are empty
    // then. The name of its map.
    std::optional<protocol::lobby::HostedScheme> scheme;
    // The scheme's name as its host chose it; empty in a game joined, whose
    // scheme comes with its built-in's number alone.
    std::string scheme_name{};
    std::string_view map;
    // Whether the match has Bait & Tackle's weapons.
    bool bt_weapons = false;
    // What starts its sudden death.
    sim::SuddenDeathRule sudden_death{};
    // Whether it has crafting, and the parts it gives.
    sim::CraftingSetup crafting{};
    // The vehicles and mounted guns on its map.
    sim::VehicleSetup vehicles{};
    // The player's side of the game: the host's, or the join's.
    std::variant<LobbyHosting, LobbyJoin> side;
    // Between the rounds of a match, which the page shows in place of the
    // lobby; none in the lobby.
    std::optional<LobbyRounds> rounds = std::nullopt;
};

// The id of the Teams panel's place `place`, its team's row or Add your
// team ("team-3" for the right column's first).
[[nodiscard]] std::string lobby_team_id(std::size_t place);

// The player's stepper of how many teams it plays in the game.
inline constexpr std::string_view OWN_TEAMS_ID = "lobby-own-teams";

// Which way a press steps how many teams the player plays, from its action:
// "lobby:own-teams:up" or ":down". None for another action.
[[nodiscard]] std::optional<match_setup::StepWay> own_teams_step(std::string_view action);

// The Teams panel's rows, which the keys go between: its teams, and Add your
// team after them while the host can add one and a place is free.
[[nodiscard]] std::size_t lobby_team_rows(const LobbyShown& shown);

// Whether `id` names one of the open team's controls, under the places.
[[nodiscard]] bool open_team_control(std::string_view id);

// The team whose controls showed left the lobby from `place`: when one of
// those was lit, that place's row takes the focus, or the last of `rows`.
void light_place_left(rmlui::UI& ui, std::size_t place, std::size_t rows);

// Why a game didn't open, as the lobby page and the toast tell it.
[[nodiscard]] std::string hosted_error_text(wormnet::HostedError error, std::string_view server_message);

// The page's values: `name`; `rows`, the players, or the host alone until
// the lobby opens, each with its row's `id` ("player-0" for the host's),
// `nick`, `role`, "Host", "You" or "Host · you", `ready`, `state`, "Ready"
// or "Not ready", between rounds the `chip`'s class and words in `state`
// ("Coming back", "Back", "Ready"), and `right` and `down`, where Right and
// Down go from it: down from the last, the ready switch, none in a game
// joined;
// `count_note`, how many are in and how many the lobby takes ("2 here, up to
// 7"), or in a game joined how many are in, empty once the game failed or
// the join ended; `dot`, the status line's dot: "up", "down" or "waiting";
// `status`, the status line's words; `help`, the footer's line until
// players can find the game (`findable`), when the page says where, on the
// local network (`local`) or in its `room`, whether they connect straight
// to this computer (`direct`), and whether only players on its network can,
// as it is listed at a private address (`listed_privately`); `back_hint`,
// what back does; `hosting`, whether the player hosts the game: START is
// the host's alone; and `player_controls`, whether the player's own ready
// switch and Say show, with X and Y: the host's always, in a game joined
// while the player is in its lobby; `ready_shows` and `say_shows`, which
// of the two show now, and `status_shows`, the status line, none between
// rounds.
// Between rounds (rounds_values): `between`, the window's `title` ("Round
// 1 over"), the banner's `banner_title` ("Red won round 1"),
// `banner_line`, whose teams won, `banner_score` and `banner_score_note`
// ("1 of 2", "wins to take the match"), `banner_colour`, the winner's
// colour class, empty for none, and `banner_won`; `match_note` ("Round 2
// next") and `lock_line`, why teams, scheme and map stay as they are.
// The Teams panel's: `team_note` ("2 of 10", or "2 of 6" with a player in
// whose game isn't the host's B&T, and between rounds the wins the match
// takes, "First to 2 wins"), `six_teams_only`, whether it is full with those
// six, which a line under the places tells, and its places, `left_places` and
// `right_places`, three each, or as many as its teams past the sixth need
// (`many_places`), the teams in the lobby's order down the left and then the right, each place with whether a team
// is in it, `filled`, or Add your team, `add`, in the first free place while
// the host can add one, its row's `id` ("team-3" for the right column's
// first), what a press on it asks for, `action` (Add your team's opens Add a
// team, a team's shows its controls, "lobby:team:2:open" by its slot,
// until the game started, and none in a game joined), whether it is the
// `open` team, the team's `name`, `line` ("Ewa · 3 worms", or on the
// host's side "B&T bot · 3 worms" for a team its bot plays), `handicap`
// ("+25%", none without one) and `colour` class ("team-0" for red),
// between rounds its `wins` ("1 win"), with `pips` and `pip_0` to `pip_8`,
// "won", "left" or none, while the match takes 1 to 9, and whether it is
// the round's `winner`, and
// `left` and `down`, where Left and Down go from it: down from a column's
// last row, the open team's Colour. The open team's controls under them,
// as Match setup's (match_teams_values): `team_open`, `open_row`, where Up
// goes from its Colour, `open_name`, `open_colour`, `open_worms`,
// `fewest_worms` and `most_worms`, and `open_handicap`; and for a team of the
// host's own, `open_own`: `open_player`, "You" or "B&T bot", and for the
// bot's, `open_bot`, its level `open_difficulty`, with `easiest_level` and
// `hardest_level`, and its `open_personality`. In a game joined, only a
// team of the player's own opens, and only its Colour and Take out show.
// Over the places, while the lobby takes changes (`own_teams_shown`), the
// stepper of how many teams the player plays, `own_teams` ("2"), with
// `fewest_own` and `most_own` at its ends, and `own_sides`, whether each
// starts as a side of its own.
// The Chat panel's: `chat_lines`, the oldest first, each with its `kind`,
// "everyone", "action", "private", to the host, or "sent-private", the
// host's to one player, the `from` it names, none for an action, whose text
// names its sender, whom the host's went `to`, and its `text`; `no_chat`
// while there are none; and
// Say's `typed` line and `say_length`, the most it takes. The Match panel's:
// the scheme's as Match setup's
// (scheme_values), `scheme_action`, `scheme_down` and `scheme_up`, what a press
// of its row, Left and Right ask for, the host's alone, `bt_weapons`, "On" or
// "Off", `bt_action`, what a press of that row asks for, the host's alone,
// `crafting`, "On" or "Off", its `crafting_action`, and `crafting_parts`, the
// parts it gives in words, `sudden_death` with what its window's rows show
// (sudden_death_values) and `sudden_death_action`, `vehicles` with what its
// window's rows show (vehicle_values) and `vehicles_action`, `map_name`, and
// `match_left`, where Left goes from its rows.
// Under the players: the player's ready switch, `ready_on` while its row is
// ready, `ready_takes` while a press turns it over, `ready_flash` while the
// host started and waits for it, in a game joined, and `ready_up`, where Up
// goes from it, the players' last row; `start_on` while the host's START
// starts the game, and `start_line`, what START waits for, or that it can
// start, and in a game joined, that the host started and waits; START's
// `start_text`, `start_hint`, `start_help` and `start_up`, which between
// rounds start the next round or go back to the lobby, `start_long` while
// its words are BACK TO THE LOBBY, which take a smaller size, and the host's
// Back to the lobby under it, `back_shows` until the match is over,
// `back_on` while a press goes back, and `back_help`.
// The password window's, in a game joined: `asks_password` while the host
// asks for the game's password, the box's `password`, `password_time`, the
// seconds left to give it ("28 s left"), empty once they stop, the host's
// `country`, and `hosted_by`, what follows the game's name on the window's
// line (", hosted by Nemo in #PartyTime"); then `password_sent` while the
// password is on its way, which the joining line says.
[[nodiscard]] rmlui::PageValues lobby_values(const LobbyShown& shown);

// The page's model, with no game, and `about`, the name of the lit row,
// empty: the rows set it as they take the focus and empty it as they lose
// it, so the footer tells about the lit row, or else the game. Made once,
// before the page shows.
[[nodiscard]] std::expected<void, std::string> add_lobby_model(rmlui::UI& ui);

// The page shows `shown`: of `values`, what it showed last, only the values
// that changed are set, as the page is shown every frame. With none, as for
// a game just opened, `about` is emptied too, so the footer tells about the
// game until a row is lit.
void show_lobby(rmlui::UI& ui, const LobbyShown& shown, rmlui::PageValues& values);

// The window that asks before leaving the game between rounds shows, or
// goes (`leave_asked`).
void show_leave_question(rmlui::UI& ui, bool shown);

// The host's window over the lobby's panels shows (`map_window` or
// `sudden_death_window`, `vehicles_window`), or with none goes.
void show_lobby_window(rmlui::UI& ui, std::optional<LobbyWindow> window);

// The host's Friends window, over the lobby's panels, shows or goes
// (`friends_window`).
void show_friends_window(rmlui::UI& ui, bool shown);

// The Friends window's rows (`friends`: `id`, `name`, `state`, `action`), and
// the line in place of them with no friend online (`no_friends`).
[[nodiscard]] rmlui::PageValues friends_values(std::span<const steam::Friend> friends);
void show_friends(rmlui::UI& ui, std::span<const steam::Friend> friends);

// The place in the list of the friend whose row was pressed; none for any
// other action.
[[nodiscard]] std::optional<std::size_t> friend_invited(std::string_view action);

// The window that asks the host whether to send away the player `nick`
// shows, or with none goes (`remove_asked`, `remove_title`).
void show_remove_question(rmlui::UI& ui, std::optional<std::string_view> nick);

// The nick of the player whose row asked to be sent away: on the host's
// side, in the lobby, every row but the host's own asks as A or a click
// presses it, "lobby:ask-remove:Ewa". The row names its player, so a press
// means the player it showed, whatever joined or left since. None for
// another action.
[[nodiscard]] std::optional<std::string> player_asked_away(std::string_view action);

// The line in Say, from the field's actions: as the host types it, and as
// Enter sends it. None for another action.
[[nodiscard]] std::optional<std::string> line_typed(std::string_view action);
[[nodiscard]] std::optional<std::string> line_sent(std::string_view action);

// What an action of the password window's asks for: the box's text, as the
// player types it or as Enter in the box sends it, and whether JOIN gives
// it, by Enter or the button.
struct PasswordAction {
    std::optional<std::string> typed;
    bool join = false;
};

// None for another action.
[[nodiscard]] std::optional<PasswordAction> password_action(std::string_view action);

// The seconds the password window shows for `left_ms` left, rounded up as WA.exe's
// join dialog counts them: 30 as the host asks, 1 in the last.
[[nodiscard]] std::int64_t password_seconds(std::int64_t left_ms);

// The slot of the team a press takes back, from its action: in a game
// joined, a team of the player's own. None for another action.
[[nodiscard]] std::optional<std::size_t> team_taken_back(std::string_view action);

// What a Teams control's action asks for: "lobby:" and one of a Teams
// window's (team_step), a team named by its slot. None for another
// action.
[[nodiscard]] std::optional<TeamStep> lobby_team_step(std::string_view action);

}  // namespace wh::app
