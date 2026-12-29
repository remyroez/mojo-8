#pragma once

/*
 * Chiptune sequencer that drives every MOJO-8 APU channel the active preset provides.
 *
 * The host only writes channel registers and DMC sample RAM. One song adapts to the hardware:
 *   - pulse 0: melody, shaped by the hardware envelope when a frame sequencer is present
 *   - pulse 1: arpeggiated harmony, or the bassline when there is no triangle but a third pulse
 *   - pulse 2: fast chord arpeggio
 *   - triangle 0: walking bassline, gated by the linear counter
 *   - noise 0: snare (long mode) and hi-hat (short mode)
 *   - DMC 0: kick and tom samples; without a DMC channel they become low-pitched noise
 */

#include "mojo8/mojo8.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string_view>
#include <vector>

namespace sandbox {

class ChiptunePlayer {
public:
    /* A sounding note on a pulse channel. */
    struct Voice {
        uint8_t note = Rest;
        uint32_t age = 0U; /* Ticks since the note started. */
    };

    struct NoiseHit {
        uint32_t rate_hz = 0U;
        mojo8_noise_mode_t mode = MOJO8_NOISE_LONG;
        uint8_t volume = 0U;
        uint8_t decay = 0U; /* Hardware envelope period. */
        uint32_t age = 0U;
        bool playing = false;
    };

    /*
     * The song position. Together with a MOJO-8 state it restores the music exactly, provided that
     * load() has run for the same preset. Hosts that write it to a file choose their own encoding.
     */
    struct Snapshot {
        uint32_t tick = 0U;
        Voice melody{};
        Voice harmony{};
        NoiseHit noise{};
    };

    /* Uploads the drum samples to a newly created context and rewinds the song. */
    bool load(mojo8_context_t* ctx) {
        audio_ = mojo8_get_config(ctx)->audio;
        hardware_envelope_ = audio_.frame_seq_mode != MOJO8_AUDIO_FRAME_SEQ_OFF;
        tick_ = 0U;
        melody_ = {};
        harmony_ = {};
        noise_ = {};
        return audio_.dmc_channels == 0U || load_drum_samples(ctx);
    }

    /*
     * Advances the song by one tick and writes the APU registers. The host then renders one video
     * frame's worth of audio (1/60 s in every preset).
     */
    void tick(mojo8_context_t* ctx) {
        const size_t step = (tick_ / k_ticks_per_step) % (k_bars * k_steps);
        const Position pos{
            .bar = step / k_steps,
            .step = step % k_steps,
            .on_step = tick_ % k_ticks_per_step == 0U,
        };

        if (audio_.pulse_channels >= 1U) {
            play_melody(ctx, pos);
        }
        if (audio_.pulse_channels >= 2U) {
            play_harmony(ctx, pos);
        }
        if (audio_.pulse_channels >= 3U) {
            play_chord(ctx, pos);
        }
        if (audio_.triangle_channels >= 1U) {
            play_bass(ctx, pos);
        }
        play_drums(ctx, pos);
        ++tick_;
    }

    Snapshot snapshot() const {
        return {.tick = tick_, .melody = melody_, .harmony = harmony_, .noise = noise_};
    }

    /* Checks a snapshot from an untrusted source, such as a file, before restore(). */
    static bool is_valid(const Snapshot& snapshot) {
        const auto note_ok = [](uint8_t note) {
            return note == Rest || (note >= k_lowest_note && note <= k_highest_note);
        };
        const NoiseHit& noise = snapshot.noise;
        return note_ok(snapshot.melody.note) && note_ok(snapshot.harmony.note) &&
               (noise.mode == MOJO8_NOISE_LONG || noise.mode == MOJO8_NOISE_SHORT) &&
               noise.volume <= k_max_volume && noise.decay <= k_max_volume &&
               (!noise.playing || noise.rate_hz > 0U);
    }

    void restore(const Snapshot& snapshot) {
        tick_ = snapshot.tick;
        melody_ = snapshot.melody;
        harmony_ = snapshot.harmony;
        noise_ = snapshot.noise;
    }

private:
    static constexpr uint32_t k_ticks_per_step = 7U; /* Sixteenth notes at about 129 BPM, 60 ticks/s. */
    static constexpr size_t k_steps = 16U;
    static constexpr size_t k_bars = 8U;

    /* Notes are MIDI numbers. */
    static constexpr uint8_t Hold = 0U;
    static constexpr uint8_t Rest = 255U;
    static constexpr uint8_t k_lowest_note = 21U; /* Piano range; the song uses less. */
    static constexpr uint8_t k_highest_note = 108U;
    static constexpr uint8_t k_max_volume = 15U; /* 4-bit volume and envelope period registers. */

