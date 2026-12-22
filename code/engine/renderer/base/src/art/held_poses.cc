// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/renderer/art/held_poses.hh>

#include <wh/assets/pictures/rgb.hh>
#include <wh/assets/sprites/sprite.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/art/bt_art.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace wh::renderer {

namespace {

using ids::Sprite;
using ids::Weapon;

// The palette's indices, 0 for nothing drawn.
constexpr std::size_t INDICES = 256;
// The poses that must agree on a pixel for it to be the worm's: two weapons of
// one colour are not enough among many.
constexpr std::size_t MANY = 8;

constexpr int agreeing(std::size_t poses) { return poses < MANY ? 2 : 3; }

// The game's poses drawn over the same worm with the same hand, level ground's:
// drawing a thrown weapon or one set down, and taking aim with a thrown one.
constexpr std::array DRAWS{Sprite::WGRNLNK, Sprite::WCLSLNK, Sprite::WBANLNK, Sprite::WPBMLNK,
                           Sprite::WHGRLNK, Sprite::WDYNLNK, Sprite::WVASLNK, Sprite::WMINLNK};
constexpr std::array AIMS{Sprite::WTHRGRN, Sprite::WTHRCLS, Sprite::WTHRBAN, Sprite::WTHRPBM, Sprite::WTHRHGR};

// bt.dir's name for each kind but the Gas Pump, which is the game's own Flame
// Thrower turned green.
constexpr std::array NAMES{
    std::pair{Weapon::BOOMERANG, std::string_view("boomerang")},
    std::pair{Weapon::STICKY_GRENADE, std::string_view("sticky-grenade")},
    std::pair{Weapon::BLACK_HOLE_GRENADE, std::string_view("black-hole-grenade")},
    std::pair{Weapon::SENTRY_GUN, std::string_view("sentry-gun")},
    std::pair{Weapon::BUFFALO_OF_LIES, std::string_view("buffalo")},
    std::pair{Weapon::GAS_GRENADE, std::string_view("gas-grenade")},
    std::pair{Weapon::FERRETS, std::string_view("ferret")},
    std::pair{Weapon::TERMITES, std::string_view("termite")},
    std::pair{Weapon::WORSHIP, std::string_view("totem")},
    std::pair{Weapon::ELECTROMAGNET, std::string_view("electromagnet")},
    std::pair{Weapon::UNWANTED_PRESENT, std::string_view("present")},
    std::pair{Weapon::PHONE_BATTERY, std::string_view("phone-battery")},
    std::pair{Weapon::MOLE_GRENADE, std::string_view("mole-grenade")},
    std::pair{Weapon::WHOOPSIE_CUSHION, std::string_view("whoopsie")},
    std::pair{Weapon::HAILEYS_COMET, std::string_view("flare")},
    std::pair{Weapon::CANNED_HEAT, std::string_view("can")},
    std::pair{Weapon::DICE_BOMB, std::string_view("die")},
    std::pair{Weapon::VOODOO_DOLL, std::string_view("voodoo-doll")},
    std::pair{Weapon::EMP_GRENADE, std::string_view("emp-grenade")},
    std::pair{Weapon::WORM_CHARM, std::string_view("charm")},
    std::pair{Weapon::FLARE, std::string_view("flare")},
    std::pair{Weapon::DRONE, std::string_view("drone")},
};
static_assert(NAMES.size() + 1 == ids::HELD_POSES.size());

// bt.dir's strip for each of ids::HELD_OVERLAYS.
constexpr std::array<std::string_view, ids::HELD_OVERLAYS.size()> OVERLAY_STRIPS{
    "teleport-gun-draw", "teleport-gun-aim", "stinger-draw",  "stinger-aim",    "tongue-draw",
    "tongue-aim",        "chainsaw-draw",    "chainsaw-hold", "chainsaw-swing", "chainsaw-back",
    "glove-draw",        "glove-out",        "glove-back",    "spade-draw",     "spade-out",
    "spade-back",        "cracker-draw",     "cracker-out",   "cracker-back",   "virus-draw",
    "virus-out",         "virus-back",       "luzi-draw",     "luzi-aim",       "luzi-aim",
};

using Colours = std::array<bool, INDICES>;

// A pose's stance: its first sprite's, or one of the two after it.
const StaticSprite* find_pose(const SpriteSet& sprites, Sprite first, std::uint16_t stance) {
    return sprites.find_static(std::uint32_t{std::to_underlying(first)} + stance);
}

// The colours of a worm with nothing in its hand: the first frame of drawing
// a weapon, before it shows, and the arm that threw one.
std::optional<Colours> worm_colours(const SpriteSet& sprites, std::uint16_t stance) {
    const StaticSprite* draw = find_pose(sprites, Sprite::WGRNLNK, stance);
    const StaticSprite* thrown = find_pose(sprites, Sprite::WTHROW, stance);
    if (draw == nullptr || thrown == nullptr || draw->sprite().frames().empty()) {
        return std::nullopt;
    }

    Colours colours{};
    colours[0] = true;
    const auto add = [&colours](const std::vector<std::uint8_t>& frame) {
        for (const std::uint8_t index : frame) {
            colours[index] = true;
        }
    };
    add(pose_frames(*draw).frames.front());
    for (const auto& frame : pose_frames(*thrown).frames) {
        add(frame);
    }

    return colours;
}

std::optional<PoseFrames> find_bare_pose(const SpriteSet& sprites, std::span<const Sprite> family,
                                         std::uint16_t stance) {
    const auto colours = worm_colours(sprites, stance);
    if (!colours) {
        return std::nullopt;
    }

    std::vector<PoseFrames> poses;
    for (const Sprite first : family) {
        const StaticSprite* pose = find_pose(sprites, first, stance);
        if (pose == nullptr) {
            return std::nullopt;
        }

        poses.push_back(pose_frames(*pose));
    }

    return bare_pose(poses, *colours);
}

// A pixel's place in rows of `stride` pixels.
std::size_t pixel_at(std::int32_t x, std::int32_t y, std::int32_t stride) {
    return (static_cast<std::size_t>(y) * static_cast<std::size_t>(stride)) + static_cast<std::size_t>(x);
}

// A frame's pixels too few of the poses agree on take the index most of their
// neighbours have, from the edges in.
void fill_covered(std::vector<std::uint8_t>& frame, std::vector<bool>& covered, std::int32_t width,
                  std::int32_t height) {
    constexpr int NEIGHBOURS = 3;
    const auto at = [width](std::int32_t x, std::int32_t y) { return pixel_at(x, y, width); };

    for (;;) {
        std::vector<std::pair<std::size_t, std::uint8_t>> filled;
        for (std::int32_t y = 0; y < height; ++y) {
            for (std::int32_t x = 0; x < width; ++x) {
                if (!covered[at(x, y)]) {
                    continue;
                }

                std::array<int, INDICES> seen{};
                int neighbours = 0;
                for (std::int32_t near_y = std::max(y - 1, 0); near_y <= std::min(y + 1, height - 1); ++near_y) {
                    for (std::int32_t near_x = std::max(x - 1, 0); near_x <= std::min(x + 1, width - 1); ++near_x) {
                        if (!covered[at(near_x, near_y)]) {
                            ++seen.at(frame[at(near_x, near_y)]);
                            ++neighbours;
                        }
                    }
                }

                if (neighbours >= NEIGHBOURS) {
                    filled.emplace_back(at(x, y), static_cast<std::uint8_t>(
                                                      std::distance(seen.begin(), std::ranges::max_element(seen))));
                }
            }
        }

        if (filled.empty()) {
            return;
        }

        for (const auto& [place, index] : filled) {
            frame[place] = index;
            covered[place] = false;
        }
    }
}

// The .spr record of `pose`'s frames, played as `like` is, in the bank's
// colours.
class RecordWriter {
public:
    void u8(std::uint8_t value) { bytes_.push_back(value); }

