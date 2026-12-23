// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's kinds' built-in definitions. Worms 2's three weapons that
// WA never had are its Cluster Bomb, Air Strike and Mad Cows with one thing
// changed each, so each starts from WA's definition of that weapon and keeps
// its sounds and looks, as Worms 2's do. The later games' weapons start from
// the WA weapon nearest them.
#include <setup/bt_weapon_defaults.hh>

#include <weapons/chain.hh>
#include <weapons/comet.hh>
#include <weapons/drone.hh>
#include <weapons/emp.hh>
#include <weapons/homing_shot.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/rope_sheep.hh>
#include <weapons/sky_drops.hh>
#include <weapons/teleport_bolt.hh>
#include <weapons/walking_shot.hh>
#include <weapons/weapon_settings.hh>
#include <weapons/whoopsie.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/air_strike.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/shot_looks.hh>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace wh::sim::setup::weapon_defaults {

namespace {

// Worms 2's weapon files give each homing shot a wait before it turns
// toward its target and a time it keeps turning: 200 and 500 ms for the
// Homing Cluster's bomblets, 50 and 4750 ms for the Homing Air-Strike's
// missiles.
constexpr HomingSettings BOMBLET_HOMING{.homing = Homing::STRAIGHT, .delay_ms = 200, .left_ms = 500};
constexpr HomingSettings STRIKE_HOMING{.homing = Homing::STRAIGHT, .delay_ms = 50, .left_ms = 4750};

// The rest of the Homing Cluster's numbers there: a stronger blast than the
// Cluster Bomb's, and weaker bomblets thrown closer together.
constexpr std::int32_t HOMING_CLUSTER_BLAST = 50;
constexpr std::int32_t BOMBLET_BLAST = 25;
constexpr std::int32_t BOMBLET_COUNT = 5;
constexpr std::int32_t BOMBLET_SPEED_PERCENT = 50;
constexpr std::int32_t BOMBLET_TURN_DEGREES = 15;
// And the Homing Air-Strike's.
constexpr std::int32_t STRIKE_BLAST = 30;
constexpr std::int32_t STRIKE_DROP_PERCENT = 15;
constexpr std::int32_t FULL_PUSH_PERCENT = 100;

// A homing shot keeps its look, and leaves this smoke once it turns.
constexpr std::int32_t HOMING_TRAIL_RATE = 20;
constexpr std::int32_t HOMING_TRAIL_SCALE = 100;
constexpr std::int32_t HOMING_BUBBLE_RATE = 50;

// A homing shot's fuse, as WA's Homing Missile's.
constexpr std::int32_t HOMING_FUSE_MS = 10000;

// The Buffalo of Lies charges six times, each blast doing up to 32 damage.
constexpr std::int32_t BUFFALO_CHARGES = 6;
constexpr std::int32_t BUFFALO_BLAST = 32;
// A walking shot that cannot jump where it is stuck blows up there instead.
constexpr std::int32_t EXPLODES_WHERE_STUCK = -1;
// With WA's other animals, on F11.
constexpr std::int32_t BUFFALO_HOTKEY_GROUP = 11;

// The Sticky Grenade's blast: Worms W.M.D's, up to 45 damage.
constexpr std::int32_t STICKY_BLAST = 45;
// The Boomerang flies for up to ten seconds, as WA's Homing Missile may, and
// bounces off worms as low as a grenade thrown on the low bounce.
constexpr std::int32_t BOOMERANG_FLIGHT_MS = 10000;
constexpr std::int32_t BOOMERANG_BOUNCE_PERCENT = 30;
// The Black Hole Grenade's container is heavy, falling half as fast again as
// the Grenade, and opens where it rests, or where it is after ten seconds.
constexpr std::int32_t BLACK_HOLE_GRAVITY_PERCENT = 150;
constexpr std::int32_t BLACK_HOLE_OPENS_MS = 10000;
// The Sentry Gun stands guard where it comes to rest, or where it is after
// ten seconds; destroyed, it blows up with Worms 3's blast of 20.
constexpr std::int32_t SENTRY_STANDS_MS = 10000;
constexpr std::int32_t SENTRY_BLAST = 20;

// The Bunker Busters' blasts do up to 30 damage; a weapon called down on a
// point falls from straight above it.
constexpr std::int32_t BUNKER_BLAST = 30;
constexpr std::int32_t ONE_DROP = 1;
// They hit worms, crates and oil drums; land they touch, they drill.
constexpr std::uint32_t LANDSCAPE_LAYER = layer_bit(Layer::LANDSCAPE);
constexpr std::uint32_t WATER_LAYER = layer_bit(Layer::WATER);

// A strike's drop goes across at this many 25ths of its strike's speed.
constexpr std::int32_t SPEED_DIVISOR = 25;
// The Gas Pump lets out 25 clouds, Clan Wars' count.
constexpr std::int32_t GAS_PUMP_FUEL = 25;
// The Poison Strike's five canisters each do 5 damage, and poison the worms
// within 47 pixels (Reloaded's 15 units) for 5 health a turn.
constexpr std::int32_t CANISTER_BLAST = 5;
constexpr std::int32_t CANISTER_POISON = 5;
constexpr std::int32_t CANISTER_REACH = 47;
// The Gas Grenade's blast does up to 45 damage and lets out 20 clouds.
constexpr std::int32_t GAS_GRENADE_BLAST = 45;
constexpr std::int32_t GAS_GRENADE_CLOUDS = 20;
constexpr std::int32_t GAS_GRENADE_POISON = 5;

// The Ferrets and the Termites come in threes, half a second apart.
constexpr std::int32_t PACK_AFTER_FIRST = 2;
constexpr std::int32_t PACK_GAP_MS = 500;
// A Ferret runs for 12 seconds, half as fast again as WA's animals, up steps
// of 6 pixels, hops where it is stuck and off ledges, and does up to 10
// damage.
constexpr std::int32_t FERRET_RUN_MS = 12000;
constexpr std::int32_t FERRET_BLAST = 10;
constexpr std::int32_t FERRET_SPEED_PERCENT = 150;
constexpr std::int32_t FERRET_CLIMB = 6;
constexpr ShotJump FERRET_HOP{.degrees = 45, .power = 20};
constexpr ShotJump FERRET_LEAP{.degrees = 25, .power = 60};
constexpr std::int32_t FERRET_HOTKEY_GROUP = 11;
// A Termite falls for up to ten seconds until it finds land.
constexpr std::int32_t TERMITE_FALL_MS = 10000;

// What is set down for turns, and the phone battery, fall for up to ten
// seconds before they are set up where they are.
constexpr std::int32_t FALL_MS = 10000;
// The phone battery bounces as low as W.M.D's.
constexpr std::int32_t BATTERY_BOUNCE_PERCENT = 30;
// The totem breaks with a dead worm's blast and the Electromagnet with a
// larger one; the present's own grows with the turns it waits.
constexpr std::int32_t TOTEM_BLAST = 25;
constexpr std::int32_t MAGNET_BLAST = 45;

// A shot that spins as it flies, as the Grenade does.
constexpr std::int32_t SPINS = 1;
// What an ordinary flying shot hits: land, worms and all that stands about.
constexpr std::uint32_t STRUCK_IN_FLIGHT = 0x2187EU;
constexpr std::int32_t FULL_PERCENT = 100;

// The Mole Grenade's five moles dig for three seconds, each blast doing up to
// 30 damage.
constexpr std::int32_t MOLE_BITS = 5;
constexpr std::int32_t MOLE_BIT_BLAST = 30;
constexpr std::int32_t MOLE_BIT_DIGS_MS = 3000;
// The Chainsaw takes 45 health.
constexpr std::int32_t CHAINSAW_DAMAGE = 45;
// A cow glides at half of what the wind does to a rocket: full, it would miss
// its target by the width of the picture.
constexpr std::int32_t COW_WIND_PERCENT = 50;
// The Mega Mortar's three shells burst into three pieces each, all of them
// doing up to 20 damage.
constexpr std::int32_t MEGA_SHELLS = 3;
constexpr std::int32_t MEGA_PIECES = 3;
constexpr std::int32_t MEGA_BLAST = 20;
// The Teleport Gun's bolt flies 15 pixels a frame.
constexpr std::int32_t BOLT_POWER_PERCENT = 62;
// The Canned Heat's five cans go off three seconds after each is thrown, for up
// to 30 damage.
constexpr std::int32_t CANS_AFTER_FIRST = 4;
constexpr std::int32_t CAN_FUSE_MS = 3000;
constexpr std::int32_t CAN_BLAST = 30;
// The W1 Rocket's fire spreads and burns as the Petrol Bomb's.
constexpr std::int32_t ROCKET_SPREAD_MS = 100;
constexpr std::int32_t ROCKET_BURNS_MS = 5000;
constexpr std::int32_t ROCKET_FIRE_LASTS = 1;

// A weapon's Crates byte times 20, kept as a byte, is its weight among a
// crate's weapons.
constexpr std::int32_t CRATE_WEIGHT_PER_STEP = 20;
constexpr std::int32_t CRATE_WEIGHT_MASK = 0xFF;

const WeaponDef& wa_weapon(const std::array<WeaponDef, WEAPON_COUNT>& wa, Weapon kind) {
    return wa[ids::weapon_index(kind)];
}

// A shot that flies as it did and then turns toward the worm's target.
void make_homing(ShotConfig& shot, const HomingSettings& homing) {
    shot.flight = Flight::HOMING;
    shot.fuse_ms = HOMING_FUSE_MS;
    set_homing_look(shot, {.sprite = shot.sprite, .spin = shot.spin_mode});
    set_second_trail(shot, {.kind = shot.trail_kind,
                            .rate = HOMING_TRAIL_RATE,
                            .scale = HOMING_TRAIL_SCALE,
                            .bubble_rate = HOMING_BUBBLE_RATE});
    set_homing(shot, homing);
}

// A blast of up to `size` damage, set off `drop_percent` of it lower.
void set_blast(ShotConfig& shot, std::int32_t size, std::int32_t drop_percent) {
    shot.explosion_size = size;
    shot.explosion_push_percent = FULL_PUSH_PERCENT;
    shot.explosion_drop_percent = drop_percent;
}

// The Homing Cluster: the Cluster Bomb, thrown after its worm marks a target,
// whose blast does up to 50 damage and whose five bomblets turn toward the
// target as they fly, each doing up to 25.
WeaponDef homing_cluster_bomb(const WeaponDef& cluster_bomb) {
    WeaponDef weapon = cluster_bomb;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotSet& shots = launch.shots;
        set_blast(shots.first_shot, HOMING_CLUSTER_BLAST, 0);
        set_blast(shots.second_shot, BOMBLET_BLAST, 0);
        make_homing(shots.second_shot, BOMBLET_HOMING);
        shots.fragments[fragment::COUNT] = BOMBLET_COUNT;
        shots.fragments[fragment::SPEED_PERCENT] = BOMBLET_SPEED_PERCENT;
        shots.fragments[fragment::TURN_DEGREES] = BOMBLET_TURN_DEGREES;
    });
    return weapon;
}

