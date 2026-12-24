// SPDX-License-Identifier: GPL-3.0-or-later
#include <online/host_game.hh>

#include <online/lobby_start.hh>
#include <online/own_teams.hh>
#include <online/refusal_text.hh>
#include <pages/host_game_page.hh>
#include <pages/lobby_page.hh>
#include <pages/match_setup_page.hh>
#include <pages/sudden_death_rows.hh>
#include <pages/vehicle_rows.hh>
#include <screens/menu_screen.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/assets/maps/map.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/rounds/online_round.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/match_setup/bt_rules.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/network/endpoint.hh>
#include <wh/protocol/lobby/host.hh>
#include <wh/protocol/lobby/invite_link.hh>
#include <wh/protocol/lobby/messages.hh>
#include <wh/protocol/lobby/round_over.hh>
#include <wh/protocol/lobby/version_info.hh>
#include <wh/protocol/wormnet/host_address.hh>
#include <wh/sdl/random.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/crafting.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wh::app {

namespace {

// The name a game is offered, after the player's own.
constexpr std::string_view NAMELESS_PLAYER = "Worm";

// `text` without the spaces at its ends.
std::string_view trimmed(std::string_view text) {
    const std::size_t first = text.find_first_not_of(' ');
    if (first == std::string_view::npos) {
        return {};
    }

    return text.substr(first, text.find_last_not_of(' ') + 1 - first);
}

// The room `place` is, none on the local network.
std::optional<std::string_view> room_of(const HostPlace& place) {
    return place.room ? std::optional<std::string_view>(*place.room) : std::nullopt;
}

// Whether `lobby`'s teams take the host's changes: its lobby is open and
// the game hasn't started.
bool teams_change(const wormnet::HostedLobby* lobby) {
    const protocol::lobby::Host* host = lobby != nullptr ? lobby->lobby() : nullptr;
    return host != nullptr && host->stage() == protocol::lobby::HostStage::LOBBY;
}

// The seed WA.exe picks as a map of the library is set: from the machine's
// `random` bits by the map's table in the game in `game_folder`. None for a map
// file, which has no table.
std::optional<std::uint32_t> picked_seed(const protocol::lobby::HostedMap& map,
                                         const std::filesystem::path& game_folder, std::uint32_t random) {
    if (!map.named) {
        return std::nullopt;
    }

    return match_setup::named_map_seed(filesystem::GameFolder(game_folder), protocol::lobby::map_text(*map.named),
                                       random);
}

std::string offered_name(std::string_view player) {
    const std::string_view name = trimmed(player);
    return std::format("{}'s game", name.empty() ? NAMELESS_PLAYER : name);
}

}  // namespace

HostGame::HostGame(HostingOptions&& hosting, bool wormnat2)
    : hosting_(std::move(hosting))
    , schemes_(std::make_unique<GameSchemes>())
    , wormnat2_(wormnat2) {}

void HostGame::choose_place(const HostPlace& place, std::string_view player, rmlui::UI& ui) {
    place_ = place;
    name_field_ = typed_name_.value_or(offered_name(player));
    show_choices(ui);
}

void HostGame::type_name(std::string_view name) {
    name_field_ = name;
    // A blank field offers the player's name again.
    const std::string_view kept = trimmed(name);
    typed_name_ = kept.empty() ? std::nullopt : std::optional<std::string>(kept);
}

void HostGame::type_password(std::string_view password) { password_ = password; }

void HostGame::choose_wormnat2(bool wormnat2, rmlui::UI& ui) {
    wormnat2_ = wormnat2;
    show_choices(ui);
}