    void u16(std::size_t value) {
        u8(static_cast<std::uint8_t>(value));
        u8(static_cast<std::uint8_t>(value >> 8U));
    }

    void u32(std::size_t value) {
        u16(value);
        u16(value >> 16U);
    }

    void align4() { bytes_.resize((bytes_.size() + 3) & ~std::size_t{3}); }

    // The size, once the record is whole.
    [[nodiscard]] std::vector<std::uint8_t> take() {
        constexpr std::size_t SIZE_AT = 4;
        for (std::size_t byte = 0; byte < 4; ++byte) {
            bytes_[SIZE_AT + byte] = static_cast<std::uint8_t>(bytes_.size() >> (8 * byte));
        }

        return std::move(bytes_);
    }

private:
    std::vector<std::uint8_t> bytes_;
};

std::vector<std::uint8_t> pose_record(const PoseFrames& pose, const assets::Sprite& like,
                                      const assets::PaletteRegistry& bank) {
    constexpr std::size_t FLAGS = 0x8008;  // a palette, 8 bits a pixel
    Colours used{};
    for (const auto& frame : pose.frames) {
        for (const std::uint8_t index : frame) {
            used[index] = true;
        }
    }

    std::array<std::uint8_t, INDICES> file_pixel{};
    std::vector<assets::Rgb> palette;
    for (std::size_t index = 1; index < INDICES; ++index) {
        if (used[index]) {
            palette.push_back(bank.colour(static_cast<std::uint8_t>(index)));
            file_pixel[index] = static_cast<std::uint8_t>(palette.size());
        }
    }

    RecordWriter record;
    record.u32(assets::SPRITE_MAGIC);
    record.u32(0);
    record.u16(FLAGS);
    record.u16(palette.size());
    for (const assets::Rgb& colour : palette) {
        record.u8(colour.red);
        record.u8(colour.green);
        record.u8(colour.blue);
    }

    const auto width = static_cast<std::size_t>(pose.width);
    const auto height = static_cast<std::size_t>(pose.height);
    record.u32(like.animation_rate());
    record.u16(like.playback());
    record.u16(width);
    record.u16(height);
    record.u16(pose.frames.size());
    record.align4();
    for (std::size_t frame = 0; frame < pose.frames.size(); ++frame) {
        record.u32(frame * width * height);
        record.u16(0);
        record.u16(0);
        record.u16(width);
        record.u16(height);
    }

    for (const auto& frame : pose.frames) {
        for (const std::uint8_t index : frame) {
            record.u8(file_pixel[index]);
        }
    }

    record.align4();
    return record.take();
}

// bt.dir's strip of the kind in the pose's frames; none when it lacks it.
std::expected<std::optional<PoseFrames>, SpriteLoadError> read_strip(const assets::DirArchive& bt,
                                                                     const std::string& name,
                                                                     assets::PaletteRegistry& bank) {
    const auto found = bt.find(name);
    if (!found) {
        return std::nullopt;
    }

    const auto record = bt.record(*found);
    if (!record) {
        return std::unexpected(record.error());
    }

    const auto strip = assets::read_sprite(nearest_colours(*record, bank), bank).and_then([](assets::Sprite sprite) {
        return StaticSprite::decode(std::move(sprite), assets::FrameRounding::TRUNCATE);
    });
    if (!strip) {
        return std::unexpected(strip.error());
    }

    return pose_frames(*strip);
}

bool alike(const PoseFrames& one, const PoseFrames& other) {
    return one.width == other.width && one.height == other.height && one.frames.size() == other.frames.size();
}

void lay_over(PoseFrames& pose, const PoseFrames& strip) {
    for (std::size_t frame = 0; frame < pose.frames.size(); ++frame) {
        for (std::size_t pixel = 0; pixel < pose.frames[frame].size(); ++pixel) {
            if (strip.frames[frame][pixel] != 0) {
                pose.frames[frame][pixel] = strip.frames[frame][pixel];
            }
        }
    }
}

struct PoseSprite {
    std::uint16_t id;
    std::expected<StaticSprite, SpriteLoadError> sprite;
};

// The poses of one of the kind's two strips, one for each stance; false when
// something is missing.
std::expected<bool, SpriteLoadFailure> make_poses(const assets::DirArchive& bt, assets::PaletteRegistry& bank,
                                                  const SpriteSet& sprites, std::string_view name,
                                                  std::span<const Sprite> family, std::uint16_t first,
                                                  std::vector<PoseSprite>& made) {
    const auto strip = read_strip(bt, std::string(name), bank);
    if (!strip) {
        return std::unexpected(SpriteLoadFailure{.id = first, .error = strip.error()});
    }

    if (!*strip) {
        return false;
    }

    for (std::uint16_t stance = 0; stance < ids::HELD_STANCES; ++stance) {
        auto pose = find_bare_pose(sprites, family, stance);
        if (!pose || !alike(*pose, **strip)) {
            return false;
        }

        lay_over(*pose, **strip);
        const auto id = static_cast<std::uint16_t>(first + stance);
        made.push_back({.id = id, .sprite = pose_sprite(*pose, *find_pose(sprites, family.front(), stance), bank)});
    }

    return true;
}

// The frame of a pose of `frames` under an overlay's frame.
std::size_t frame_under(ids::PoseOrder order, std::size_t frame, std::size_t frames) {
    switch (order) {
    case ids::PoseOrder::FIRST:
        return 0;
    case ids::PoseOrder::LAST:
        return frames - 1;
    case ids::PoseOrder::BACK:
        return frames - 1 - frame;
    default:
        return frame;
    }
}

// The pose an overlay's strip is drawn over, a frame for each of the strip's
// and as wide as it, the pose in the middle; none when they don't fit.
std::optional<PoseFrames> pose_under(const PoseFrames& pose, ids::PoseOrder order, const PoseFrames& strip) {
    const bool one = order == ids::PoseOrder::FIRST || order == ids::PoseOrder::LAST;
    const std::size_t frames = strip.frames.size();
    if (pose.frames.empty() || (!one && pose.frames.size() != frames) || strip.width < pose.width ||
        strip.height != pose.height) {
        return std::nullopt;
    }

    const std::int32_t margin = (strip.width - pose.width) / 2;
    PoseFrames under{.width = strip.width, .height = strip.height};
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto& from = pose.frames[frame_under(order, frame, pose.frames.size())];
        std::vector<std::uint8_t> pixels(pixel_at(0, strip.height, strip.width));
        for (std::int32_t y = 0; y < pose.height; ++y) {
            const auto row = std::span(from).subspan(pixel_at(0, y, pose.width), static_cast<std::size_t>(pose.width));
            std::ranges::copy(row, pixels.begin() + static_cast<std::ptrdiff_t>(pixel_at(margin, y, strip.width)));
        }

        under.frames.push_back(std::move(pixels));
    }