    template <size_t N>
    using Bars = std::array<std::array<uint8_t, N>, k_bars>;

    static constexpr Bars<k_steps> k_melody = {{
        {69U, 0U, 0U, 72U, 0U, 0U, 76U, 0U, 74U, 0U, 72U, 0U, 74U, 0U, 76U, 0U},
        {77U, 0U, 0U, 76U, 0U, 0U, 72U, 0U, 69U, 0U, 0U, 0U, 72U, 0U, 74U, 0U},
        {76U, 0U, 0U, 79U, 0U, 0U, 76U, 0U, 74U, 0U, 72U, 0U, 74U, 0U, 76U, 0U},
        {74U, 0U, 0U, 71U, 0U, 0U, 67U, 0U, 71U, 0U, 74U, 0U, 79U, 0U, Rest, 0U},
        {81U, 0U, 0U, 79U, 0U, 0U, 76U, 0U, 79U, 0U, 76U, 0U, 74U, 0U, 72U, 0U},
        {77U, 0U, 0U, 81U, 0U, 0U, 77U, 0U, 76U, 0U, 77U, 0U, 76U, 0U, 72U, 0U},
        {74U, 0U, 0U, 76U, 0U, 0U, 74U, 0U, 71U, 0U, 74U, 0U, 76U, 0U, 79U, 0U},
        {76U, 0U, 0U, 72U, 0U, 0U, 69U, 0U, 0U, 0U, 0U, 0U, Rest, 0U, 0U, 0U},
    }};

    /* Am, F, C, G / Am, F, G, Am */
    static constexpr Bars<3> k_chords = {{
        {57U, 60U, 64U}, {57U, 60U, 65U}, {55U, 60U, 64U}, {55U, 59U, 62U},
        {57U, 60U, 64U}, {57U, 60U, 65U}, {55U, 59U, 62U}, {57U, 60U, 64U},
    }};

    /* Eighth notes. Nothing goes below A2, the lowest note of the Master-8 pulse channels. */
    static constexpr Bars<8> k_bass = {{
        {45U, 48U, 52U, 55U, 57U, 55U, 52U, 48U},
        {53U, 48U, 45U, 48U, 53U, 50U, 48U, 45U},
        {48U, 52U, 55U, 57U, 60U, 57U, 55U, 52U},
        {55U, 50U, 47U, 50U, 55U, 53U, 50U, 47U},
        {45U, 48U, 52U, 55U, 57U, 55U, 52U, 48U},
        {53U, 48U, 45U, 48U, 53U, 50U, 48U, 45U},
        {55U, 50U, 47U, 50U, 55U, 53U, 50U, 47U},
        {45U, 52U, 57U, 52U, 45U, 47U, 48U, 52U},
    }};

    /* K: kick, S: snare, h: hi-hat, T: tom */
    static constexpr std::string_view k_drum_beat = "K.h.S.hhK.KhS.h.";
    static constexpr std::string_view k_drum_fill = "K.h.S.hhK.STTSTT";

    struct Position {
        size_t bar;
        size_t step;
        bool on_step;
    };

    struct Sample {
        size_t offset = 0U;
        size_t length = 0U;
    };

    /* Equal-tempered frequency of a MIDI note in millihertz (A4 = 69 = 440 Hz). */
    static uint32_t note_mhz(uint8_t note) {
        return static_cast<uint32_t>(std::lround(440000.0 * std::exp2((note - 69) / 12.0)));
    }

    /* Volume that falls by 1 every `ticks_per_level` ticks, for presets without envelopes. */
    static uint8_t fade(uint8_t volume, uint32_t age, uint32_t ticks_per_level, uint8_t floor) {
        const uint32_t drop = age / ticks_per_level;
        return drop >= volume ? floor : std::max(floor, static_cast<uint8_t>(volume - drop));
    }

    mojo8_pulse_params_t pulse_params(uint8_t note, mojo8_pulse_duty_t duty) const {
        mojo8_pulse_params_t params{};
        params.enabled = note != Rest;
        params.duty = duty;
        if (note != Rest) {
            params.timer_period = mojo8_audio_mhz_to_pulse_period(audio_.clock_hz, note_mhz(note));
        }
        return params;
    }