void HostGame::open(std::string_view player, const std::filesystem::path& game_folder,
                    const assets::BuiltinSchemes& builtins, std::uint32_t random, rmlui::UI& ui) {
    if (lobby_) {
        close();
    }

    name_ = typed_name_.value_or(offered_name(player));
    wormnet::HostedLobbyOptions options;
    options.game = {.name = name_,
                    .player = std::string(player),
                    .password = false,
                    .game_at = hosting_.game_at,
                    .local = std::nullopt,
                    .wormnet = std::nullopt};
    if (place_.room) {
        // Hosted directly, the game is listed at this machine's address.
        const auto proxy = wormnet::WormnatProxy{.host = hosting_.proxy, .port = hosting_.proxy_port};
        options.game.wormnet = wormnet::HostedOnWormnet{.host = hosting_.server,
                                                        .port = hosting_.server_port,
                                                        .proxy = wormnat2_ ? std::optional(proxy) : std::nullopt,
                                                        .address = wormnat2_ ? std::string() : own_address(),
                                                        .channel = *place_.room};
    } else {
        options.game.local =
            wormnet::HostedLocally{.answer_at = hosting_.local_answer_at, .announce_at = hosting_.local_announce_at};
    }
    schemes_->use(builtins);
    options.lobby = lobby_start(*schemes_, sdl::random_bits());
    scheme_ = game::MatchScheme(builtins);
    bt_before_mode_.reset();
    rules_before_scheme_.reset();
    bt_at_opening_.reset();
    map_seed_ = picked_seed(options.lobby.map, game_folder, random);
    // A new game has no map file made yet: WORMHEAD keeps no
    // data\current.thm from one game to the next.
    own_map_.reset();
    most_players_ = options.lobby.max_players;
    // An empty field asks no password.
    options.lobby.password = password_.empty() ? std::nullopt : std::optional(password_);
    spdlog::info("the game {} opens {}{}", name_, where(), place_.room && !wormnat2_ ? ", hosted directly" : "");
    lobby_ = std::make_unique<wormnet::HostedLobby>(std::move(options), *schemes_, static_cast<std::int64_t>(now_ms_));
    open_told_ = false;
    failure_told_ = false;
    line_.clear();
    open_team_.reset();
    bots_.clear();
    told_.clear();
    shown_.clear();
    show(ui);
}

void HostGame::type_line(std::string_view line) { line_ = line; }

void HostGame::say_line(std::string_view line, rmlui::UI& ui) {
    line_.clear();
    if (!lobby_) {
        return;
    }

    lobby_->say(line);
    show(ui);
}

std::vector<wormnet::LobbyTeamRow> HostGame::teams() const {
    return lobby_ ? lobby_->teams() : std::vector<wormnet::LobbyTeamRow>();
}

std::size_t HostGame::team_slots() const { return lobby_ ? lobby_->team_slots() : protocol::lobby::TEAM_SLOTS; }

std::optional<std::size_t> HostGame::bring_team(std::size_t place, const assets::Team& team, rmlui::UI& ui) {
    const std::optional<std::size_t> brought =
        lobby_ ? lobby_->bring_team(place, assets::loaded_team(team)) : std::nullopt;
    if (!brought) {
        spdlog::debug("the game {} takes no team from place {} of the team file", name_, place);
        return std::nullopt;
    }

    const std::vector<wormnet::LobbyTeamRow> teams = lobby_->teams();
    const wormnet::LobbyTeamRow& in = teams.at(*brought);
    if (const auto step = step_to_own_side(teams, in.name)) {
        lobby_->step_colour(in.slot, *step);
    }

    show(ui);
    spdlog::info("the team {} goes into the game {}", in.name, name_);
    return brought;
}

bool HostGame::holds_team(const assets::Team& team) const {
    return std::ranges::contains(teams(), team_name(team), &wormnet::LobbyTeamRow::name);
}

void HostGame::drop_team(rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return;
    }

    const auto last = last_own_team(lobby_->teams(), host_nick());
    if (!last || !lobby_->take_out_team(last->slot)) {
        return;
    }

    spdlog::info("the team {} leaves the game {}", last->name, name_);
    show(ui);
}