    return under;
}

// The three sprites of an overlay; false when something is missing.
std::expected<bool, SpriteLoadFailure> make_overlay(const assets::DirArchive& bt, assets::PaletteRegistry& bank,
                                                    const SpriteSet& sprites, std::size_t overlay,
                                                    std::vector<PoseSprite>& made) {
    const ids::HeldOverlay& held = ids::HELD_OVERLAYS[overlay];
    const std::uint16_t first = ids::overlay_sprite(overlay);
    const auto strip = read_strip(bt, std::format("held\\{}.spr", OVERLAY_STRIPS[overlay]), bank);
    if (!strip) {
        return std::unexpected(SpriteLoadFailure{.id = first, .error = strip.error()});
    }

    if (!*strip) {
        return false;
    }

    for (std::uint16_t stance = 0; stance < ids::HELD_STANCES; ++stance) {
        const StaticSprite* played = find_pose(sprites, held.pose, stance);
        const StaticSprite* worm = find_pose(sprites, held.under, stance);
        if (played == nullptr || worm == nullptr) {
            return false;
        }

        auto pose = pose_under(pose_frames(*worm), held.order, **strip);
        if (!pose) {
            return false;
        }

        lay_over(*pose, **strip);
        const auto id = static_cast<std::uint16_t>(first + stance);
        made.push_back({.id = id, .sprite = pose_sprite(*pose, *played, bank)});
    }

    return true;
}

