// SPDX-License-Identifier: GPL-3.0-or-later
// libFuzzer target for wh::match_setup::bt_choice_of. Whatever choice the
// bytes read as, its own bytes read as the same one, the rows it doesn't name
// as the starting ones.
#include <wh/match_setup/bt_rules.hh>
#include <wh/sim/setup/bt_choice.hh>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <span>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    auto choice = wh::match_setup::bt_choice_of(std::span(data, size));
    choice.rows = choice.rows.value_or(wh::sim::setup::bt_starting_rows());
    if (wh::match_setup::bt_choice_of(wh::match_setup::bt_rules_bytes(choice)) != choice) {
        std::terminate();
    }

    return 0;
}
