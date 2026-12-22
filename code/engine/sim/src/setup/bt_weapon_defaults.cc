// SPDX-License-Identifier: GPL-3.0-or-later
// Bait & Tackle's kinds' built-in definitions. Worms 2's three weapons that
// WA never had are its Cluster Bomb, Air Strike and Mad Cows with one thing
// changed each, so each starts from WA's definition of that weapon and keeps
// its sounds and looks, as Worms 2's do. The later games' weapons start from
// the WA weapon nearest them.
#include <setup/bt_weapon_defaults.hh>

#include <weapons/homing_shot.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/walking_shot.hh>
#include <weapons/weapon_settings.hh>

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

// The Gas Pump pumps for 100 frames, Reloaded's fuel.
constexpr std::int32_t GAS_PUMP_FUEL = 100;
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
constexpr ShotJump FERRET_LEAP{.degrees = 25, .power = 100};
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
        ShotSet shots = drop_shots(strike);
        ShotConfig& beam = shots.first_shot;
        beam.flight = Flight::LASER;
        beam.sprite = std::to_underlying(ids::BtSprite::LASER);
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

}  // namespace

void fill_bt_defaults(std::array<WeaponDef, BT_WEAPON_COUNT>& weapons, const std::array<WeaponDef, WEAPON_COUNT>& wa,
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

    for (std::size_t kind = 0; kind < BT_WEAPON_COUNT; ++kind) {
        weapons[kind].drop_weight = math::wrapping_mul(rows[kind].crates, CRATE_WEIGHT_PER_STEP) & CRATE_WEIGHT_MASK;
        weapons[kind].crate_payload = 1;
    }
}

}  // namespace wh::sim::setup::weapon_defaults