    void play_melody(mojo8_context_t* ctx, const Position& pos) {
        ++melody_.age;
        const uint8_t event = pos.on_step ? k_melody[pos.bar][pos.step] : Hold;
        if (event != Hold) {
            melody_ = {.note = event, .age = 0U};
        } else if (hardware_envelope_) {
            return; /* The APU shapes the note by itself. */
        }

        const auto duty = pos.bar < 4U ? MOJO8_DUTY_25 : MOJO8_DUTY_50;
        mojo8_pulse_params_t params = pulse_params(melody_.note, duty);
        params.reset_phase = event != Hold;
        if (hardware_envelope_) {
            params.envelope.volume_or_period = 6U;
            params.envelope.restart = true;
        } else {
            params.envelope.constant_volume = true;
            params.envelope.volume_or_period = fade(13U, melody_.age, 3U, 2U);
        }
        mojo8_audio_set_pulse(ctx, 0U, &params);
    }

    void play_harmony(mojo8_context_t* ctx, const Position& pos) {
        /* Three pulses and no triangle: this channel is the only one free to play the bass. */
        const bool bass = audio_.triangle_channels == 0U && audio_.pulse_channels >= 3U;

        ++harmony_.age;
        if (pos.on_step && bass && pos.step % 2U == 0U) {
            harmony_ = {.note = k_bass[pos.bar][pos.step / 2U], .age = 0U};
        } else if (pos.on_step && !bass) {
            constexpr std::array<size_t, 4> order = {0U, 1U, 2U, 1U};
            harmony_ = {.note = k_chords[pos.bar][order[pos.step % 4U]], .age = 0U};
        }

        const auto duty = bass ? MOJO8_DUTY_50 : MOJO8_DUTY_12_5;
        mojo8_pulse_params_t params = pulse_params(harmony_.note, duty);
        params.envelope.constant_volume = true;
        params.envelope.volume_or_period =
            bass ? fade(11U, harmony_.age, 2U, 3U) : fade(6U, harmony_.age, 2U, 2U);

        /* Without a triangle in the center, let the quiet harmony wander between the speakers. */
        if (audio_.triangle_channels == 0U && !bass) {
            params.pan = pos.step % 8U < 4U ? MOJO8_PAN_LEFT : MOJO8_PAN_RIGHT;
        }
        mojo8_audio_set_pulse(ctx, 1U, &params);
    }

    /* Switches chord notes every other tick, faking a chord on a single channel. */
    void play_chord(mojo8_context_t* ctx, const Position& pos) {
        const auto note = static_cast<uint8_t>(k_chords[pos.bar][(tick_ / 2U) % 3U] + 12U);
        mojo8_pulse_params_t params = pulse_params(note, MOJO8_DUTY_50);
        params.envelope.constant_volume = true;
        params.envelope.volume_or_period = pos.step % 4U == 2U ? 5U : 3U;
        mojo8_audio_set_pulse(ctx, 2U, &params);
    }

    void play_bass(mojo8_context_t* ctx, const Position& pos) {
        if (!pos.on_step || pos.step % 2U != 0U) {
            return;
        }
        const uint32_t freq_mhz = note_mhz(k_bass[pos.bar][pos.step / 2U]);
        mojo8_triangle_params_t params{};
        params.enabled = true;
        params.timer_period = mojo8_audio_mhz_to_triangle_period(audio_.clock_hz, freq_mhz);
        if (hardware_envelope_) {
            params.linear_enabled = true;
            params.linear_reload = 44U; /* Quarter frames: about 80% of an eighth note. */
            params.reload_linear = true;
        }
        mojo8_audio_set_triangle(ctx, 0U, &params);
    }

    void play_drums(mojo8_context_t* ctx, const Position& pos) {
        if (pos.on_step) {
            const std::string_view pattern = pos.bar % 4U == 3U ? k_drum_fill : k_drum_beat;
            switch (pattern[pos.step]) {
            case 'K':
                hit_drum(ctx, kick_, 2600U, 3U);
                break;
            case 'T':
                hit_drum(ctx, tom_, 5200U, 2U);
                break;
            case 'S':
                hit_noise(ctx, {.rate_hz = 18000U, .volume = 13U, .decay = 2U});
                break;
            case 'h':
                hit_noise(
                    ctx,
                    {.rate_hz = 450000U, .mode = MOJO8_NOISE_SHORT, .volume = 7U, .decay = 0U}
                );
                break;
            default:
                break;
            }
        }

        if (noise_.playing && !hardware_envelope_) {
            write_noise(ctx, false);
        }
        ++noise_.age;
    }