// The Homing Air-Strike: the Air Strike's five missiles, each turning toward
// the marked target as it falls, each doing up to 30 damage.
WeaponDef homing_air_strike(const WeaponDef& air_strike) {
    WeaponDef weapon = air_strike;
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        set_blast(shots.first_shot, STRIKE_BLAST, STRIKE_DROP_PERCENT);
        make_homing(shots.first_shot, STRIKE_HOMING);
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// The Cloned Sheep: a herd of up to five sheep let go at once, as the Mad
// Cows are, each one the Sheep itself: it walks, jumps where it is stuck,
// bleats and blows up when its worm sets it off, for up to 75 damage.
WeaponDef cloned_sheep(const WeaponDef& mad_cow, const WeaponDef& sheep) {
    WeaponDef weapon = mad_cow;
    const ShotConfig one_sheep = weapon_settings<LaunchSettings>(sheep).shots.first_shot;
    change_weapon_settings<LaunchSettings>(
        weapon, [&one_sheep](LaunchSettings& launch) { launch.shots.first_shot = one_sheep; });
    return weapon;
}

// The Buffalo of Lies (Worms: Open Warfare 2): let go like the Sheep, it
// charges along the ground without jumping, blows up whenever it runs into
// land or a worm and charges on through the hole, six times in all. It cannot
// be set off by hand.
WeaponDef buffalo_of_lies(const WeaponDef& sheep) {
    WeaponDef weapon = sheep;
    weapon.hotkey_group = BUFFALO_HOTKEY_GROUP;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& buffalo = launch.shots.first_shot;
        buffalo.explosion_size = BUFFALO_BLAST;
        buffalo.sprite = std::to_underlying(ids::BtSprite::BUFFALO);
        buffalo.detonation = Detonation::NONE;
        buffalo.bounces_left = BUFFALO_CHARGES;
        set_stuck_jump(buffalo, {.degrees = EXPLODES_WHERE_STUCK});
        launch.shots.fragments[fragment::SOUND] = table_sound_id(ids::bt_effect(ids::BtSound::BUFFALO_SNORT));
    });
    return weapon;
}