std::optional<std::string> HostGame::open_team(std::size_t slot, rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return std::nullopt;
    }

    const std::vector<wormnet::LobbyTeamRow> teams = this->teams();
    const auto pressed = std::ranges::find(teams, slot, &wormnet::LobbyTeamRow::slot);
    if (pressed == teams.end()) {
        return std::nullopt;
    }

    // A press on the open team's row puts its controls away.
    const bool was_open = open_team_ == pressed->name;
    open_team_ = was_open ? std::nullopt : std::optional(pressed->name);
    show(ui);
    return was_open ? std::nullopt : std::optional(std::string(OPEN_TEAM_COLOUR_ID));
}

void HostGame::step_colour(std::int32_t step, rmlui::UI& ui) {
    if (const auto open = opened_team(); open && lobby_->step_colour(open->slot, step)) {
        show(ui);
    }
}

void HostGame::step_worms(std::int32_t step, rmlui::UI& ui) {
    if (const auto open = opened_team(); open && lobby_->step_worms(open->slot, step)) {
        show(ui);
    }
}

void HostGame::step_handicap(std::int32_t step, rmlui::UI& ui) {
    if (const auto open = opened_team(); open && lobby_->step_handicap(open->slot, step)) {
        show(ui);
    }
}

void HostGame::step_player(rmlui::UI& ui) {
    const auto open = opened_own_team();
    if (!open) {
        return;
    }

    bots_.step_player(open->name);
    spdlog::info("the bot {} the team {} in the game {}", bots_.bot(open->name) ? "plays" : "leaves", open->name,
                 name_);
    lobby_->say(bots_.tell(open->name));
    show(ui);
}

void HostGame::step_difficulty(std::int32_t step, rmlui::UI& ui) {
    const auto open = opened_own_team();
    if (open && bots_.step_level(open->name, step > 0 ? match_setup::StepWay::UP : match_setup::StepWay::DOWN)) {
        show(ui);
    }
}

void HostGame::step_personality(std::int32_t step, rmlui::UI& ui) {
    const auto open = opened_own_team();
    if (open && bots_.step_personality(open->name, step > 0 ? match_setup::StepWay::UP : match_setup::StepWay::DOWN)) {
        show(ui);
    }
}

BotTeams HostGame::round_bots() const {
    const wormnet::LobbyRound* const played = round();
    return played != nullptr ? bots_.round_teams(played->choices, lobby_->teams()) : BotTeams{};
}

std::string HostGame::host_nick() const {
    const std::vector<wormnet::LobbyPlayer> players = lobby_->players();
    const auto host = std::ranges::find(players, true, &wormnet::LobbyPlayer::host);
    return host == players.end() ? std::string() : host->nick;
}

void HostGame::tell_newcomers() {
    std::vector<std::string> nicks;
    for (const wormnet::LobbyPlayer& player : lobby_->players()) {
        nicks.push_back(player.nick);
    }

    const bool came =
        std::ranges::any_of(nicks, [this](const std::string& nick) { return !std::ranges::contains(told_, nick); });
    told_ = std::move(nicks);
    if (const auto line = bots_.tell_newcomer(); came && line) {
        lobby_->say(*line);
    }
}

std::optional<std::string> HostGame::take_out_team(rmlui::UI& ui) {
    const auto open = opened_team();
    if (!open || !lobby_->take_out_team(open->slot)) {
        return std::nullopt;
    }

    spdlog::info("the team {} leaves the game {}", open->name, name_);
    open_team_.reset();
    show(ui);
    return lobby_team_id(open->place);
}

std::vector<std::string> HostGame::removable_players() const {
    std::vector<std::string> nicks;
    if (!teams_change(lobby_.get())) {
        return nicks;
    }

    for (const wormnet::LobbyPlayer& player : lobby_->players()) {
        if (!player.host) {
            nicks.push_back(player.nick);
        }
    }

    return nicks;
}

void HostGame::remove_player(std::string_view nick, rmlui::UI& ui) {
    if (!lobby_ || !lobby_->kick(nick)) {
        return;
    }

    spdlog::info("{} is sent away from the game {}", nick, name_);
    show(ui);
}