// Whether a colour is a red of the Flame Thrower's: more than half as much
// again of it as of green.
bool red_metal(const assets::Rgb& colour) {
    return 2 * int{colour.red} > 3 * int{colour.green} && colour.red > colour.blue;
}

// The Flame Thrower's poses from `from` on with the weapon's reds as greens of
// the same strength, for the Gas Pump; false when one is missing.
std::expected<bool, SpriteLoadFailure> make_green_poses(assets::PaletteRegistry& bank, const SpriteSet& sprites,
                                                        Sprite from, std::uint16_t first,
                                                        std::vector<PoseSprite>& made) {
    for (std::uint16_t stance = 0; stance < ids::HELD_STANCES; ++stance) {
        // The poses made before this one needed the worm's colours too.
        const Colours worm = worm_colours(sprites, stance).value_or(Colours{});
        const StaticSprite* game = find_pose(sprites, from, stance);
        if (game == nullptr) {
            return false;
        }

        std::array<std::uint8_t, INDICES> turned{};
        for (std::size_t index = 0; index < INDICES; ++index) {
            turned[index] = static_cast<std::uint8_t>(index);
            const assets::Rgb colour = bank.colour(static_cast<std::uint8_t>(index));
            if (worm[index] || !red_metal(colour)) {
                continue;
            }

            // The bank has colours: this one is one of them.
            const assets::Rgb green{.red = colour.green, .green = colour.red, .blue = colour.blue};
            turned[index] = bank.find_nearest(green).value_or(assets::NearestColour{}).index;
        }

        PoseFrames pose = pose_frames(*game);
        for (auto& frame : pose.frames) {
            std::ranges::transform(frame, frame.begin(), [&](std::uint8_t index) { return turned[index]; });
        }

        const auto id = static_cast<std::uint16_t>(first + stance);
        made.push_back({.id = id, .sprite = pose_sprite(pose, *game, bank)});
    }

    return true;
}

}  // namespace