// The Sticky Grenade (Worms 3D, Worms W.M.D): thrown as the Grenade is, with
// its fuse, it sticks where it first touches land and goes off when the
// fuse runs out.
WeaponDef sticky_grenade(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& sticky = launch.shots.first_shot;
        sticky.flight = Flight::STICKY;
        sticky.sprite = std::to_underlying(ids::BtSprite::STICKY);
        sticky.explosion_size = STICKY_BLAST;
    });
    return weapon;
}

// The Boomerang (Worms 2: Armageddon, Worms: Open Warfare 2, Worms 3): thrown
// as the Grenade is, it does no harm. A worm it hits takes a push, and the
// land it touches keeps it, as landscape worms can walk across. Its worm's
// fire key turns it back, and caught it is back among the team's weapons.
// It picks up crates on the way.
WeaponDef boomerang(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& boomerang = launch.shots.first_shot;
        boomerang.flight = Flight::BOOMERANG;
        boomerang.sprite = std::to_underlying(ids::BtSprite::BOOMERANG);
        boomerang.detonation = Detonation::RETURNS;
        boomerang.explosion_size = 0;
        boomerang.fuse_ms = BOOMERANG_FLIGHT_MS;
        boomerang.fuse_shown_ms = 0;
        boomerang.bounce_percent = BOOMERANG_BOUNCE_PERCENT;
        boomerang.flight_sound = bt_looping_sound_id(ids::BtSound::BOOMERANG_WHIRL);
    });
    return weapon;
}

// The Black Hole Grenade (Worms 3, Worms 4): a heavy container, thrown as the
// Grenade is, opens a vortex where it comes to rest. For three turns the
// vortex pulls in the worms, mines and oil drums in its reach, which grows
// each turn, and swallows them (weapons/black_hole.hh).
WeaponDef black_hole_grenade(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& container = launch.shots.first_shot;
        container.flight = Flight::BLACK_HOLE;
        container.sprite = std::to_underlying(ids::BtSprite::BLACK_HOLE);
        container.detonation = Detonation::NONE;
        container.explosion_size = 0;
        container.gravity_percent = container.gravity_percent * BLACK_HOLE_GRAVITY_PERCENT / 100;
        container.fuse_ms = BLACK_HOLE_OPENS_MS;
        container.fuse_shown_ms = 0;
    });
    return weapon;
}

// The Sentry Gun (Worms 3, Worms 4 and later): set down in front of its worm
// as Dynamite is, it falls and stands guard where it rests
// (weapons/sentry_gun.hh).
WeaponDef sentry_gun(const WeaponDef& dynamite) {
    WeaponDef weapon = dynamite;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& gun = launch.shots.first_shot;
        gun.flight = Flight::SENTRY;
        gun.sprite = std::to_underlying(ids::BtSprite::SENTRY);
        gun.detonation = Detonation::NONE;
        gun.explosion_size = SENTRY_BLAST;
        gun.fuse_ms = SENTRY_STANDS_MS;
        gun.fuse_shown_ms = 0;
        gun.flight_sound = 0;
        gun.trail_kind = 0;
    });
    return weapon;
}

// The Bunker Buster (Worms 2: Armageddon, Worms Reloaded): called down on a
// point as an air strike of one, it drills straight down through the land it
// falls on (weapons/bunker_buster.hh).
WeaponDef bunker_buster(const WeaponDef& air_strike) {
    WeaponDef weapon = air_strike;
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        strike.one_by_one = 0;
        strike.spacing = 0;
        strike.drop_speed = 0;
        strike.drops = ONE_DROP;
        ShotSet shots = drop_shots(strike);
        ShotConfig& buster = shots.first_shot;
        buster.flight = Flight::BUNKER_BUSTER;
        buster.sprite = std::to_underlying(ids::BtSprite::BUNKER_BUSTER);
        buster.hits &= ~LANDSCAPE_LAYER;
        buster.extra_layers = LANDSCAPE_LAYER | WATER_LAYER;
        set_blast(buster, BUNKER_BLAST, 0);
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// The Super Bunker Buster: its worm's fire key sets it off as it drills, with
// blasts to both sides.
WeaponDef super_bunker_buster(const WeaponDef& air_strike) {
    WeaponDef weapon = bunker_buster(air_strike);
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        shots.first_shot.sprite = std::to_underlying(ids::BtSprite::SUPER_BUNKER_BUSTER);
        shots.first_shot.detonation = Detonation::SPREADS;
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// The Gas Pump (Worms 2: Armageddon, Worms Reloaded): aimed and held as the
// Flame Thrower is, it lets out a stream of poison gas.
WeaponDef gas_pump(const WeaponDef& flame_thrower) {
    WeaponDef weapon = flame_thrower;
    weapon.kept = 0;
    change_weapon_settings<FlameSettings>(weapon, [](FlameSettings& pump) {
        pump.mode = std::to_underlying(FiringMode::GAS_STREAM);
        pump.burst = GAS_PUMP_FUEL;
    });
    return weapon;
}

// The Poison Strike (Worms 2: Armageddon, Worms Reloaded): the Air Strike's
// five drops as canisters that hurt little and poison the worms near them.
WeaponDef poison_strike(const WeaponDef& air_strike) {
    WeaponDef weapon = air_strike;
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        set_blast(shots.first_shot, CANISTER_BLAST, 0);
        shots.first_shot.sprite = std::to_underlying(ids::BtSprite::POISON_CANISTER);
        shots.fragments[fragment::KIND] = std::to_underlying(Fragments::POISON);
        shots.fragments[poison_fragment::AMOUNT] = CANISTER_POISON;
        shots.fragments[poison_fragment::REACH] = CANISTER_REACH;
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// A shot let go in threes.
void make_pack(ShotSet& shots) {
    shots.fragments[fragment::KIND] = std::to_underlying(Fragments::PACK);
    shots.fragments[pack_fragment::LEFT] = PACK_AFTER_FIRST;
    shots.fragments[pack_fragment::GAP_MS] = PACK_GAP_MS;
}

// The Ferrets (Worms 2: Armageddon, Worms Reloaded): three let go one after
// another as the Sheep is, which run along the land, pick up crates and blow
// up on the first worm they touch.
WeaponDef ferrets(const WeaponDef& sheep) {
    WeaponDef weapon = sheep;
    weapon.hotkey_group = FERRET_HOTKEY_GROUP;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& ferret = launch.shots.first_shot;
        ferret.sprite = std::to_underlying(ids::BtSprite::FERRET);
        ferret.detonation = Detonation::NONE;
        ferret.fuse_ms = FERRET_RUN_MS;
        set_blast(ferret, FERRET_BLAST, 0);
        set_walk_lift(ferret, 0);
        set_walk_speed_percent(ferret, FERRET_SPEED_PERCENT);
        set_climb_pixels(ferret, FERRET_CLIMB);
        set_drop_jump(ferret, FERRET_HOP);
        set_stuck_jump(ferret, FERRET_LEAP);
        launch.shots.fragments[fragment::SOUND] = table_sound_id(ids::bt_effect(ids::BtSound::FERRET_CHATTER));
        make_pack(launch.shots);
    });
    return weapon;
}

// The Termites (Worms 2: Armageddon, Worms Reloaded): three let go one after
// another in front of the worm, each digging a tunnel (weapons/termite.hh).
WeaponDef termites(const WeaponDef& dynamite) {
    WeaponDef weapon = dynamite;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& termite = launch.shots.first_shot;
        termite.flight = Flight::TERMITE;
        termite.sprite = std::to_underlying(ids::BtSprite::TERMITE);
        termite.hits = 0;
        termite.extra_layers = LANDSCAPE_LAYER | WATER_LAYER;
        termite.explosion_size = 0;
        termite.fuse_ms = TERMITE_FALL_MS;
        termite.fuse_shown_ms = 0;
        termite.flight_sound = 0;
        launch.shots.fuse_ticks = 0;
        make_pack(launch.shots);
    });
    return weapon;
}

