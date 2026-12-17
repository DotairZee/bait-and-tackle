// SPDX-License-Identifier: GPL-3.0-or-later
// wh::match_setup::mission_request and a mission's replay header: a made-up
// mission on a game folder these tests write (support/synthetic_game.hh),
// and on the installed game (WA_GAME_DIR, not on CI) every training lesson
// and mission set up from its .wam file, its header written as WA.exe writes
// a mission's and read back, and the match set up from the header starting
// with the same checksum as the one set up from the file.
#include <wh/assets/game_files/mission.hh>
#include <wh/assets/game_files/team.hh>
#include <wh/assets/text/language.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/match_land.hh>
#include <wh/match_setup/match_setup.hh>
#include <wh/match_setup/mission_request.hh>
#include <wh/match_setup/replay_map.hh>
#include <wh/match_setup/replay_request.hh>
#include <wh/protocol/wagame.hh>
#include <wh/protocol/wagame_header.hh>

#include <support/builtin_schemes_program.hh>
#include <support/installed_schemes.hh>
#include <support/synthetic_game.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace assets = wh::assets;
namespace wagame = wh::protocol::wagame;
using wh::filesystem::GameFolder;
using wh::match_setup::GfxArchive;
using wh::match_setup::MissionChoices;
using wh::match_setup::test::SyntheticGame;
using wh::sim::setup::SetupBlocker;

