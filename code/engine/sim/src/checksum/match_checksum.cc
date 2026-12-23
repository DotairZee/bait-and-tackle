// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sim/checksum/match_checksum.hh>

#include <wh/ids/teams.hh>
#include <wh/sim/checksum/sync_hash.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/state_stream.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace wh::sim {

namespace {

// The collision mask keeps one bit a pixel.
constexpr std::size_t MASK_BITS_PER_PIXEL = 1;
constexpr std::uint32_t BITS_PER_WORD = 32;
constexpr std::uint32_t BITS_PER_BYTE = 8;

}  // namespace

// The landscape's checksum. The picture's checksum compares
// its row count and row length signed, so a negative size hashes as nothing.
std::uint32_t landscape_checksum(const Landscape& landscape) {
    const CollisionMask& mask = landscape.mask;
    return hash_bitmap({.pixels = mask.rows,
                        .width = static_cast<std::size_t>(std::max(mask.width, 0)),
                        .rows = static_cast<std::size_t>(std::max(mask.height, 0)),
                        .stride = mask.stride,
                        .bits_per_pixel = MASK_BITS_PER_PIXEL});
}

// The local checksum's broadcast and the sync point's single pass: record 0
// folded from 0, plus the landscape's part.
std::uint32_t match_checksum(const MatchState& state) {
    const std::uint32_t checksum = hash_bytes(write_state(state).hashed) + landscape_checksum(state.landscape);
    return state.setup.bt.on ? checksum + bt_checksum(state) : checksum;
}

// Each alliance's counts and delays of the first eight kinds in turn, four
// bytes each, lowest first; then, for each other kind an alliance has a count
// or a delay of, the alliance, the kind, the count and the delay; then each
// marked worm; with crafting on each alliance's bench; and under a sudden death
// rule of B&T's what it counted. A match without the later kinds, or without
// crafting, so has the checksum it had before there was any.
std::uint32_t bt_checksum(const MatchState& state) {
    std::vector<std::uint8_t> bytes;
    const auto add = [&bytes](std::int32_t value) {
        const auto word = static_cast<std::uint32_t>(value);
        for (std::uint32_t shift = 0; shift < BITS_PER_WORD; shift += BITS_PER_BYTE) {
            bytes.push_back(static_cast<std::uint8_t>(word >> shift));
        }
    };

    constexpr std::size_t FIRST_KINDS = 8;
    // WA's six alliances' whatever the match's teams, and a wide match's.
    const std::size_t alliances = ids::team_slots(state.settings.team_count);
    for (const BtInventory& inventory : std::span(state.bt.inventories).first(alliances)) {
        std::ranges::for_each(std::span(inventory.counts).first(FIRST_KINDS), add);
        std::ranges::for_each(std::span(inventory.delays).first(FIRST_KINDS), add);
    }

    for (std::size_t alliance = 0; alliance < state.bt.inventories.size(); ++alliance) {
        const BtInventory& inventory = state.bt.inventories.at(alliance);
        for (std::size_t kind = FIRST_KINDS; kind < BT_KIND_COUNT; ++kind) {
            if (inventory.counts.at(kind) != 0 || inventory.delays.at(kind) != 0) {
                add(static_cast<std::int32_t>(alliance));
                add(static_cast<std::int32_t>(kind));
                add(inventory.counts.at(kind));
                add(inventory.delays.at(kind));
            }
        }
    }

    // The marked worms. Whose each grave is follows from the worms and the
    // gravestones, which the stream has.
    for (std::size_t team = 0; team < BT_TEAMS; ++team) {
        for (std::size_t slot = 0; slot < BT_WORMS; ++slot) {
            const std::int32_t mark = state.bt.marks.at(team).at(slot);
            if (mark != 0) {
                add(static_cast<std::int32_t>(team));
                add(static_cast<std::int32_t>(slot));
                add(mark);
            }
        }
    }

    if (state.setup.bt.crafting.on) {
        for (const CraftingBench& bench : std::span(state.bt.crafting.benches).first(alliances)) {
            std::ranges::for_each(bench.parts, add);
            add(std::to_underlying(bench.making));
            add(bench.used);
            add(bench.next_order);
        }
    }

    // The shielded worms, the sleepers and the licked, a number past any alliance
    // first, so that none reads as anything before.
    constexpr std::int32_t SHIELDED = 100;
    constexpr std::int32_t ASLEEP = 101;
    constexpr std::int32_t LICKED = 102;
    for (std::size_t team = 0; team < BT_TEAMS; ++team) {
        for (std::size_t slot = 0; slot < BT_WORMS; ++slot) {
            const auto name = [&](std::int32_t what) {
                add(what);
                add(static_cast<std::int32_t>(team));
                add(static_cast<std::int32_t>(slot));
            };
            if (state.bt.shields.at(team).at(slot) != 0) {
                name(SHIELDED);
            }

            if (state.bt.asleep.at(team).at(slot) != 0) {
                name(ASLEEP);
            }

            if (state.bt.licked.at(team).at(slot) != 0) {
                name(LICKED);
                add(state.bt.licked.at(team).at(slot));
            }
        }
    }

    // What the attack under way with a vehicle has done to each worm.
    constexpr std::int32_t HURT = 103;
    if (state.bt.mounted_most != 0) {
        add(HURT);
        add(state.bt.mounted_most);
        for (std::size_t team = 0; team < BT_TEAMS; ++team) {
            std::ranges::for_each(state.bt.mounted_hurt.at(team), add);
        }
    }

    if (state.setup.bt.sudden_death != SuddenDeathRule{}) {
        const SuddenDeathCount& count = state.bt.sudden_death;
        for (const std::int32_t value :
             {count.worms, count.teams, count.turns, count.alive, count.quiet_turns, count.dry_turns}) {
            add(value);
        }
    }

    return hash_bytes(bytes);
}

// The game's snapshot branch sets a flag and stores the frame counter,
// already moved on by the step. The counter only grows
// between snapshots, so the two match only after the step that took it.
bool took_sync_point(const MatchState& state) {
    const TurnSync& sync = state.transient.sync;
    return sync.snapshot_taken != 0 && sync.snapshot_frame == state.data.frame.frame;
}

}  // namespace wh::sim