// The Gas Grenade (Worms W.M.D): the Grenade with a smaller blast, which lets
// out clouds of poison gas.
WeaponDef gas_grenade(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& gas = launch.shots.first_shot;
        gas.sprite = std::to_underlying(ids::BtSprite::GAS_GRENADE);
        gas.explosion_size = GAS_GRENADE_BLAST;
        launch.shots.fragments[fragment::KIND] = std::to_underlying(Fragments::GAS);
        launch.shots.fragments[gas_fragment::CLOUDS] = GAS_GRENADE_CLOUDS;
        launch.shots.fragments[gas_fragment::AMOUNT] = GAS_GRENADE_POISON;
    });
    return weapon;
}

// The OMG Strike (Worms W.M.D): a beam called down on a point
// (weapons/orbital_laser.hh).
WeaponDef omg_strike(const WeaponDef& air_strike) {
    WeaponDef weapon = bunker_buster(air_strike);
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        // Its beam leans the way its worm chose, which this speed keeps.
        strike.drop_speed = SPEED_DIVISOR;
        // No plane brings it, nor anything else that is pointed at: each is
        // heard as itself.
        strike.sound = 0;
        ShotSet shots = drop_shots(strike);
        ShotConfig& beam = shots.first_shot;
        beam.flight = Flight::LASER;
        beam.sprite = std::to_underlying(ids::BtSprite::SATELLITE);
        beam.hits = 0;
        beam.extra_layers = 0;
        beam.explosion_size = 0;
        beam.gravity_percent = 0;
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// A weapon set down in front of its worm as Dynamite is, which stays where it
// comes to rest.
WeaponDef set_down(const WeaponDef& dynamite, Flight flight, ids::BtSprite sprite, std::int32_t blast) {
    WeaponDef weapon = dynamite;
    change_weapon_settings<LaunchSettings>(weapon, [&](LaunchSettings& launch) {
        ShotConfig& shot = launch.shots.first_shot;
        shot.flight = flight;
        shot.sprite = std::to_underlying(sprite);
        shot.detonation = Detonation::NONE;
        shot.explosion_size = blast;
        shot.fuse_ms = FALL_MS;
        shot.fuse_shown_ms = 0;
        shot.flight_sound = 0;
        shot.trail_kind = 0;
        launch.shots.fuse_ticks = 0;
    });
    return weapon;
}

// Worship (Worms 2: Armageddon, Worms Reloaded): a totem (weapons/totem.hh).
WeaponDef worship(const WeaponDef& dynamite) {
    return set_down(dynamite, Flight::TOTEM, ids::BtSprite::TOTEM, TOTEM_BLAST);
}

// The Electromagnet (Worms: Open Warfare 2, Worms Reloaded, Worms W.M.D):
// its worm's bounce setting chooses whether it draws or pushes away
// (weapons/electromagnet.hh).
WeaponDef electromagnet(const WeaponDef& dynamite) {
    WeaponDef weapon = set_down(dynamite, Flight::MAGNET, ids::BtSprite::MAGNET_ATTRACT, MAGNET_BLAST);
    change_weapon_settings<LaunchSettings>(weapon,
                                           [](LaunchSettings& launch) { launch.shots.first_shot.bounce_percent = 0; });
    return weapon;
}

// The Unwanted Present (Worms W.M.D): its worm's fuse setting chooses how many
// turns it waits (weapons/present.hh).
WeaponDef unwanted_present(const WeaponDef& dynamite) {
    WeaponDef weapon = set_down(dynamite, Flight::PRESENT, ids::BtSprite::PRESENT, 0);
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) { launch.shots.first_shot.fuse_ms = 0; });
    return weapon;
}

// The Dodgy Phone Battery (Worms W.M.D): thrown as the Grenade is, it shocks
// worms where it comes to rest (weapons/phone_battery.hh).
WeaponDef phone_battery(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& battery = launch.shots.first_shot;
        battery.flight = Flight::BATTERY;
        battery.sprite = std::to_underlying(ids::BtSprite::PHONE_BATTERY);
        battery.detonation = Detonation::NONE;
        battery.explosion_size = 0;
        battery.fuse_ms = FALL_MS;
        battery.fuse_shown_ms = 0;
        battery.bounce_percent = BATTERY_BOUNCE_PERCENT;
    });
    return weapon;
}

