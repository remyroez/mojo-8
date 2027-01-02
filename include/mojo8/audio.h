#ifndef MOJO8_AUDIO_H
#define MOJO8_AUDIO_H

#include "mojo8/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Pulse / triangle / noise / DMC APU. See docs/audio-spec.md for the full specification.
 *
 * Unless noted otherwise, functions return:
 *   MOJO8_ERR_INVALID_ARG   a required pointer is NULL or an enum value is unknown
 *   MOJO8_ERR_OUT_OF_RANGE  a channel index, period, volume, or memory range exceeds its limit
 * A failed call leaves the context unchanged; setters validate every field first.
 */

#define MOJO8_AUDIO_MIN_SAMPLE_RATE 8000U
#define MOJO8_AUDIO_MAX_SAMPLE_RATE 192000U
#define MOJO8_AUDIO_MAX_CLOCK_HZ 50000000U
#define MOJO8_AUDIO_MAX_TIMER_11BIT 2047U
#define MOJO8_AUDIO_MAX_DMC_LEVEL 127U

typedef enum mojo8_audio_mixer {
    MOJO8_AUDIO_MIXER_NES_NONLINEAR = 0, /* 2A03 resistor-ladder curve. */
    MOJO8_AUDIO_MIXER_LINEAR = 1         /* Equal weight for every configured channel. */
} mojo8_audio_mixer_t;

/* The frame sequencer clocks envelopes, sweeps, and length / linear counters. */
typedef enum mojo8_audio_frame_seq_mode {
    MOJO8_AUDIO_FRAME_SEQ_OFF = 0,    /* Never clocks: the host shapes every note itself. */
    MOJO8_AUDIO_FRAME_SEQ_4_STEP = 1, /* 240 Hz quarter frames, 120 Hz half frames. */
    MOJO8_AUDIO_FRAME_SEQ_5_STEP = 2  /* 192 Hz / 96 Hz on average. */
} mojo8_audio_frame_seq_mode_t;

/* Output buses a channel feeds. With mono output, everything except OFF feeds the single bus. */
typedef enum mojo8_audio_pan {
    MOJO8_PAN_CENTER = 0,
    MOJO8_PAN_LEFT = 1,
    MOJO8_PAN_RIGHT = 2,
    MOJO8_PAN_OFF = 3
} mojo8_audio_pan_t;

typedef enum mojo8_pulse_duty {
    MOJO8_DUTY_12_5 = 0,
    MOJO8_DUTY_25 = 1,
    MOJO8_DUTY_50 = 2,
    MOJO8_DUTY_75 = 3
} mojo8_pulse_duty_t;

typedef enum mojo8_noise_mode {
    MOJO8_NOISE_LONG = 0, /* 32767-step sequence (hiss). */
    MOJO8_NOISE_SHORT = 1 /* 93- or 31-step sequence (metallic). */
} mojo8_noise_mode_t;

/*
 * Called from inside mojo8_audio_render() when a non-looping sample started with `irq_enabled`
 * has played its last bit. The channel is already inactive, so starting the next sample here
 * continues without a gap. Channel changes take effect on the very next APU cycle, and
 * mojo8_audio_set_muted() on the next PCM frame.
 *
 * The callback may call any other mojo8_audio_* function. It must not call mojo8_destroy().
 * mojo8_reset(), mojo8_state_save(), mojo8_state_load(), and a nested mojo8_audio_render() on the
 * same context fail with MOJO8_ERR_INVALID_ARG.
 *
 * The callback must return normally. Escaping via a C++ exception or longjmp skips clearing
 * the rendering flag and may leave the context unusable. Record errors or destruction requests
 * in the host and handle them after mojo8_audio_render() returns.
 */
typedef void (*mojo8_dmc_finish_cb)(mojo8_context_t* ctx, uint8_t channel_index, void* user_data);

/* APU constraints. Fixed for the lifetime of a context. */
typedef struct mojo8_audio_config {
    uint32_t sample_rate; /* MOJO8_AUDIO_MIN_SAMPLE_RATE..MOJO8_AUDIO_MAX_SAMPLE_RATE */
    uint32_t clock_hz;    /* APU clock: sample_rate..MOJO8_AUDIO_MAX_CLOCK_HZ */
    uint8_t output_channels; /* 1 (mono) or 2 (interleaved stereo) */
    uint8_t pulse_channels;
    uint8_t triangle_channels;
    uint8_t noise_channels;
    uint8_t dmc_channels;
    size_t dmc_memory_bytes; /* Sample RAM shared by all DMC channels. May be 0. */
    mojo8_audio_mixer_t mixer;
    mojo8_audio_frame_seq_mode_t frame_seq_mode;
    bool enable_filter; /* DC-blocking high-pass and low-pass; false returns the raw mix. */
    mojo8_dmc_finish_cb on_dmc_finish; /* Optional. Called only when mojo8_dmc_play_t.irq_enabled is true and loop is false. */
    void* callback_user_data;
} mojo8_audio_config_t;

