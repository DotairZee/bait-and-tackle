// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sim/checksum/match_checksum.hh>

#include <wh/sim/checksum/sync_hash.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/state_stream.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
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

// Each count and delay of each alliance in turn, and under a sudden death rule
// of B&T's what it counted, four bytes each, lowest first.
std::uint32_t bt_checksum(const MatchState& state) {
    std::vector<std::uint8_t> bytes;
    const auto add = [&bytes](std::int32_t value) {
        const auto word = static_cast<std::uint32_t>(value);
        for (std::uint32_t shift = 0; shift < BITS_PER_WORD; shift += BITS_PER_BYTE) {
            bytes.push_back(static_cast<std::uint8_t>(word >> shift));
        }
    };

    for (const BtInventory& inventory : state.bt.inventories) {
        std::ranges::for_each(inventory.counts, add);
        std::ranges::for_each(inventory.delays, add);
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