// Marked for Death, Steal and the Lightning Strike (Worms 2: Armageddon, Worms
// Reloaded): each acts on what the cursor points at (weapons/pointed.hh).
WeaponDef pointed_weapon(const WeaponDef& air_strike, Flight flight, ids::BtSprite sprite) {
    WeaponDef weapon = omg_strike(air_strike);
    change_strike_settings(weapon, [&](AirStrikeWeapon& strike) {
        strike.drop_speed = 0;
        ShotSet shots = drop_shots(strike);
        shots.first_shot.flight = flight;
        shots.first_shot.sprite = std::to_underlying(sprite);
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// The Emergency Teleport (Worms 2: Armageddon, Worms Reloaded): used where the
// worm is, it takes its whole team (worms/emergency_teleport.hh).
WeaponDef emergency_teleport(const WeaponDef& teleport) {
    WeaponDef weapon = teleport;
    weapon.type = std::to_underlying(InPlaceType::EMERGENCY_TELEPORT);
    return weapon;
}

// A weapon that leaves its worm the rest of its turn, as WA's Ninja Rope does.
void turn_goes_on(WeaponDef& weapon) {
    weapon.starts_retreat = 0;
    weapon.ends_turn = 0;
}

// The Sheep on a Rope (Worms Forts): the Sheep, whose fire key throws a rope up
// ahead of it (weapons/rope_sheep.hh).
WeaponDef sheep_on_a_rope(const WeaponDef& sheep) {
    WeaponDef weapon = sheep;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& roped = launch.shots.first_shot;
        roped.detonation = Detonation::ACTS;
        roped.explosion_size = ROPE_SHEEP_BLAST;
        roped.fuse_ms = ROPE_SHEEP_RUNS_MS;
    });
    return weapon;
}

// The Mole Grenade: the Cluster Bomb, whose five pieces are moles that dig
// into the land they fall on, as the Mole Bomb's does, and blow up in there.
WeaponDef mole_grenade(const WeaponDef& cluster_bomb, const WeaponDef& mole_bomb) {
    WeaponDef weapon = cluster_bomb;
    const ShotConfig digging = weapon_settings<LaunchSettings>(mole_bomb).shots.second_shot;
    change_weapon_settings<LaunchSettings>(weapon, [&digging](LaunchSettings& launch) {
        ShotSet& shots = launch.shots;
        shots.first_shot.sprite = std::to_underlying(ids::BtSprite::MOLE_GRENADE);
        shots.first_shot.explosion_size = MOLE_BIT_BLAST;
        shots.second_shot = digging;
        shots.second_shot.flight = Flight::MOLE_BIT;
        shots.second_shot.sprite = std::to_underlying(ids::BtSprite::MOLE_BIT);
        shots.second_shot.spin_mode = SPINS;
        shots.second_shot.trail_rate = 0;
        shots.second_shot.detonation = Detonation::NONE;
        shots.second_shot.explosion_size = MOLE_BIT_BLAST;
        shots.second_shot.fuse_ms = MOLE_BIT_DIGS_MS;
        shots.second_shot.fuse_shown_ms = 0;
        shots.fragments[fragment::COUNT] = MOLE_BITS;
    });
    return weapon;
}

// The Chainsaw: swung as the Battle Axe is, it takes the same health off every
// worm.
WeaponDef chainsaw(const WeaponDef& axe) {
    WeaponDef weapon = axe;
    weapon.options = CHAINSAW_DAMAGE | FLAT_DAMAGE;
    return weapon;
}

// The Mega Mortar (Worms Revolution, Worms Clan Wars): three shells, one a
// press, its worm free to aim again between them.
WeaponDef mega_mortar(const WeaponDef& mortar) {
    WeaponDef weapon = mortar;
    weapon.shot_limit = MEGA_SHELLS;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotSet& shots = launch.shots;
        shots.first_shot.sprite = std::to_underlying(ids::BtSprite::MEGA_SHELL);
        shots.first_shot.explosion_size = MEGA_BLAST;
        shots.second_shot.explosion_size = MEGA_BLAST;
        shots.fragments[fragment::COUNT] = MEGA_PIECES;
    });
    return weapon;
}

// The Whoopsie Cushion (Worms Clan Wars): thrown as the Grenade is, it bounces
// about letting out gas (weapons/whoopsie.hh).
WeaponDef whoopsie_cushion(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& cushion = launch.shots.first_shot;
        cushion.flight = Flight::WHOOPSIE;
        cushion.sprite = std::to_underlying(ids::BtSprite::WHOOPSIE);
        cushion.bounce_percent = WHOOPSIE_BOUNCE_PERCENT;
        set_bounce_sound(cushion, table_sound_id(ids::bt_effect(ids::BtSound::WHOOPSIE_BOUNCE)));
        cushion.explosion_size = WHOOPSIE_BLAST;
        cushion.fuse_ms = WHOOPSIE_MOST_MS;
        cushion.fuse_shown_ms = 0;
        launch.shots.fragments[fragment::KIND] = std::to_underlying(Fragments::POISON);
        launch.shots.fragments[poison_fragment::AMOUNT] = WHOOPSIE_POISON;
        launch.shots.fragments[poison_fragment::REACH] = WHOOPSIE_REACH;
    });
    return weapon;
}

