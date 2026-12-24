// SPDX-License-Identifier: GPL-3.0-or-later
// Hands that miss as a player's do.
#include <wh/bot/misses.hh>

#include <wh/bot/rehearsal.hh>

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace wh::bot {

namespace {

constexpr std::int32_t HUNDREDTHS = 100;

// A draw off a bell curve of spread `spread`: the mean of BELLS even draws,
// scaled to it.
class Bell {
public:
    explicit Bell(std::uint32_t seed) : seed_(seed) {}

    std::int32_t off(std::int32_t spread) {
        // The sum of twelve even draws of a range has that range as its
        // spread.
        constexpr std::uint32_t BELLS = 12;
        constexpr std::int64_t RANGE = 1024;
        std::int64_t sum = 0;
        for (std::uint32_t bell = 0; bell < BELLS; ++bell) {
            sum += static_cast<std::int64_t>(luck_after(seed_, ++drawn_) % static_cast<std::uint32_t>(RANGE));
        }

        const std::int64_t centred = sum - (std::int64_t{BELLS} * (RANGE - 1) / 2);
        return static_cast<std::int32_t>(centred * spread / RANGE);
    }

private:
    std::uint32_t seed_ = 0;
    std::uint32_t drawn_ = 0;
};

// `hundredths` as a whole number, the nearest.
std::int32_t whole(std::int32_t hundredths) {
    return (hundredths + (hundredths < 0 ? -HUNDREDTHS / 2 : HUNDREDTHS / 2)) / HUNDREDTHS;
}

}  // namespace

Spread spread_of(Difficulty difficulty) {
    switch (difficulty) {
    case Difficulty::EASY:
        return {.aim = 3 * AIM_STEP, .power = 250, .point = 2500, .late = 2500};
    case Difficulty::MEDIUM:
        return {.aim = AIM_STEP * 5 / 4, .power = 100, .point = 1000, .late = 1200};
    case Difficulty::HARD:
        return {.aim = AIM_STEP * 2 / 5, .power = 35, .point = 300, .late = 500};
    case Difficulty::EXPERT:
        break;
    }

    return {};
}

Plan missed(const Plan& plan, const Spread& spread, std::uint32_t draw) {
    Plan off = plan;
    Bell bell(draw);
    Weapon chosen = Weapon::NONE;
    for (Step& step : off.steps) {
        if (step.what == Do::SELECT) {
            chosen = step.weapon;
        } else if (step.what == Do::TAP && step.key == Key::E) {
            // In or at a vehicle there is no item to choose.
            chosen = Weapon::TANK_GUN;
        }

        switch (chosen) {
        case Weapon::NONE:
        case Weapon::NINJA_ROPE:
        case Weapon::BUNGEE:
        case Weapon::TELEPORT:
        case Weapon::GIRDER:
        case Weapon::BRIDGEKIT:
            continue;
        default:
            break;
        }

        if (step.what == Do::AIM) {
            step.a += bell.off(spread.aim);
        } else if (step.what == Do::HOLD && step.key == Key::SPACE) {
            step.a = std::max(step.a + whole(bell.off(spread.power)), 1);
        } else if (step.what == Do::WATCH) {
            step.b += std::abs(whole(bell.off(spread.late)));
        } else if (step.what == Do::DRIVE) {
            step.a += whole(bell.off(spread.point));
        } else if (step.what == Do::POINT) {
            step.a += whole(bell.off(spread.point));
            step.b += whole(bell.off(spread.point));
        }
    }

    return off;
}

}  // namespace wh::bot