std::optional<HostGame::OpenTeam> HostGame::opened_team() const {
    // Once the game started, no team changes, so none shows its controls.
    if (!open_team_ || !teams_change(lobby_.get())) {
        return std::nullopt;
    }

    const std::vector<wormnet::LobbyTeamRow> teams = lobby_->teams();
    const auto open = std::ranges::find(teams, *open_team_, &wormnet::LobbyTeamRow::name);
    if (open == teams.end()) {
        return std::nullopt;
    }

    return OpenTeam{.name = open->name, .slot = open->slot, .place = static_cast<std::size_t>(open - teams.begin())};
}

std::optional<HostGame::OpenTeam> HostGame::opened_own_team() const {
    std::optional<OpenTeam> open = opened_team();
    if (open && lobby_->teams().at(open->place).owner != host_nick()) {
        open.reset();
    }

    return open;
}

void HostGame::press_ready(rmlui::UI& ui) {
    if (lobby_ && lobby_->press_ready()) {
        show(ui);
    }
}

void HostGame::choose_library_map(const game::LibraryMap& map, rmlui::UI& ui) {
    protocol::lobby::Host* const host = teams_change(lobby_.get()) ? lobby_->lobby() : nullptr;
    if (host == nullptr) {
        return;
    }

    host->set_map(hosted_library_map(map.name));
    map_seed_ = map.seed;
    // The host's own map stays the last one it made, as WA.exe's named pick
    // leaves data\current.thm alone.
    spdlog::info("the game {} plays on the library's {}", name_, map.name);
    show(ui);
}

void HostGame::send_scheme() {
    const auto bytes = scheme_.bytes();
    protocol::lobby::HostedScheme scheme{.builtin = scheme_.builtin(), .modified = scheme_.stepped()};
    std::ranges::copy(bytes, scheme.body.begin());
    // Older games lack the extended options, so a scheme that sets any of them
    // plays only where this machine's version does.
    const auto defaults = schemes_->default_extended();
    if (!std::ranges::equal(std::span(bytes).subspan(protocol::lobby::SCHEME_EXTENDED_OFFSET), defaults)) {
        scheme.oldest_version = protocol::lobby::LOGIC_VERSION;
    }

    lobby_->lobby()->set_scheme(scheme);
    spdlog::info("the game {} plays by the scheme {}", name_, scheme_.name());
}

void HostGame::set_bt_choice(sim::setup::BtChoice choice) {
    // WA's rules are no bytes.
    choice.on =
        choice.weapons || choice.crafting.on || choice.vehicles.any() || choice.sudden_death != sim::SuddenDeathRule{};
    lobby_->set_bt_rules(choice.on ? match_setup::bt_rules_bytes(choice) : std::vector<std::uint8_t>{});
}

std::vector<std::string> HostGame::step_scheme(const assets::BuiltinSchemes& builtins, match_setup::StepWay way,
                                               std::span<const game::UserScheme> files, const sim::setup::BtChoice& own,
                                               rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return {};
    }

    std::vector<std::string> passed = scheme_.step(builtins, way, files);
    send_scheme();
    follow_scheme(own);
    show(ui);
    return passed;
}

void HostGame::follow_scheme(const sim::setup::BtChoice& own) {
    const sim::setup::BtChoice now = lobby_->bt_choice();
    const std::optional<sim::setup::BtChoice> brought = scheme_.brought_rules();
    if (!brought && !bt_before_mode_) {
        return;
    }

    // What starts sudden death is the lobby's own, whatever the scheme, and so
    // are crafting and the vehicles; but one of B&T's schemes brings them, until
    // the host steps past it.
    sim::setup::BtChoice kept = now;
    if (brought && scheme_.bt_scheme()) {
        kept = *brought;
        if (!rules_before_scheme_) {
            rules_before_scheme_ = now;
        }
    } else if (const auto before = std::exchange(rules_before_scheme_, std::nullopt)) {
        kept = *before;
    }

    sim::setup::BtChoice choice;
    if (brought) {
        if (!bt_before_mode_) {
            bt_before_mode_ = now.on && now.weapons;
        }

        choice = *brought;
    } else {
        const bool on = std::exchange(bt_before_mode_, std::nullopt).value_or(false);
        choice = on ? own : sim::setup::BtChoice{};
        choice.weapons = on;
    }

    choice.sudden_death = kept.sudden_death;
    choice.crafting = kept.crafting;
    choice.vehicles = kept.vehicles;
    set_bt_choice(choice);
}