    void hit_drum(mojo8_context_t* ctx, const Sample& sample, uint32_t rate_hz, uint8_t decay) {
        if (audio_.dmc_channels == 0U) {
            hit_noise(ctx, {.rate_hz = rate_hz, .volume = 15U, .decay = decay});
            return;
        }
        mojo8_dmc_play_t play{};
        play.timer_period = mojo8_audio_hz_to_dmc_period(audio_.clock_hz, k_sample_rate_hz);
        play.sample_offset = sample.offset;
        play.sample_length = sample.length;
        mojo8_audio_dmc_start(ctx, 0U, &play);
    }

    void hit_noise(mojo8_context_t* ctx, const NoiseHit& hit) {
        if (audio_.noise_channels == 0U) {
            return;
        }
        noise_ = hit;
        noise_.playing = true;
        write_noise(ctx, true);
    }

    void write_noise(mojo8_context_t* ctx, bool trigger) {
        mojo8_noise_params_t params{};
        params.enabled = true;
        params.timer_period = mojo8_audio_hz_to_noise_period(audio_.clock_hz, noise_.rate_hz);
        params.mode = noise_.mode;
        if (hardware_envelope_) {
            params.envelope.volume_or_period = noise_.decay;
            params.envelope.restart = trigger;
            /* The length counter cuts the hi-hat short; the snare rings until its decay ends. */
            params.length_enabled = noise_.mode == MOJO8_NOISE_SHORT;
            params.length_counter = 5U;
            params.reload_length = trigger;
        } else {
            params.envelope.constant_volume = true;
            params.envelope.volume_or_period =
                noise_.mode == MOJO8_NOISE_SHORT ? fade(noise_.volume, noise_.age * 2U, 1U, 0U)
                                                 : fade(noise_.volume, noise_.age, 1U, 0U);
        }
        mojo8_audio_set_noise(ctx, 0U, &params);
    }

    /* ---- DMC samples ---- */

    static constexpr uint32_t k_sample_rate_hz = 33144U; /* Fastest NES DMC rate. */
    static constexpr int k_dmc_center = 64;

    /*
     * Synthesizes a decaying sine that drops in pitch and encodes it as 1-bit DPCM. The sample
     * ends at the level where it started, so repeated hits never drift toward a DAC limit. Keep it
     * shorter than the gap to the next drum: a sample that is cut off leaves the level shifted.
     */
    static std::vector<uint8_t> make_drum(double start_hz, double end_hz, double seconds) {
        const auto byte_count = static_cast<size_t>(seconds * k_sample_rate_hz / 8.0);
        const size_t bit_count = byte_count * 8U;
        /* Aim for the center during the last bytes to finish exactly there. */
        const size_t tail_start = bit_count - 64U;

        std::vector<uint8_t> bytes(byte_count, 0U);
        double phase = 0.0;
        int level = k_dmc_center;
        for (size_t i = 0U; i < bit_count; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(tail_start);
            const double hz = end_hz + (start_hz - end_hz) * std::exp(-6.0 * t);
            phase += 2.0 * std::numbers::pi * hz / k_sample_rate_hz;
            const double amplitude = i < tail_start ? 52.0 * (1.0 - t) : 0.0;
            const double target = k_dmc_center + amplitude * std::sin(phase);
            const bool up = target > level;
            level += up ? 2 : -2;
            if (up) {
                bytes[i / 8U] = static_cast<uint8_t>(bytes[i / 8U] | (1U << (i % 8U)));
            }
        }
        return bytes;
    }

    bool load_drum_samples(mojo8_context_t* ctx) {
        const std::vector<uint8_t> kick = make_drum(170.0, 45.0, 0.20);
        const std::vector<uint8_t> tom = make_drum(240.0, 110.0, 0.11);
        kick_ = {.offset = 0U, .length = kick.size()};
        tom_ = {.offset = kick.size(), .length = tom.size()};
        return mojo8_audio_dmc_write_memory(ctx, kick_.offset, kick.data(), kick.size()) ==
                   MOJO8_OK &&
               mojo8_audio_dmc_write_memory(ctx, tom_.offset, tom.data(), tom.size()) ==
                   MOJO8_OK &&
               mojo8_audio_dmc_set_level(ctx, 0U, k_dmc_center) == MOJO8_OK;
    }

    mojo8_audio_config_t audio_{};
    bool hardware_envelope_ = false;
    uint32_t tick_ = 0U;
    Voice melody_{};
    Voice harmony_{};
    NoiseHit noise_{};
    Sample kick_{};
    Sample tom_{};
};

}  // namespace sandbox