namespace {

constexpr std::int32_t LAST_FILE_NUMBER = 40;

assets::Team player_team() {
    assets::Team team;
    team.name = assets::make_team_name("Lessons");
    team.speech_bank = assets::make_team_path("English");
    team.speech_bank_built_in = 1;
    team.fanfare = assets::make_team_path("Fanfare3");
    team.fanfare_built_in = 0;
    team.grave = 2;
    return team;
}

MissionChoices choices_for(assets::MissionKind kind, assets::MissionFile file) {
    return {.kind = kind,
            .file = std::move(file),
            .human = {.team = player_team(),
                      .store_index = 0,
                      .alliance = 0,
                      .worm_count = 1,
                      .handicap = 0,
                      .player = std::nullopt},
            .text = [](assets::LanguageString id) { return std::string(assets::language_key(id)); },
            .speech_bank = "English",
            .rolling_seed = 0x1234567,
            .host = {}};
}

// A sequence line the lesson's language gives as too long to show.
constexpr assets::LanguageString LONG_LINE = assets::LanguageString::EVENTTEXT_5;

std::string made_text(assets::LanguageString id) {
    return id == LONG_LINE ? std::string(assets::SEQUENCE_TEXT_LIMIT, 'x') : std::string(assets::language_key(id));
}

assets::MissionWorm placed_worm(std::uint16_t energy, std::int32_t x) {
    return {.energy = energy,
            .disease_points = 0,
            .artillery_mode = 0,
            .place_worm = 1,
            .x = x,
            .y = 250,
            .fixed_weapon = wh::ids::Weapon::NONE,
            .action_radius = 0,
            .vital = 0};
}

// A mission of every kind of entry: the player's two worms, one placed, and
// two computer teams, one with a speech bank of its own.
assets::MissionFile made_mission() {
    assets::MissionFile file;
    file.teams_in_mission = 3;
    file.human_worm_count = 2;
    file.human_weapons.ammo = {{.kind = wh::ids::Weapon::GRENADE, .value = -1}};
    file.human_worms = {placed_worm(62, 100), assets::MissionWorm{}};

    assets::CpuTeam cpu;
    cpu.skill = 50;
    cpu.alliance = 1;
    cpu.sound_bank = "Russian";
    cpu.worm_count = 1;
    cpu.mission_vital = true;
    cpu.name = assets::LanguageString::TEAMNAME0;
    cpu.worm_names = {assets::LanguageString::TEAMNAME1};
    cpu.weapons.alliance = 1;
    cpu.worms = {placed_worm(80, 500)};
    cpu.worms[0].fixed_weapon = wh::ids::Weapon::BAZOOKA;
    cpu.worms[0].action_radius = 300;
    assets::CpuTeam second = cpu;
    second.sound_bank.reset();
    second.mission_vital = false;
    second.alliance = 2;
    second.weapons.alliance = 2;
    second.worms = {assets::MissionWorm{}};
    file.cpu_teams = {cpu, second};

    file.overrides.wind = std::int8_t{-1};
    file.overrides.fixed_wind = 0xFFDD;
    file.overrides.friction_percent = std::uint8_t{96};
    file.overrides.random_seed = 4321U;
    file.overrides.winning_condition = 0;
    file.events = {
        {.turn = 0, .code = assets::EventCode::PLACE_MINE, .payload = assets::PlaceObject{.x = 300, .y = 10}},
        {.turn = 0,
         .code = assets::EventCode::PLACE_WEAPON_CRATE,
         .payload = assets::PlaceWeaponCrate{.x = 200, .y = 10, .contents = wh::ids::Weapon::GRENADE, .vital = true}},
        {.turn = 1,
         .code = assets::EventCode::PLACE_HEALTH_CRATE,
         .payload = assets::PlaceHealthCrate{.x = 250, .y = 10, .health = 20, .marked = true}},
        {.turn = 2,
         .code = assets::EventCode::PLACE_TARGET,
         .payload = assets::PlaceTarget{.x = 400, .y = 100, .target_type = 1, .on_ground = true}},
        {.turn = 3,
         .code = assets::EventCode::SHOW_TEXT,
         .payload = assets::ShowText{.text = assets::LanguageString::EVENTTEXT_1}},
        {.turn = 4, .code = assets::EventCode::JUMP_TO_TURN, .payload = assets::JumpToTurn{.turn = 2}},
        {.turn = 5, .code = assets::EventCode::END_ROUND, .payload = std::monostate{}},
    };
    file.sequence = {
        {.code = assets::EventCode::SHOW_TEXT,
         .payload = assets::ShowText{.text = assets::LanguageString::EVENTTEXT_1}},
        {.code = assets::EventCode::SHOW_TEXT, .payload = assets::ShowText{.text = LONG_LINE}},
        {.code = assets::EventCode::UNKNOWN_16, .payload = std::monostate{}},
    };
    file.description_name = 1;
    return file;
}

// A game folder with the primary archive, the water archive, the named maps'
// theme and the picture of training lesson 1 and of mission 1.
void install(const SyntheticGame& game) {
    game.archive("DATA\\Gfx\\Gfx.dir", wh::match_setup::test::gfx_records());
    game.archive("DATA\\Gfx\\Water.dir", {});
    game.archive(assets::named_map_theme_directory() + "\\Level.dir", assets::test::level_records());
    const auto picture =
        assets::test::img_file(640, 400, {{110, 70, 30}, {1, 2, 3}},
                               [](std::uint16_t, std::uint16_t y) { return static_cast<std::uint8_t>(y >= 300); });

    for (const assets::MissionKind kind : {assets::MissionKind::TRAINING, assets::MissionKind::MISSION}) {
        game.write(assets::mission_picture_path(assets::DEFAULT_DATA_ROOT, assets::mission_picture(kind, 1, 33, false)),
                   picture);
    }
}

MissionChoices made_choices(assets::MissionKind kind, assets::MissionFile file) {
    MissionChoices choices = choices_for(kind, std::move(file));
    choices.text = made_text;
    return choices;
}

}  // namespace