/*
 * Channel parameters. All structs are safe to zero-initialize.
 *
 * Fields named `restart`, `reload`, `reload_*`, and `reset_phase` are one-shot triggers: true
 * performs the action, false leaves the running unit alone. Set them when a note starts and leave
 * them false when changing only pitch, volume, or duty.
 */

typedef struct mojo8_audio_envelope {
    bool constant_volume;     /* true: output `volume_or_period`; false: hardware decay 15..0 */
    bool loop;                /* Restart the decay at 0. Also halts the length counter. */
    uint8_t volume_or_period; /* 0..15: volume, or quarter frames per decay step minus 1 */
    bool restart;             /* Reload the decay level to 15 on the next quarter frame. */
} mojo8_audio_envelope_t;

typedef struct mojo8_audio_sweep {
    bool enabled;
    uint8_t period;       /* 0..7: half frames per update minus 1 */
    bool negate;          /* true: period decreases (pitch up); false: it increases */
    uint8_t shift;        /* 0..7: change is `timer_period >> shift`; 0 never changes the pitch */
    bool ones_complement; /* Negate as NES pulse 1 (one extra step down) instead of pulse 2. */
    bool reload;          /* Restart the sweep divider on the next half frame. */
} mojo8_audio_sweep_t;

typedef struct mojo8_pulse_params {
    bool enabled;
    uint16_t timer_period; /* 0..2047: f = clock_hz / (16 * (timer_period + 1)); < 8 is muted */
    mojo8_pulse_duty_t duty;
    mojo8_audio_pan_t pan;
    mojo8_audio_envelope_t envelope;
    mojo8_audio_sweep_t sweep;
    bool length_enabled;    /* Silence the channel when its length counter reaches 0. */
    uint8_t length_counter; /* Half frames to play; loaded only if `reload_length` is true. */
    bool reload_length;
    bool reset_phase; /* Restart the duty sequence. */
} mojo8_pulse_params_t;

typedef struct mojo8_triangle_params {
    bool enabled;
    uint16_t timer_period; /* 0..2047: f = clock_hz / (32 * (timer_period + 1)); < 2 is halted */
    mojo8_audio_pan_t pan;
    bool linear_enabled;   /* Halt the channel when its linear counter reaches 0. */
    bool control_flag;     /* Halt the length counter and keep reloading the linear counter. */
    uint8_t linear_reload; /* 0..127 quarter frames */
    bool reload_linear;    /* Reload the linear counter on the next quarter frame. */
    bool length_enabled;
    uint8_t length_counter; /* Half frames to play; loaded only if `reload_length` is true. */
    bool reload_length;
} mojo8_triangle_params_t;

typedef struct mojo8_noise_params {
    bool enabled;
    uint16_t timer_period; /* >= 1: APU cycles per LFSR shift */
    mojo8_noise_mode_t mode;
    mojo8_audio_pan_t pan;
    mojo8_audio_envelope_t envelope;
    bool length_enabled;
    uint8_t length_counter; /* Half frames to play; loaded only if `reload_length` is true. */
    bool reload_length;
} mojo8_noise_params_t;

typedef struct mojo8_dmc_play {
    uint16_t timer_period; /* >= 1: APU cycles per 1-bit delta */
    size_t sample_offset;  /* Byte offset into the DMC sample RAM. */
    size_t sample_length;  /* >= 1 byte; the sample must end within `dmc_memory_bytes` */
    bool loop;
    bool irq_enabled; /* Call `on_dmc_finish` at the end. Ignored while looping. */
    mojo8_audio_pan_t pan;
} mojo8_dmc_play_t;

/*
 * Live channel state, as returned by the mojo8_audio_get_*_status() functions. Levels are DAC
 * inputs before panning, mixing, and filtering. The length and linear counters are reported even
 * when the channel ignores them because `length_enabled` or `linear_enabled` is false.
 */

typedef struct mojo8_pulse_status {
    bool enabled;
    bool audible;          /* Producing sound: ignores the duty step, global mute, and pan. */
    bool period_muted;     /* timer_period < 8 or enabled sweep target > 2047. */
    uint16_t timer_period; /* Live effective timer period (reflects sweep updates). */
    mojo8_pulse_duty_t duty;
    mojo8_audio_pan_t pan;
    uint8_t volume;           /* Effective volume 0..15 (constant volume or hardware decay). */
    uint8_t envelope_decay;   /* Live hardware envelope decay level 0..15. */
    uint8_t length_remaining; /* Remaining length counter (half frames). */
    uint8_t current_level;    /* Instantaneous DAC output level 0..15 at current duty step. */
} mojo8_pulse_status_t;

typedef struct mojo8_triangle_status {
    bool enabled;
    bool running; /* Sequencer is advancing (not halted by enable/length/linear/period). */
    uint16_t timer_period;
    mojo8_audio_pan_t pan;
    uint8_t length_remaining; /* Remaining length counter (half frames). */
    uint8_t linear_remaining; /* Remaining linear counter (quarter frames). */
    uint8_t current_level;    /* Instantaneous DAC output level 0..15 (held while halted). */
} mojo8_triangle_status_t;