void HostGame::play_match_setup(const game::MatchScheme& scheme, const sim::setup::BtChoice& choice, rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return;
    }

    scheme_ = scheme;
    bt_before_mode_ = scheme_.brought_rules() ? std::optional(false) : std::nullopt;
    rules_before_scheme_ = scheme_.bt_scheme() ? std::optional(sim::setup::BtChoice{}) : std::nullopt;
    send_scheme();
    sim::setup::BtChoice rules = choice;
    rules.weapons = rules.on && rules.weapons;
    set_bt_choice(rules);
    show(ui);
}

void HostGame::switch_bt_weapons(const sim::setup::BtChoice& choice, rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return;
    }

    const sim::setup::BtChoice now = lobby_->bt_choice();
    const bool on = !(now.on && now.weapons);
    // A scheme of B&T's and one of Worms 2's modes have their own stock of them.
    sim::setup::BtChoice rules = on ? scheme_.brought_rules().value_or(choice) : sim::setup::BtChoice{};
    rules.weapons = on;
    rules.sudden_death = now.sudden_death;
    rules.crafting = now.crafting;
    rules.vehicles = now.vehicles;
    spdlog::info("the game {} plays {} Bait & Tackle's weapons", name_, on ? "with" : "without");
    play_by(rules, ui);
}

void HostGame::step_sudden_death(const SuddenDeathStep& step, rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return;
    }

    sim::setup::BtChoice rules = lobby_->bt_choice();
    rules.weapons = rules.on && rules.weapons;
    rules.sudden_death = stepped(rules.sudden_death, step);
    if (rules_before_scheme_) {
        rules_before_scheme_->sudden_death = rules.sudden_death;
    }

    spdlog::info("the game {} starts sudden death by: {}", name_, sudden_death_text(rules.sudden_death));
    play_by(rules, ui);
}

void HostGame::play_by(const sim::setup::BtChoice& rules, rmlui::UI& ui) {
    set_bt_choice(rules);
    show(ui);
}

void HostGame::switch_crafting(const sim::CraftingSetup& crafting, rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return;
    }

    sim::setup::BtChoice rules = lobby_->bt_choice();
    // WA's rules have none of Bait & Tackle's weapons.
    rules.weapons = rules.on && rules.weapons;
    const bool on = !rules.crafting.on;
    rules.crafting = on ? crafting : sim::CraftingSetup{};
    rules.crafting.on = on;
    if (rules_before_scheme_) {
        rules_before_scheme_->crafting = rules.crafting;
    }

    spdlog::info("the game {} plays {} crafting", name_, on ? "with" : "without");
    play_by(rules, ui);
}

void HostGame::change_vehicles(std::string_view action, rmlui::UI& ui) {
    if (!teams_change(lobby_.get())) {
        return;
    }

    sim::setup::BtChoice rules = lobby_->bt_choice();
    const auto after = vehicles_after(rules.vehicles, action);
    if (!after) {
        return;
    }

    rules.weapons = rules.on && rules.weapons;
    rules.vehicles = *after;
    if (rules_before_scheme_) {
        rules_before_scheme_->vehicles = rules.vehicles;
    }

    spdlog::info("the game {} has on its map: {}", name_, vehicles_text(rules.vehicles));
    play_by(rules, ui);
}