TEST_CASE("a mission's request is its offline match with the file's teams, settings and queues", "[mission request]") {
    const auto live = wh::match_setup::mission_request(made_choices(assets::MissionKind::TRAINING, made_mission()),
                                                       assets::test::made_builtin_schemes());
    REQUIRE(live.has_value());
    const wh::sim::setup::MatchRequest& request = live->request;
    CHECK(std::get<assets::NumberedMap>(live->land) ==
          assets::NumberedMap{.training = true, .number = 1, .picture = {}, .rolling_seed = 0, .cavern = false});
    CHECK(request.map.descriptor_kind == wh::sim::MapKind::NUMBER_4);
    CHECK(request.map.number == 1);
    CHECK(request.builtin_scheme == -1);

    // The computer teams after the player's, as WA.exe gives them.
    REQUIRE(request.teams[0].has_value());
    CHECK(request.teams[0].value().alliance == 0);
    CHECK(request.teams[0].value().worm_count == 2);
    REQUIRE(request.teams[1].has_value());
    CHECK(request.teams[1].value().player == -50);
    CHECK(request.teams[1].value().passive == 1);
    CHECK(request.teams[1].value().speech_bank == std::vector<std::uint8_t>{'R', 'u', 's', 's', 'i', 'a', 'n'});
    CHECK(std::get<std::vector<std::uint8_t>>(request.teams[1].value().worm_names[1]).empty());
    REQUIRE(request.teams[2].has_value());
    CHECK(request.teams[2].value().passive == 0);
    CHECK(request.teams[2].value().speech_bank == std::vector<std::uint8_t>{'E', 'n', 'g', 'l', 'i', 's', 'h'});

    REQUIRE(request.mission.has_value());
    const wh::sim::setup::MissionChoice& mission = request.mission.value();
    CHECK(mission.match_seed == 4321);
    CHECK(mission.fixed_wind);
    CHECK(mission.max_wind == -35);
    CHECK(mission.friction_percent == 96);
    CHECK(mission.worms[0][0].health == 62);
    CHECK(mission.worms[0][0].start_x == 100);
    CHECK(mission.worms[0][1].has_start == 0);
    CHECK(mission.worms[0][1].start_x == 0);
    CHECK(mission.worms[1][0].action_radius == 300);
    // A training lesson takes Skip Go and Surrender away only when its file says so.
    CHECK(mission.alliances[0].ammo[static_cast<std::size_t>(std::to_underlying(wh::ids::Weapon::GRENADE))] == -1);
    REQUIRE(mission.events.size() == 7);
    CHECK(mission.events[4].payload[0] != 0);
    // The line too long to show is dropped.
    REQUIRE(mission.steps.size() == 2);
    CHECK(mission.steps[1].code == wh::sim::ScriptCode::WAIT_FOR_TARGETS);

    assets::MissionFile lesson = made_mission();
    lesson.training_removes_skip_and_surrender = true;
    const auto trained = wh::match_setup::mission_request(made_choices(assets::MissionKind::TRAINING, lesson),
                                                          assets::test::made_builtin_schemes());
    REQUIRE(trained.has_value());
    for (const wh::ids::Weapon kind : {wh::ids::Weapon::SKIP_GO, wh::ids::Weapon::SURRENDER}) {
        CHECK(trained->request.mission.value().alliances[0].ammo[static_cast<std::size_t>(std::to_underlying(kind))] ==
              0);
    }

    // A mission's map is the missions' numbering, and the free wind its byte.
    assets::MissionFile free = made_mission();
    free.overrides.wind = std::int8_t{40};
    free.overrides.friction_percent.reset();
    const auto mission_live = wh::match_setup::mission_request(made_choices(assets::MissionKind::MISSION, free),
                                                               assets::test::made_builtin_schemes());
    REQUIRE(mission_live.has_value());
    CHECK(mission_live->request.map.descriptor_kind == wh::sim::MapKind::NUMBER_3);
    CHECK_FALSE(mission_live->request.mission.value().fixed_wind);
    CHECK(mission_live->request.mission.value().max_wind == 40);
    CHECK_FALSE(std::get<assets::NumberedMap>(mission_live->land).training);
}