// Boggy B (Worms Clan Wars): he swings under his rotor above the point, and
// throws his grenade at its worm's fire key (weapons/sky_drops.hh).
WeaponDef boggy_b(const WeaponDef& air_strike) {
    WeaponDef weapon = pointed_weapon(air_strike, Flight::SWINGER, ids::BtSprite::PARATROOPER);
    change_strike_settings(weapon, [](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        shots.first_shot.detonation = Detonation::ACTS;
        shots.first_shot.flight_sound = bt_looping_sound_id(ids::BtSound::ROTOR);
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// The Bovine Blitz (Worms Clan Wars): each press of its worm's fire key lets go
// one of five cows on the way across the point (weapons/sky_drops.hh).
WeaponDef bovine_blitz(const WeaponDef& air_strike) {
    WeaponDef weapon = pointed_weapon(air_strike, Flight::COW_PLANE, ids::BtSprite::DIVE_COW);
    const ShotConfig missile = drop_shots(strike_settings(air_strike)).first_shot;
    change_strike_settings(weapon, [&missile](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        shots.first_shot.detonation = Detonation::ACTS;
        strike.sound = table_sound_id(ids::EffectSample::AIR_STRIKE);
        ShotConfig& cow = shots.second_shot;
        cow = missile;
        cow.flight = Flight::COW;
        cow.sprite = std::to_underlying(ids::BtSprite::DIVE_COW);
        cow.hits = STRUCK_IN_FLIGHT;
        cow.wind_percent = COW_WIND_PERCENT;
        cow.gravity_percent = FULL_PERCENT;
        cow.fuse_ms = FALL_MS;
        set_blast(cow, COW_BLAST, 0);
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// A shot of the Bazooka's that flies straight ahead and does no harm of its own,
// at a fixed power, or charged as the Bazooka is for a power of 0.
WeaponDef straight_shot(const WeaponDef& bazooka, Flight flight, ids::BtSprite sprite, std::int32_t power_percent) {
    WeaponDef weapon = bazooka;
    change_weapon_settings<LaunchSettings>(weapon, [&](LaunchSettings& launch) {
        launch.shots.fixed_power_percent = power_percent;
        ShotConfig& shot = launch.shots.first_shot;
        shot.flight = flight;
        shot.sprite = std::to_underlying(sprite);
        shot.explosion_size = 0;
        shot.trail_kind = 0;
        shot.trail_rate = 0;
        shot.wind_percent = 0;
        shot.gravity_percent = 0;
    });
    return weapon;
}

// The Teleport Gun (Worms Clan Wars): its worm follows its bolt
// (weapons/teleport_bolt.hh).
WeaponDef teleport_gun(const WeaponDef& bazooka) {
    WeaponDef weapon = straight_shot(bazooka, Flight::TELEPORT_BOLT, ids::BtSprite::TELEPORT_BOLT, BOLT_POWER_PERCENT);
    turn_goes_on(weapon);
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        launch.shots.first_shot.fuse_ms = BOLT_FLIES_MS;
        launch.shots.fragments[fragment::SOUND] = table_sound_id(ids::bt_effect(ids::BtSound::TELEPORT_ZAP));
    });
    return weapon;
}

// The Tasty Worm Lick and the Worm Stinger (Worms W.M.D): each a chain launched
// as the Bazooka's shell is (weapons/chain.hh). It flies through worms, and no
// wind moves it.
WeaponDef chain(const WeaponDef& bazooka, Flight flight, ids::BtSprite sprite, std::int32_t length) {
    WeaponDef weapon = straight_shot(bazooka, flight, sprite, 0);
    change_weapon_settings<LaunchSettings>(weapon, [length](LaunchSettings& launch) {
        ShotConfig& shot = launch.shots.first_shot;
        shot.hits = 0;
        shot.extra_layers = LANDSCAPE_LAYER | WATER_LAYER;
        shot.gravity_percent = FULL_PERCENT;
        shot.fuse_ms = FALL_MS;
        launch.shots.fragments = {};
        launch.shots.fragments[fragment::KIND] = std::to_underlying(Fragments::CHAIN);
        launch.shots.fragments[fragment::SOUND] = table_sound_id(ids::bt_effect(ids::BtSound::TONGUE_LASH));
        launch.shots.fragments[chain_fragment::LEFT] = length - 1;
    });
    return weapon;
}

WeaponDef tasty_worm_lick(const WeaponDef& bazooka) {
    WeaponDef weapon = chain(bazooka, Flight::STICKY, ids::BtSprite::LICK_BALL, LICK_BALLS);
    change_weapon_settings<LaunchSettings>(
        weapon, [](LaunchSettings& launch) { set_blast(launch.shots.first_shot, LICK_BLAST, 0); });
    return weapon;
}

WeaponDef worm_stinger(const WeaponDef& bazooka) {
    return chain(bazooka, Flight::STINGER, ids::BtSprite::STINGER_TIP, STINGERS);
}

// The weapons of close combat: the Prod with another blow
// (weapons/close_quarters.hh).
WeaponDef close_weapon(const WeaponDef& prod, CloseBlow blow) {
    WeaponDef weapon = prod;
    change_weapon_settings<ProdSettings>(weapon, [blow](ProdSettings& settings) { settings.blow = blow; });
    return weapon;
}

// The Worm Charm (Worms Clan Wars): its worm's bounce setting chooses its luck
// (weapons/worm_charm.hh).
WeaponDef worm_charm(const WeaponDef& dynamite) {
    WeaponDef weapon = set_down(dynamite, Flight::CHARM, ids::BtSprite::CHARM_GOOD, 0);
    turn_goes_on(weapon);
    change_weapon_settings<LaunchSettings>(weapon,
                                           [](LaunchSettings& launch) { launch.shots.first_shot.bounce_percent = 0; });
    return weapon;
}

// The Drone (Worms W.M.D): it fetches crates (weapons/drone.hh).
WeaponDef drone(const WeaponDef& dynamite) {
    WeaponDef weapon = set_down(dynamite, Flight::DRONE, ids::BtSprite::DRONE, 0);
    turn_goes_on(weapon);
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& flying = launch.shots.first_shot;
        flying.hits = 0;
        flying.extra_layers = LANDSCAPE_LAYER | WATER_LAYER;
        flying.detonation = Detonation::ACTS;
        flying.gravity_percent = DRONE_GRAVITY_PERCENT;
        flying.fuse_ms = DRONE_FLIES_MS;
        flying.flight_sound = bt_looping_sound_id(ids::BtSound::DRONE_FLY);
    });
    return weapon;
}

// The W1 Rocket (Worms W.M.D): its worm's fuse setting chooses how many turns
// the point waits for it (weapons/sky_drops.hh).
WeaponDef w1_rocket(const WeaponDef& air_strike) {
    WeaponDef weapon = pointed_weapon(air_strike, Flight::ROCKET_WAITING, ids::BtSprite::W1_ROCKET);
    const ShotConfig missile = drop_shots(strike_settings(air_strike)).first_shot;
    change_strike_settings(weapon, [&missile](AirStrikeWeapon& strike) {
        ShotSet shots = drop_shots(strike);
        shots.first_shot.fuse_ms = 0;
        // It is ordered now and comes later.
        strike.sound = table_sound_id(ids::EffectSample::COMMUNICATOR);
        ShotConfig& rocket = shots.second_shot;
        rocket = missile;
        rocket.sprite = std::to_underlying(ids::BtSprite::W1_ROCKET);
        rocket.hits = STRUCK_IN_FLIGHT;
        rocket.gravity_percent = FULL_PERCENT;
        rocket.wind_percent = 0;
        rocket.fuse_ms = FALL_MS;
        rocket.flight_sound = bt_looping_sound_id(ids::BtSound::ROCKET_FALL);
        set_blast(rocket, ROCKET_BLAST, 0);
        shots.fragments[fragment::KIND] = std::to_underlying(Fragments::FIRE);
        shots.fragments[fire_fragment::FLAMES] = ROCKET_FLAMES;
        shots.fragments[fire_fragment::SPREAD_MS] = ROCKET_SPREAD_MS;
        shots.fragments[fire_fragment::LIFETIME_MS] = ROCKET_BURNS_MS;
        shots.fragments[fire_fragment::LASTING] = ROCKET_FIRE_LASTS;
        set_drop_shots(strike, shots);
    });
    return weapon;
}

// The Canned Heat (Worms 3): five cans thrown one after another.
WeaponDef canned_heat(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& can = launch.shots.first_shot;
        can.sprite = std::to_underlying(ids::BtSprite::CANNED_HEAT);
        can.explosion_size = CAN_BLAST;
        set_bounce_sound(can, table_sound_id(ids::bt_effect(ids::BtSound::CAN_CLATTER)));
        can.fuse_ms = CAN_FUSE_MS;
        make_pack(launch.shots);
        launch.shots.fragments[pack_fragment::LEFT] = CANS_AFTER_FIRST;
    });
    return weapon;
}