std::expected<StaticSprite, SpriteLoadError> pose_sprite(const PoseFrames& pose, const StaticSprite& like,
                                                         assets::PaletteRegistry& bank) {
    return assets::read_sprite(pose_record(pose, like.sprite(), bank), bank)
        .and_then([&like](assets::Sprite sprite) { return StaticSprite::decode(std::move(sprite), like.rounding()); })
        .transform_error([](assets::SpriteError error) { return SpriteLoadError(error); });
}

PoseFrames pose_frames(const StaticSprite& sprite) {
    const std::int32_t width = sprite.sprite().width();
    const std::int32_t height = sprite.sprite().height();
    PoseFrames pose{.width = width, .height = height};
    for (std::size_t frame = 0; frame < sprite.sprite().frames().size(); ++frame) {
        const assets::SpriteFrame& rect = sprite.sprite().frames()[frame];
        const IndexedImage& image = sprite.frame_image(frame);
        std::vector<std::uint8_t> pixels(pixel_at(0, height, width));
        for (std::int32_t y = std::max(-rect.top, 0); y < std::min(image.height, height - rect.top); ++y) {
            for (std::int32_t x = std::max(-rect.left, 0); x < std::min(image.width, width - rect.left); ++x) {
                pixels[pixel_at(rect.left + x, rect.top + y, width)] = image.pixels[pixel_at(x, y, image.stride)];
            }
        }

        pose.frames.push_back(std::move(pixels));
    }

    return pose;
}

std::optional<PoseFrames> bare_pose(std::span<const PoseFrames> poses, std::span<const bool> worm) {
    if (poses.empty() || std::ranges::any_of(poses, [&](const PoseFrames& pose) { return !alike(pose, poses[0]); })) {
        return std::nullopt;
    }

    PoseFrames bare{.width = poses[0].width, .height = poses[0].height};
    for (std::size_t frame = 0; frame < poses[0].frames.size(); ++frame) {
        std::vector<std::uint8_t> pixels(poses[0].frames[frame].size());
        std::vector<bool> covered(pixels.size());
        for (std::size_t pixel = 0; pixel < pixels.size(); ++pixel) {
            std::array<int, INDICES> seen{};
            for (const PoseFrames& pose : poses) {
                const std::uint8_t index = pose.frames[frame][pixel];
                seen.at(index) += worm[index] ? 1 : 0;
            }

            const auto most = std::ranges::max_element(seen);
            covered[pixel] = *most < agreeing(poses.size());
            if (!covered[pixel]) {
                pixels[pixel] = static_cast<std::uint8_t>(std::distance(seen.begin(), most));
            }
        }

        fill_covered(pixels, covered, bare.width, bare.height);
        bare.frames.push_back(std::move(pixels));
    }

    return bare;
}

std::expected<bool, SpriteLoadFailure> load_held_poses(const assets::DirArchive& bt, assets::PaletteRegistry& bank,
                                                       SpriteSet& sprites) {
    std::vector<PoseSprite> made;
    for (const ids::HeldPose& held : ids::HELD_POSES) {
        const auto named = std::ranges::find(NAMES, held.weapon, &std::pair<Weapon, std::string_view>::first);
        const bool drawn = named != NAMES.end();
        const std::string_view name = drawn ? named->second : std::string_view{};
        const auto draws =
            drawn ? make_poses(bt, bank, sprites, std::format("held\\{}-draw.spr", name), DRAWS, held.first, made)
                  : make_green_poses(bank, sprites, held.draw, held.first, made);
        if (!draws || !*draws) {
            return draws;
        }

        if (!held.aim) {
            continue;
        }

        const auto first_aim = static_cast<std::uint16_t>(held.first + ids::HELD_STANCES);
        const auto aims =
            drawn ? make_poses(bt, bank, sprites, std::format("held\\{}-aim.spr", name), AIMS, first_aim, made)
                  : make_green_poses(bank, sprites, *held.aim, first_aim, made);
        if (!aims || !*aims) {
            return aims;
        }
    }

    for (std::size_t overlay = 0; overlay < ids::HELD_OVERLAYS.size(); ++overlay) {
        const auto drawn = make_overlay(bt, bank, sprites, overlay, made);
        if (!drawn || !*drawn) {
            return drawn;
        }
    }

    for (PoseSprite& pose : made) {
        const auto added = std::move(pose.sprite).and_then([&](StaticSprite sprite) {
            return sprites.add_static(pose.id, std::move(sprite)).transform_error([](SpriteSetError error) {
                return SpriteLoadError(error);
            });
        });
        if (!added) {
            return std::unexpected(SpriteLoadFailure{.id = pose.id, .error = added.error()});
        }
    }

    return true;
}

}  // namespace wh::renderer