void HostGame::choose_own_map(const game::MapFile& map, std::optional<std::uint32_t> rolling_seed, rmlui::UI& ui) {
    protocol::lobby::Host* const host = teams_change(lobby_.get()) ? lobby_->lobby() : nullptr;
    if (host == nullptr) {
        return;
    }

    // WA.exe's host reads the file back for the version. One that doesn't read,
    // as the game refuses its header, is not sent.
    const auto read = assets::read_thm(map.thm);
    if (!read) {
        spdlog::warn("the game {} keeps its map: the host's own doesn't read as a map file", name_);
        return;
    }

    const std::int32_t oldest = assets::oldest_map_version(*read);
    host->set_map(
        protocol::lobby::HostedMap{.named = std::nullopt, .file = map.thm, .oldest_version = oldest, .fallback = {}});
    if (read->type == assets::ThmType::PNG) {
        spdlog::info("the game {} plays on the host's own picture map, for logic version {} and up", name_, oldest);
    } else {
        spdlog::info("the game {} plays on the host's own map seeded with {}, for logic version {} and up", name_,
                     read->header.seed, oldest);
    }
    // The Map editor leaves the rolling seed as it was.
    if (rolling_seed) {
        map_seed_ = rolling_seed;
    }

    own_map_ = map;
    show(ui);
}

std::string HostGame::map_name() const { return lobby_ ? lobby_->map_name() : std::string(); }

void HostGame::start(const std::filesystem::path& game_folder, std::uint32_t random, rmlui::UI& ui) {
    if (!lobby_) {
        return;
    }

    // Between rounds, START is the end screen's start of the next round,
    // and the match-over screen's back to the lobby.
    switch (lobby_->stage()) {
    case protocol::lobby::HostStage::END_SCREEN:
        if (lobby_->start_next_round()) {
            spdlog::info("the game {} starts round {}", name_, lobby_->played_rounds().count + 1);
            show(ui);
        }
        return;
    case protocol::lobby::HostStage::MATCH_OVER:
        back_to_lobby(game_folder, random, ui);
        return;
    case protocol::lobby::HostStage::LOBBY:
    case protocol::lobby::HostStage::PLAYING:
    case protocol::lobby::HostStage::ENDED:
        break;
    }

    // Only an open lobby can start.
    const protocol::lobby::Host* const host = lobby_->lobby();
    if (host == nullptr || !lobby_->start_state().startable) {
        return;
    }

    // A map of the library has the seed picked as it was set, and a new
    // random map the rolling seed it left; another map file takes the
    // random bits.
    const std::uint32_t seed = map_seed_.value_or(random);
    if (lobby_->start(seed)) {
        map_seed_.reset();
        spdlog::info("the game {} starts", name_);
        show(ui);
    }
}

void HostGame::back_to_lobby(const std::filesystem::path& game_folder, std::uint32_t random, rmlui::UI& ui) {
    if (!lobby_ || !lobby_->back_to_lobby()) {
        return;
    }

    // The lobby's map plays again, on a seed of its own.
    if (const protocol::lobby::Host* const host = lobby_->lobby(); host != nullptr) {
        map_seed_ = picked_seed(host->map(), game_folder, random);
    }

    spdlog::info("the game {} goes back to the lobby", name_);
    // The end screen's Back to the lobby goes with the end screen: START
    // takes the focus.
    const bool back_lit = MenuScreen::focused(ui) == BACK_TO_LOBBY_ID;
    show(ui);
    if (back_lit) {
        ui.refresh();
        if (!MenuScreen::focus(ui, START_ID)) {
            spdlog::warn("the lobby's START takes no focus");
        }
    }
}