// A thrown weapon that does its work where it comes to rest.
WeaponDef thrown_to_rest(const WeaponDef& grenade, Flight flight, ids::BtSprite sprite, std::int32_t blast) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [&](LaunchSettings& launch) {
        ShotConfig& shot = launch.shots.first_shot;
        shot.flight = flight;
        shot.sprite = std::to_underlying(sprite);
        shot.explosion_size = blast;
        shot.fuse_ms = FALL_MS;
        shot.fuse_shown_ms = 0;
    });
    return weapon;
}

// The Flare (Battle Islands): crates come down near it (weapons/flare.hh).
WeaponDef flare(const WeaponDef& dynamite) {
    WeaponDef weapon = set_down(dynamite, Flight::FLARE, ids::BtSprite::FLARE, 0);
    turn_goes_on(weapon);
    return weapon;
}

// The E.M.P. Grenade (Battle Islands): the Grenade with a pulse for a blast
// (weapons/emp.hh).
WeaponDef emp_grenade(const WeaponDef& grenade) {
    WeaponDef weapon = grenade;
    change_weapon_settings<LaunchSettings>(weapon, [](LaunchSettings& launch) {
        ShotConfig& pulse = launch.shots.first_shot;
        pulse.sprite = std::to_underlying(ids::BtSprite::EMP_GRENADE);
        pulse.explosion_size = 0;
        launch.shots.fragments[fragment::KIND] = std::to_underlying(Fragments::PULSE);
        launch.shots.fragments[pulse_fragment::REACH] = EMP_REACH;
    });
    return weapon;
}

}  // namespace

