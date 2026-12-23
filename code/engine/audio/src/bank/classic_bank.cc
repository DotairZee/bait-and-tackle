// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/audio/bank/classic_bank.hh>

#include <wh/assets/sound/sound_tables.hh>
#include <wh/assets/sound/wav.hh>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>

namespace wh::audio {

// As the game loads a sample: a file that opens and walks to its end
// succeeds; a "data" chunk becomes a DirectSound buffer only after a
// "fmt " DirectSound accepts. A RIFF WAVE with no "data" succeeds holding
// nothing; every other failure fails.
LoadedSample load_sample(const std::optional<std::vector<std::uint8_t>>& bytes) {
    if (!bytes) {
        return {};
    }

    const auto wav = assets::read_wav(*bytes, assets::WavReader::MATCH);
    if (wav) {
        return {.load = SampleLoad::LOADED, .pcm = pcm_from_wav(*wav)};
    }

    if (wav.error() == assets::WavError::NO_DATA) {
        return {.load = SampleLoad::EMPTY, .pcm = std::nullopt};
    }

    return {};
}

std::expected<ClassicBank, assets::SpeechBankError> ClassicBank::load(const FileSource& files,
                                                                      std::span<const assets::SpeechBankPlace> teams,
                                                                      const assets::SpeechBankPlace& common,
                                                                      const assets::LoadStep& step) {
    ClassicBank bank;
    bank.samples_.resize(std::size_t{assets::MAX_SAMPLE_ID} + 1);
    const auto take = [&bank, &files](std::string_view path, SampleId id) {
        LoadedSample loaded = load_sample(files(path));
        bank.samples_[id] = std::move(loaded.pcm);
        return loaded.load != SampleLoad::REFUSED;
    };

    // Every effect, failures ignored, each a step.
    for (const assets::EffectFile& effect : assets::effect_files()) {
        static_cast<void>(take(assets::effect_path(effect.id).value(), std::to_underlying(effect.id)));
        if (step) {
            step();
        }
    }

    // The teams' speech banks.
    auto speech = assets::load_team_speech(teams, common, take, step);
    if (!speech) {
        return std::unexpected(speech.error());
    }

    bank.speech_ = std::move(*speech);
    return bank;
}

std::string_view bt_sound_path(ids::BtSound sound) {
    switch (sound) {
    case ids::BtSound::BOOMERANG_WHIRL:
        return "wav\\boomerang-whirl.wav";
    case ids::BtSound::BOOMERANG_CATCH:
        return "wav\\boomerang-catch.wav";
    case ids::BtSound::STICKY_SPLAT:
        return "wav\\sticky-splat.wav";
    case ids::BtSound::BLACK_HOLE_OPEN:
        return "wav\\black-hole-open.wav";
    case ids::BtSound::BLACK_HOLE_HUM:
        return "wav\\black-hole-hum.wav";
    case ids::BtSound::BLACK_HOLE_SWALLOW:
        return "wav\\black-hole-swallow.wav";
    case ids::BtSound::BLACK_HOLE_CLOSE:
        return "wav\\black-hole-close.wav";
    case ids::BtSound::SENTRY_DEPLOY:
        return "wav\\sentry-deploy.wav";
    case ids::BtSound::SENTRY_LOCK:
        return "wav\\sentry-lock.wav";
    case ids::BtSound::SENTRY_TURN:
        return "wav\\sentry-turn.wav";
    case ids::BtSound::SENTRY_SHOT:
        return "wav\\sentry-shot.wav";
    case ids::BtSound::SENTRY_OFF:
        return "wav\\sentry-off.wav";
    case ids::BtSound::BUFFALO_SNORT:
        return "wav\\buffalo-snort.wav";
    case ids::BtSound::GAS_HISS:
        return "wav\\gas-hiss.wav";
    case ids::BtSound::GAS_BURST:
        return "wav\\gas-burst.wav";
    case ids::BtSound::FERRET_CHATTER:
        return "wav\\ferret-chatter.wav";
    case ids::BtSound::TERMITE_GNAW:
        return "wav\\termite-gnaw.wav";
    case ids::BtSound::LASER_CHARGE:
        return "wav\\laser-charge.wav";
    case ids::BtSound::LASER_BEAM:
        return "wav\\laser-beam.wav";
    case ids::BtSound::TOTEM_CHANT:
        return "wav\\totem-chant.wav";
    case ids::BtSound::MAGNET_ON:
        return "wav\\magnet-on.wav";
    case ids::BtSound::BATTERY_FIZZ:
        return "wav\\battery-fizz.wav";
    case ids::BtSound::BATTERY_ZAP:
        return "wav\\battery-zap.wav";
    case ids::BtSound::PRESENT_TICK:
        return "wav\\present-tick.wav";
    case ids::BtSound::MARK_SET:
        return "wav\\mark-set.wav";
    case ids::BtSound::STEAL:
        return "wav\\steal.wav";
    case ids::BtSound::LIGHTNING:
        return "wav\\lightning.wav";
    case ids::BtSound::CHAINSAW_RUN:
        return "wav\\chainsaw-run.wav";
    case ids::BtSound::WHOOPSIE_BOUNCE:
        return "wav\\whoopsie-bounce.wav";
    case ids::BtSound::MONKEY_SCREECH:
        return "wav\\monkey-screech.wav";
    case ids::BtSound::ROTOR:
        return "wav\\rotor.wav";
    case ids::BtSound::TELEPORT_ZAP:
        return "wav\\teleport-zap.wav";
    case ids::BtSound::SHIELD_UP:
        return "wav\\shield-up.wav";
    case ids::BtSound::KNOCK_OUT:
        return "wav\\knock-out.wav";
    case ids::BtSound::EQUALISE:
        return "wav\\equalise.wav";
    case ids::BtSound::DIG_GRAVE:
        return "wav\\dig-grave.wav";
    case ids::BtSound::CHARM:
        return "wav\\charm.wav";
    case ids::BtSound::FLARE_BURN:
        return "wav\\flare-burn.wav";
    case ids::BtSound::DRONE_FLY:
        return "wav\\drone-fly.wav";
    case ids::BtSound::TONGUE_LASH:
        return "wav\\tongue-lash.wav";
    case ids::BtSound::STING:
        return "wav\\sting.wav";
    case ids::BtSound::ROCKET_FALL:
        return "wav\\rocket-fall.wav";
    case ids::BtSound::CAN_CLATTER:
        return "wav\\can-clatter.wav";
    case ids::BtSound::COMET_ROAR:
        return "wav\\comet-roar.wav";
    case ids::BtSound::DICE_ROLL:
        return "wav\\dice-roll.wav";
    case ids::BtSound::CRACKER_SNAP:
        return "wav\\cracker-snap.wav";
    case ids::BtSound::VOODOO_PIN:
        return "wav\\voodoo-pin.wav";
    case ids::BtSound::EMP_PULSE:
        return "wav\\emp-pulse.wav";
    case ids::BtSound::VIRUS_BUBBLE:
        return "wav\\virus-bubble.wav";
    case ids::BtSound::LASER_PEW:
        return "wav\\laser-pew.wav";
    case ids::BtSound::CHAINSAW_START:
        return "wav\\chainsaw-start.wav";
    case ids::BtSound::CHAINSAW_BITE:
        return "wav\\chainsaw-bite.wav";
    case ids::BtSound::PROD_POKE:
        return "wav\\prod-poke.wav";
    case ids::BtSound::FIZZLE:
        return "wav\\fizzle.wav";
    case ids::BtSound::TANK_ENGINE:
        return "wav\\tank-engine.wav";
    case ids::BtSound::TANK_SHOT:
        return "wav\\tank-shot.wav";
    case ids::BtSound::HELICOPTER_FLY:
        return "wav\\helicopter-fly.wav";
    case ids::BtSound::MECH_STEP:
        return "wav\\mech-step.wav";
    case ids::BtSound::MECH_JETS:
        return "wav\\mech-jets.wav";
    case ids::BtSound::MECH_SWING:
        return "wav\\mech-swing.wav";
    case ids::BtSound::BOAT_ENGINE:
        return "wav\\boat-engine.wav";
    case ids::BtSound::BOAT_DRILL:
        return "wav\\boat-drill.wav";
    case ids::BtSound::CAR_ENGINE:
        return "wav\\car-engine.wav";
    case ids::BtSound::CAR_BOOST:
        return "wav\\car-boost.wav";
    case ids::BtSound::MOUNTED_SHOT:
        return "wav\\mounted-shot.wav";
    case ids::BtSound::SNIPER_SHOT:
        return "wav\\sniper-shot.wav";
    case ids::BtSound::MORTAR_SHOT:
        return "wav\\mortar-shot.wav";
    case ids::BtSound::DUBSTEP_BEAT:
        return "wav\\dubstep-beat.wav";
    case ids::BtSound::VEHICLE_HATCH:
        return "wav\\vehicle-hatch.wav";
    }

    return {};
}

void ClassicBank::load_bt_sounds(const FileSource& bt) {
    samples_.resize(std::size_t{ids::LAST_BT_SOUND} + 1);
    for (std::uint16_t id = ids::FIRST_BT_SOUND; id <= ids::LAST_BT_SOUND; ++id) {
        samples_[id] = load_sample(bt(bt_sound_path(static_cast<ids::BtSound>(id)))).pcm;
    }
}

std::optional<SampleId> ClassicBank::resolve(const ids::Sound& sound) const {
    if (const auto* effect = std::get_if<ids::EffectSample>(&sound)) {
        return std::to_underlying(*effect);
    }

    const auto& line = std::get<ids::SpeechLine>(sound);
    const std::size_t team = line.team;
    const std::size_t category = std::to_underlying(line.line);
    if (team == 0 || team > speech_.sample_ids.size() || category >= assets::SPEECH_CATEGORY_SLOTS) {
        return std::nullopt;
    }

    const SampleId id = speech_.sample_ids[team - 1][category];
    if (id == 0) {
        return std::nullopt;
    }

    return id;
}

const Pcm* ClassicBank::pcm(SampleId sample) const {
    if (sample >= samples_.size()) {
        return nullptr;
    }

    const std::optional<Pcm>& held = samples_[sample];
    return held ? &held.value() : nullptr;
}

}  // namespace wh::audio