std::optional<Toast::Words> HostGame::follow(rmlui::UI& ui, bool kept, std::uint64_t now_ms) {
    now_ms_ = now_ms;
    const auto now = static_cast<std::int64_t>(now_ms);
    if (lobby_ && !kept) {
        close();
    }

    for (const std::unique_ptr<wormnet::HostedLobby>& closing : closing_) {
        closing->update(now);
    }
    std::erase_if(closing_, [](const std::unique_ptr<wormnet::HostedLobby>& closing) {
        return !closing->game().telling_wormnet();
    });

    if (!lobby_) {
        return std::nullopt;
    }

    lobby_->update(now);
    if (const auto on = bt_at_opening_; on && teams_change(lobby_.get())) {
        bt_at_opening_.reset();
        switch_bt_weapons(*on, ui);
    }

    tell_newcomers();
    // While a round plays, its page is set aside: round_played() shows it
    // again.
    if (round() == nullptr) {
        show(ui);
    }

    std::optional<Toast::Words> said = tell_refused();
    const wormnet::HostedGame& game = lobby_->game();
    // A game on the local network alone is open from the frame it is hosted.
    if (game.status() == wormnet::HostedStatus::OPEN && !std::exchange(open_told_, true)) {
        const std::string_view address = game.listed_address();
        spdlog::info("the game {} is open {}{}{}", name_, where(), address.empty() ? "" : " at ", address);
    }

    if (game.status() != wormnet::HostedStatus::FAILED || std::exchange(failure_told_, true)) {
        return said;
    }

    const std::string reason = hosted_error_text(game.error(), game.server_message());
    spdlog::warn("the game {} didn't open: {}", name_, reason);
    return Toast::Words{.heading = "Your game didn't open", .name = name_, .reason = reason};
}

std::optional<Toast::Words> HostGame::round_played(const game::OnlineRoundEnd& end, rmlui::UI& ui) {
    if (round() == nullptr) {
        return std::nullopt;
    }

    lobby_->round_played(end.over, end.rolling_seed, static_cast<std::int64_t>(now_ms_));
    if (end.over.end != protocol::lobby::RoundEnd::UNFINISHED) {
        spdlog::info("a round of the game {} is played", name_);
        show(ui);
        return std::nullopt;
    }

    spdlog::info("a round of the game {} didn't end", name_);
    close();
    return Toast::Words{.heading = "Your game closed", .name = name_, .reason = "The match ended."};
}

std::optional<Toast::Words> HostGame::round_refused(std::string&& reason, rmlui::UI& ui) {
    std::optional<Toast::Words> said = round_played({}, ui);
    if (said) {
        spdlog::info("the game {} closed as its round couldn't be played: {}", name_, reason);
        said->reason = std::move(reason);
    }

    return said;
}

std::optional<Toast::Words> HostGame::tell_refused() {
    std::optional<Toast::Words> said;
    const std::vector<wormnet::LobbyRefusal> refusals = lobby_->take_refused();
    if (refusals.empty()) {
        return said;
    }

    // A lobby that turned players away is open: its host's row is there.
    const std::string host = lobby_->players().front().nick;
    for (const wormnet::LobbyRefusal& refused : refusals) {
        const std::string reason = refusal_text(refused, host, place_.room.has_value());
        spdlog::info("{} at {} couldn't join the game {}: {}", refused.nick.empty() ? "a player" : refused.nick,
                     refused.address, name_, reason);
        said = Toast::Words{.heading = "A player couldn't join",
                            .name = refused.nick.empty() ? refused.address : refused.nick,
                            .reason = reason};
    }

    return said;
}

std::string HostGame::invite() const {
    const auto link = lobby_ ? lobby_->game().invite() : std::nullopt;
    return link ? protocol::lobby::link_text(*link) : std::string();
}

bool HostGame::between_rounds() const {
    const protocol::lobby::HostStage stage = lobby_ ? lobby_->stage() : protocol::lobby::HostStage::LOBBY;
    return stage == protocol::lobby::HostStage::END_SCREEN || stage == protocol::lobby::HostStage::MATCH_OVER;
}