void fill_bt_defaults(std::array<WeaponDef, BT_KIND_COUNT>& weapons, const std::array<WeaponDef, WEAPON_COUNT>& wa,
                      const std::array<BtWeaponRow, BT_WEAPON_COUNT>& rows) {
    weapons = {};
    weapons[ids::bt_weapon_index(Weapon::HOMING_CLUSTER_BOMB)] =
        homing_cluster_bomb(wa_weapon(wa, Weapon::CLUSTER_BOMB));
    weapons[ids::bt_weapon_index(Weapon::HOMING_AIR_STRIKE)] = homing_air_strike(wa_weapon(wa, Weapon::AIR_STRIKE));
    weapons[ids::bt_weapon_index(Weapon::CLONED_SHEEP)] =
        cloned_sheep(wa_weapon(wa, Weapon::MAD_COW), wa_weapon(wa, Weapon::SHEEP));
    weapons[ids::bt_weapon_index(Weapon::BOOMERANG)] = boomerang(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::STICKY_GRENADE)] = sticky_grenade(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::BUFFALO_OF_LIES)] = buffalo_of_lies(wa_weapon(wa, Weapon::SHEEP));
    weapons[ids::bt_weapon_index(Weapon::BLACK_HOLE_GRENADE)] = black_hole_grenade(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::SENTRY_GUN)] = sentry_gun(wa_weapon(wa, Weapon::DYNAMITE));
    weapons[ids::bt_weapon_index(Weapon::BUNKER_BUSTER)] = bunker_buster(wa_weapon(wa, Weapon::AIR_STRIKE));
    weapons[ids::bt_weapon_index(Weapon::SUPER_BUNKER_BUSTER)] = super_bunker_buster(wa_weapon(wa, Weapon::AIR_STRIKE));
    weapons[ids::bt_weapon_index(Weapon::GAS_PUMP)] = gas_pump(wa_weapon(wa, Weapon::FLAME_THROWER));
    weapons[ids::bt_weapon_index(Weapon::POISON_STRIKE)] = poison_strike(wa_weapon(wa, Weapon::AIR_STRIKE));
    weapons[ids::bt_weapon_index(Weapon::FERRETS)] = ferrets(wa_weapon(wa, Weapon::SHEEP));
    weapons[ids::bt_weapon_index(Weapon::TERMITES)] = termites(wa_weapon(wa, Weapon::DYNAMITE));
    weapons[ids::bt_weapon_index(Weapon::GAS_GRENADE)] = gas_grenade(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::OMG_STRIKE)] = omg_strike(wa_weapon(wa, Weapon::AIR_STRIKE));

    weapons[ids::bt_weapon_index(Weapon::WORSHIP)] = worship(wa_weapon(wa, Weapon::DYNAMITE));
    weapons[ids::bt_weapon_index(Weapon::ELECTROMAGNET)] = electromagnet(wa_weapon(wa, Weapon::DYNAMITE));
    weapons[ids::bt_weapon_index(Weapon::PHONE_BATTERY)] = phone_battery(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::UNWANTED_PRESENT)] = unwanted_present(wa_weapon(wa, Weapon::DYNAMITE));
    weapons[ids::bt_weapon_index(Weapon::MARKED_FOR_DEATH)] =
        pointed_weapon(wa_weapon(wa, Weapon::AIR_STRIKE), Flight::MARK, ids::BtSprite::DEATH_MARK);
    weapons[ids::bt_weapon_index(Weapon::STEAL)] =
        pointed_weapon(wa_weapon(wa, Weapon::AIR_STRIKE), Flight::STEAL, ids::BtSprite::DEATH_MARK);
    weapons[ids::bt_weapon_index(Weapon::LIGHTNING_STRIKE)] =
        pointed_weapon(wa_weapon(wa, Weapon::AIR_STRIKE), Flight::LIGHTNING, ids::BtSprite::LIGHTNING_BOLT);
    weapons[ids::bt_weapon_index(Weapon::EMERGENCY_TELEPORT)] = emergency_teleport(wa_weapon(wa, Weapon::TELEPORT));

    weapons[ids::bt_weapon_index(Weapon::SHEEP_ON_A_ROPE)] = sheep_on_a_rope(wa_weapon(wa, Weapon::SHEEP));
    weapons[ids::bt_weapon_index(Weapon::MOLE_GRENADE)] =
        mole_grenade(wa_weapon(wa, Weapon::CLUSTER_BOMB), wa_weapon(wa, Weapon::MOLE_BOMB));
    weapons[ids::bt_weapon_index(Weapon::CHAINSAW)] = chainsaw(wa_weapon(wa, Weapon::AXE));
    weapons[ids::bt_weapon_index(Weapon::MEGA_MORTAR)] = mega_mortar(wa_weapon(wa, Weapon::MORTAR));
    weapons[ids::bt_weapon_index(Weapon::WHOOPSIE_CUSHION)] = whoopsie_cushion(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::WINGED_MONKEY)] =
        pointed_weapon(wa_weapon(wa, Weapon::AIR_STRIKE), Flight::MONKEY, ids::BtSprite::WINGED_MONKEY);
    weapons[ids::bt_weapon_index(Weapon::BOGGY_B)] = boggy_b(wa_weapon(wa, Weapon::AIR_STRIKE));
    weapons[ids::bt_weapon_index(Weapon::BOVINE_BLITZ)] = bovine_blitz(wa_weapon(wa, Weapon::AIR_STRIKE));
    weapons[ids::bt_weapon_index(Weapon::TELEPORT_GUN)] = teleport_gun(wa_weapon(wa, Weapon::BAZOOKA));
    weapons[ids::bt_weapon_index(Weapon::TELESWAP)] =
        pointed_weapon(wa_weapon(wa, Weapon::AIR_STRIKE), Flight::SWAP, ids::BtSprite::TELEPORT_BOLT);
    weapons[ids::bt_weapon_index(Weapon::TELESHIELD)] =
        pointed_weapon(wa_weapon(wa, Weapon::AIR_STRIKE), Flight::SHIELD, ids::BtSprite::BUBBLE_SHIELD);
    weapons[ids::bt_weapon_index(Weapon::KNOCK_OUT)] = close_weapon(wa_weapon(wa, Weapon::PROD), CloseBlow::KNOCK_OUT);
    weapons[ids::bt_weapon_index(Weapon::CRATE_STRIKE)] =
        pointed_weapon(wa_weapon(wa, Weapon::AIR_STRIKE), Flight::CRATE_DROP, ids::BtSprite::PARATROOPER);
    weapons[ids::bt_weapon_index(Weapon::EQUALISER)] =
        close_weapon(wa_weapon(wa, Weapon::PROD), CloseBlow::SHARE_HEALTH);
    weapons[ids::bt_weapon_index(Weapon::GRAVEDIGGER)] =
        close_weapon(wa_weapon(wa, Weapon::PROD), CloseBlow::DIG_GRAVE);
    weapons[ids::bt_weapon_index(Weapon::WORM_CHARM)] = worm_charm(wa_weapon(wa, Weapon::DYNAMITE));

    weapons[ids::bt_weapon_index(Weapon::DRONE)] = drone(wa_weapon(wa, Weapon::DYNAMITE));
    weapons[ids::bt_weapon_index(Weapon::TASTY_WORM_LICK)] = tasty_worm_lick(wa_weapon(wa, Weapon::BAZOOKA));
    weapons[ids::bt_weapon_index(Weapon::WORM_STINGER)] = worm_stinger(wa_weapon(wa, Weapon::BAZOOKA));
    weapons[ids::bt_weapon_index(Weapon::W1_ROCKET)] = w1_rocket(wa_weapon(wa, Weapon::AIR_STRIKE));

    weapons[ids::bt_weapon_index(Weapon::NORAS_VIRUS)] = close_weapon(wa_weapon(wa, Weapon::PROD), CloseBlow::SNEEZE);
    weapons[ids::bt_weapon_index(Weapon::CANNED_HEAT)] = canned_heat(wa_weapon(wa, Weapon::GRENADE));
    weapons[ids::bt_weapon_index(Weapon::HAILEYS_COMET)] =
        thrown_to_rest(wa_weapon(wa, Weapon::GRENADE), Flight::BEACON, ids::BtSprite::FLARE_SPIN, COMET_BLAST);
    weapons[ids::bt_weapon_index(Weapon::DICE_BOMB)] =
        thrown_to_rest(wa_weapon(wa, Weapon::GRENADE), Flight::DICE, ids::BtSprite::DICE, 0);
    weapons[ids::bt_weapon_index(Weapon::CRACKER_JACK)] = close_weapon(wa_weapon(wa, Weapon::PROD), CloseBlow::SNAP);
    weapons[ids::bt_weapon_index(Weapon::VOODOO_DOLL)] =
        thrown_to_rest(wa_weapon(wa, Weapon::GRENADE), Flight::VOODOO, ids::BtSprite::VOODOO_DOLL, 0);
    weapons[ids::bt_weapon_index(Weapon::FLARE)] = flare(wa_weapon(wa, Weapon::DYNAMITE));
    weapons[ids::bt_weapon_index(Weapon::EMP_GRENADE)] = emp_grenade(wa_weapon(wa, Weapon::GRENADE));

    for (std::size_t kind = 0; kind < BT_WEAPON_COUNT; ++kind) {
        weapons[kind].drop_weight = math::wrapping_mul(rows[kind].crates, CRATE_WEIGHT_PER_STEP) & CRATE_WEIGHT_MASK;
        weapons[kind].crate_payload = 1;
    }
}

}  // namespace wh::sim::setup::weapon_defaults