typedef struct mojo8_noise_status {
    bool enabled;
    bool audible;          /* Producing sound: ignores the LFSR bit, global mute, and pan. */
    uint16_t timer_period; /* 0 until first mojo8_audio_set_noise() after reset. */
    mojo8_noise_mode_t mode;
    mojo8_audio_pan_t pan;
    uint8_t volume;           /* Effective volume 0..15. */
    uint8_t envelope_decay;   /* Live hardware envelope decay level 0..15. */
    uint8_t length_remaining; /* Remaining length counter (half frames). */
    uint8_t current_level;    /* Instantaneous DAC output level 0..15 at current LFSR state. */
} mojo8_noise_status_t;

typedef struct mojo8_dmc_status {
    bool active;
    bool loop;
    bool irq_enabled;
    uint16_t timer_period; /* 0 until first mojo8_audio_dmc_start() after reset. */
    mojo8_audio_pan_t pan;
    uint8_t level; /* Current 7-bit DAC level 0..127. */
    size_t sample_offset;
    size_t sample_length;
    size_t bytes_remaining; /* Remaining sample bytes while active, 0 when inactive. */
} mojo8_dmc_status_t;

/* ---- Frequency helpers ---- */

/*
 * Convert a frequency in millihertz (440 Hz = 440000) to the nearest timer period, clamped to
 * 0..2047. A frequency of 0 returns the lowest pitch, 2047.
 */
MOJO8_API uint16_t mojo8_audio_mhz_to_pulse_period(uint32_t clock_hz, uint32_t freq_mhz);
MOJO8_API uint16_t mojo8_audio_mhz_to_triangle_period(uint32_t clock_hz, uint32_t freq_mhz);

/*
 * Convert an LFSR shift rate or DMC bit rate in hertz to the nearest timer period, clamped to
 * 1..65535. A rate of 0 returns 65535.
 */
MOJO8_API uint16_t mojo8_audio_hz_to_noise_period(uint32_t clock_hz, uint32_t rate_hz);
MOJO8_API uint16_t mojo8_audio_hz_to_dmc_period(uint32_t clock_hz, uint32_t rate_hz);

/* ---- Channels ---- */

MOJO8_API mojo8_status_t mojo8_audio_set_pulse(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_pulse_params_t* params
);

MOJO8_API mojo8_status_t mojo8_audio_set_triangle(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_triangle_params_t* params
);

MOJO8_API mojo8_status_t mojo8_audio_set_noise(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_noise_params_t* params
);

/* Copies `size` bytes into the DMC sample RAM. `data` may be NULL only when `size` is 0. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_write_memory(
    mojo8_context_t* ctx,
    size_t offset,
    const uint8_t* data,
    size_t size
);

/* Loads the 7-bit DAC directly. Works with or without a sample playing. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_set_level(
    mojo8_context_t* ctx,
    uint8_t ch,
    uint8_t level_7bit
);

MOJO8_API mojo8_status_t mojo8_audio_dmc_set_pan(
    mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_audio_pan_t pan
);

/* Starts a sample from the current DAC level, replacing any sample already playing. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_start(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_dmc_play_t* play
);

/* Stops at once and holds the current DAC level. Does not call `on_dmc_finish`. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_stop(mojo8_context_t* ctx, uint8_t ch);

/* Returns false for a NULL context or an invalid channel. */
MOJO8_API bool mojo8_audio_dmc_is_active(const mojo8_context_t* ctx, uint8_t ch);

/* ---- Inspection ---- */

/*
 * Read-only access to the live channel state for debuggers and tools. These functions never
 * allocate and may be called from `on_dmc_finish`, where they see the state at that exact cycle.
 * A failed call leaves `out_status` untouched.
 */
MOJO8_API mojo8_status_t mojo8_audio_get_pulse_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_pulse_status_t* out_status
);

MOJO8_API mojo8_status_t mojo8_audio_get_triangle_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_triangle_status_t* out_status
);

MOJO8_API mojo8_status_t mojo8_audio_get_noise_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_noise_status_t* out_status
);

MOJO8_API mojo8_status_t mojo8_audio_get_dmc_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_dmc_status_t* out_status
);

/* ---- Output ---- */

/* While muted, the APU keeps running and callbacks still fire, but the output is all zeros. */
MOJO8_API mojo8_status_t mojo8_audio_set_muted(mojo8_context_t* ctx, bool muted);

/* Returns true for a NULL context. */
MOJO8_API bool mojo8_audio_is_muted(const mojo8_context_t* ctx);

/*
 * Renders `frame_count` audio frames into `out_pcm`, which must hold
 * `frame_count * config.audio.output_channels` samples (interleaved left, right for stereo).
 * `out_pcm` may be NULL only when `frame_count` is 0, which changes nothing.
 */
MOJO8_API mojo8_status_t mojo8_audio_render(
    mojo8_context_t* ctx,
    int16_t* out_pcm,
    size_t frame_count
);

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_AUDIO_H */