void HostGame::show(rmlui::UI& ui) {
    const wormnet::HostedGame& game = lobby_->game();
    const std::vector<wormnet::LobbyPlayer> players = lobby_->players();
    const std::vector<wormnet::LobbyTeamRow> teams = lobby_->teams();
    const std::vector<wormnet::LobbyChatLine> chat = lobby_->chat();
    const std::string map = lobby_->map_name();
    const bool can_add = teams_change(lobby_.get());
    const std::string host = host_nick();
    bots_.keep(teams, host);
    std::vector<std::optional<BotTeam>> bots;
    bots.reserve(teams.size());
    for (const wormnet::LobbyTeamRow& team : teams) {
        bots.push_back(bots_.bot(team.name));
    }

    // A team gone from the lobby shows its controls no more.
    const std::optional<OpenTeam> open = opened_team();
    const bool open_team_left = open_team_.has_value() && !open;
    if (open) {
        open_place_ = open->place;
    } else {
        open_team_.reset();
    }

    const protocol::lobby::HostStage stage = lobby_->stage();
    std::optional<LobbyRounds> rounds;
    if (between_rounds()) {
        rounds = LobbyRounds{.match_over = stage == protocol::lobby::HostStage::MATCH_OVER,
                             .played = lobby_->played_rounds(),
                             .can_go_back = lobby_->can_go_back_to_lobby(),
                             .too_old = lobby_->too_old_to_go_back(),
                             .ready_takes = lobby_->ready_takes(),
                             .can_start = lobby_->can_start_next_round(),
                             .next_round_shows = lobby_->next_round_shows()};
    }

    const sim::setup::BtChoice bt = lobby_->bt_choice();
    const LobbyShown shown{.name = name_,
                           .room = room_of(place_),
                           .host = game.nick(),
                           .players = players,
                           .teams = teams,
                           .team_slots = team_slots(),
                           .can_add = can_add,
                           .own_teams = count_own_teams(teams, host),
                           .chat = chat,
                           .scheme = lobby_->scheme(),
                           .scheme_name = scheme_.name(),
                           .map = map,
                           .bt_weapons = bt.on && bt.weapons,
                           .sudden_death = bt.sudden_death,
                           .crafting = bt.crafting,
                           .vehicles = bt.vehicles,
                           .side = LobbyHosting{.status = game.status(),
                                                .error = game.error(),
                                                .server_message = game.server_message(),
                                                .proxy_lost = game.proxy_lost(),
                                                .listed_at = game.listed_address(),
                                                .can_invite = game.invite().has_value(),
                                                .most_players = most_players_,
                                                .open_team = open ? std::optional(open->place) : std::nullopt,
                                                .bots = bots,
                                                .typed = line_,
                                                .start = lobby_->start_state(),
                                                .stage = stage},
                           .rounds = rounds};
    show_lobby(ui, shown, shown_);
    // On an end screen with too few sides left for the next round, the
    // host's ready switch and START go: Back to the lobby takes the focus.
    const std::string lit = MenuScreen::focused(ui);
    if (rounds && !rounds->match_over && !rounds->next_round_shows && (lit == READY_ID || lit == START_ID)) {
        ui.refresh();
        if (!MenuScreen::focus(ui, BACK_TO_LOBBY_ID)) {
            spdlog::warn("the lobby's Back to the lobby takes no focus");
        }
    }

    // Its player took it back, or left, while one of its controls was lit:
    // the place it left takes the focus, or the last row.
    if (open_team_left) {
        light_place_left(ui, open_place_, lobby_team_rows(shown));
    }
}

void HostGame::show_choices(rmlui::UI& ui) {
    show_host_game(ui, {.room = room_of(place_),
                        .name = name_field_,
                        .password = password_,
                        .wormnat2 = wormnat2_,
                        .port = hosting_.game_at.port});
}

std::string HostGame::own_address() const {
    if (!hosting_.own_addresses || !hosting_.own_addresses->done()) {
        return {};
    }

    const std::optional<std::uint32_t> own = protocol::wormnet::hosting_address(hosting_.own_addresses->addresses());
    return own ? network::address_text(*own) : std::string();
}

std::string HostGame::where() const {
    return place_.room ? std::format("in {}", *place_.room) : std::string("on the local network");
}

void HostGame::close() {
    spdlog::info("the game {} closes", name_);
    lobby_->close();
    closing_.push_back(std::move(lobby_));
}

}  // namespace wh::app