TEST_CASE("a mission's request stops at a computer team as the player's or a team past WA.exe's tables",
          "[mission request]") {
    MissionChoices computer = made_choices(assets::MissionKind::MISSION, made_mission());
    computer.human.team.cpu_level = 1;
    CHECK(wh::match_setup::mission_request(computer, assets::test::made_builtin_schemes()).error().blocker ==
          SetupBlocker::COMPUTER_TEAM);

    assets::MissionFile far = made_mission();
    far.cpu_teams[0].alliance = 6;
    CHECK(wh::match_setup::mission_request(made_choices(assets::MissionKind::MISSION, far),
                                           assets::test::made_builtin_schemes())
              .error()
              .blocker == SetupBlocker::UNPORTED);
}

TEST_CASE("a made-up mission sets up the same from its file and from its replay's header", "[mission request]") {
    const SyntheticGame game;
    install(game);

    for (const assets::MissionKind kind : {assets::MissionKind::TRAINING, assets::MissionKind::MISSION}) {
        CAPTURE(kind);
        const auto live =
            wh::match_setup::mission_request(made_choices(kind, made_mission()), assets::test::made_builtin_schemes());
        REQUIRE(live.has_value());
        const auto set_up = wh::match_setup::set_up_match(live->request, live->land, game.folder(), GfxArchive::GFX);
        const std::string set_up_outcome =
            set_up ? std::string("set up") : std::format("stops: {}", set_up.error().detail);
        INFO(set_up_outcome);
        REQUIRE(set_up.has_value());

        const wagame::Header header = wh::match_setup::header_from_request(live->request, 0x6000'0000);
        auto again =
            wh::match_setup::request_from_header(header, live->request.host, assets::test::made_builtin_schemes());
        REQUIRE(again.has_value());
        CHECK(again->mission == live->request.mission);
        const auto block = wh::match_setup::recorded_map_block(live->request.map);
        again->map = wh::match_setup::map_request(block).value();
        const auto source = wh::match_setup::land_source(block);
        REQUIRE(source.has_value());
        const auto replayed = wh::match_setup::set_up_match(*again, *source, game.folder(), GfxArchive::GFX);
        REQUIRE(replayed.has_value());
        CHECK(replayed->start_checksum == set_up->start_checksum);
        CHECK(replayed->land_dat == set_up->land_dat);
    }

    // A lesson whose picture isn't in the folder stops the setup.
    assets::MissionFile other = made_mission();
    other.description_name = 2;
    const auto missing = wh::match_setup::mission_request(made_choices(assets::MissionKind::TRAINING, other),
                                                          assets::test::made_builtin_schemes());
    REQUIRE(missing.has_value());
    const auto stopped = wh::match_setup::set_up_match(missing->request, missing->land, game.folder(), GfxArchive::GFX);
    REQUIRE_FALSE(stopped.has_value());
    CHECK(stopped.error().blocker == SetupBlocker::NAMED_MAP);
}

TEST_CASE("a numbered map's picture is read from its lesson's or mission's place, or isn't there",
          "[mission request]") {
    const SyntheticGame game;
    install(game);
    const auto lesson = wh::match_setup::read_numbered_map(game.folder(), true, 1, 9);
    REQUIRE(lesson.has_value());
    CHECK(lesson.value().training);
    CHECK(lesson.value().number == 1);
    CHECK(lesson.value().rolling_seed == 9);
    CHECK_FALSE(lesson.value().picture.empty());
    CHECK(wh::match_setup::read_numbered_map(game.folder(), false, 1, 9).has_value());
    // A number with no picture, and a picture not in the folder.
    CHECK_FALSE(wh::match_setup::read_numbered_map(game.folder(), true, 0, 9).has_value());
    CHECK_FALSE(wh::match_setup::read_numbered_map(game.folder(), false, 2, 9).has_value());
}

TEST_CASE("a mission's match sets up the same from its file and from its replay's header", "[mission request]") {
    const GameFolder folder(WA_GAME_DIR);
    if (!folder.read("DATA\\Gfx\\Gfx.dir")) {
        SKIP("no installed game in " WA_GAME_DIR);
    }

    std::size_t files = 0;

    for (const assets::MissionKind kind : {assets::MissionKind::TRAINING, assets::MissionKind::MISSION}) {
        const bool training = kind == assets::MissionKind::TRAINING;
        for (std::int32_t number = 0; number <= LAST_FILE_NUMBER; ++number) {
            const auto bytes = folder.read(assets::mission_file_path("DATA", kind, number));
            if (!bytes) {
                continue;
            }

            INFO(std::format("{} {}", training ? "training" : "mission", number));
            const auto file = assets::read_mission(
                *bytes, {.kind = kind, .failed_attempts = training ? assets::TRAINING_ATTEMPTS : 0});
            if (!file) {
                // Mission 0 is not a mission.
                continue;
            }

            ++files;
            const auto live =
                wh::match_setup::mission_request(choices_for(kind, *file), wh::testing::installed_builtin_schemes());
            REQUIRE(live.has_value());
            const auto set_up =
                wh::match_setup::set_up_match(live->request, live->land, folder, GfxArchive::GFX, nullptr);
            const std::string set_up_outcome =
                set_up ? std::string("set up") : std::format("stops: {}", set_up.error().detail);
            INFO(set_up_outcome);
            REQUIRE(set_up.has_value());

            const wagame::Header header = wh::match_setup::header_from_request(live->request, 0x6000'0000);
            const auto written = wagame::write_header(header);
            REQUIRE(written.has_value());
            const auto read = wagame::parse_header(*written, wagame::NEWEST_FORMAT);
            REQUIRE(read.has_value());
            CHECK(read.value() == header);

            auto again = wh::match_setup::request_from_header(*read, live->request.host,
                                                              wh::testing::installed_builtin_schemes());
            REQUIRE(again.has_value());
            CHECK(again->mission == live->request.mission);
            const auto block = wh::match_setup::recorded_map_block(live->request.map);
            const auto map = wh::match_setup::map_request(block);
            REQUIRE(map.has_value());
            again->map = *map;
            const auto source = wh::match_setup::land_source(block);
            REQUIRE(source.has_value());
            const auto replayed = wh::match_setup::set_up_match(*again, *source, folder, GfxArchive::GFX, nullptr);
            const std::string replayed_outcome =
                replayed ? std::string("set up") : std::format("stops: {}", replayed.error().detail);
            INFO(replayed_outcome);
            REQUIRE(replayed.has_value());
            CHECK(replayed->start_checksum == set_up->start_checksum);
            CHECK(replayed->land_dat == set_up->land_dat);
        }
    }

    CHECK(files == 15 + 33);
}

TEST_CASE("a mission's request keeps to WA.exe's six teams and eight worms, and keeps the wind without the key",
          "[mission request]") {
    assets::MissionFile crowded = made_mission();
    crowded.overrides.wind.reset();
    crowded.cpu_teams.resize(6, crowded.cpu_teams[1]);

    for (assets::CpuTeam& team : crowded.cpu_teams) {
        team.worm_names.assign(9, assets::LanguageString::TEAMNAME1);
        team.worms.assign(9, placed_worm(70, 300));
        team.worm_count = 8;
    }

    crowded.human_worms.assign(9, placed_worm(90, 120));
    const auto live = wh::match_setup::mission_request(made_choices(assets::MissionKind::MISSION, crowded),
                                                       assets::test::made_builtin_schemes());
    REQUIRE(live.has_value());
    // Five computer teams after the player's; the sixth has no slot.
    CHECK(live->request.teams[5].has_value());
    CHECK(live->request.teams[5].value().worm_count == 8);
    const wh::sim::setup::MissionChoice& mission = live->request.mission.value();
    CHECK(mission.worms[0][7].health == 90);
    CHECK(mission.worms[5][7].health == 70);
    // The setup's own wind: none fixed.
    CHECK_FALSE(mission.fixed_wind);
}
