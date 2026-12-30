#include "mojo8_internal.h"

#include <string.h>

/* Shorter pulse periods are muted; shorter triangle periods halt the sequencer. */
#define MOJO8_PULSE_MIN_AUDIBLE_PERIOD 8U
#define MOJO8_TRIANGLE_MIN_RUNNING_PERIOD 2U

/* The first step of the triangle's rising half, so that a reset channel outputs 0. */
#define MOJO8_TRIANGLE_RESET_STEP 16U

#define MOJO8_FRAME_SEQ_HZ 240U

/* Fixed-point format: 1.0 in the NES mixer curve. */
#define MOJO8_CURVE_SHIFT 20U

#define MOJO8_PI_Q28 UINT64_C(843314857)
#define MOJO8_HIGH_PASS_HZ 90U
#define MOJO8_LOW_PASS_HZ 14000U

static const uint8_t mojo8_duty_table[4][8] = {
    {0U, 1U, 0U, 0U, 0U, 0U, 0U, 0U}, /* MOJO8_DUTY_12_5 */
    {0U, 1U, 1U, 0U, 0U, 0U, 0U, 0U}, /* MOJO8_DUTY_25 */
    {0U, 1U, 1U, 1U, 1U, 0U, 0U, 0U}, /* MOJO8_DUTY_50 */
    {1U, 0U, 0U, 1U, 1U, 1U, 1U, 1U}, /* MOJO8_DUTY_75 */
};

static const uint8_t mojo8_triangle_table[32] = {
    15U, 14U, 13U, 12U, 11U, 10U, 9U, 8U, 7U, 6U, 5U,  4U,  3U,  2U,  1U,  0U,
    0U,  1U,  2U,  3U,  4U,  5U,  6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U,
};

/*
 * Channel levels summed over the APU cycles of one PCM frame. Dividing by the cycle count gives
 * the average level (a box filter); the mixers do that inside their own divisions.
 */
typedef struct mojo8_bus {
    uint64_t pulse;
    uint64_t triangle;
    uint64_t noise;
    uint64_t dmc;
} mojo8_bus_t;

/* ---- Mixers ---- */

/*
 * NES mixer curve scaled by 2^20:
 *
 *   pulse = 95.88 / (8128 / p + 100)
 *   tnd   = 159.79 / (1 / (t / 8227 + n / 12241 + d / 22638) + 100)
 *
 * p, t, n, and d are `bus` sums divided by `cycles`. With 255 channels of each type and 6250
 * cycles per frame (the maximum), no intermediate value exceeds 64 bits.
 */
static uint64_t mojo8_nes_curve(const mojo8_bus_t* bus, uint32_t cycles) {
    const uint64_t n = cycles;

    const uint64_t pulse =
        ((9588U * bus->pulse) << MOJO8_CURVE_SHIFT) / (100U * (8128U * n + 100U * bus->pulse));

    /* The inner sum of the tnd formula, scaled by 2^28. */
    const uint64_t x = (bus->triangle << 28U) / (8227U * n) + (bus->noise << 28U) / (12241U * n) +
                       (bus->dmc << 28U) / (22638U * n);
    const uint64_t tnd =
        ((15979U * x) << MOJO8_CURVE_SHIFT) / ((UINT64_C(100) << 28U) + 10000U * x);

    return pulse + tnd;
}

/* Returns the mixed bus level in 0..MOJO8_MAX_OUTPUT. */
static uint32_t mojo8_mix(const mojo8_context_t* ctx, const mojo8_bus_t* bus, uint32_t cycles) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    uint64_t level;
    uint64_t full_scale;

    if (cfg->mixer == MOJO8_AUDIO_MIXER_NES_NONLINEAR) {
        level = mojo8_nes_curve(bus, cycles);
        full_scale = ctx->audio.nes_full_scale;
    } else {
        const uint32_t channels = (uint32_t)cfg->pulse_channels + cfg->triangle_channels +
                                  cfg->noise_channels + cfg->dmc_channels;
        if (channels == 0U) {
            return 0U;
        }
        level = MOJO8_AUDIO_MAX_DMC_LEVEL * (bus->pulse + bus->triangle + bus->noise) +
                MOJO8_MAX_VOLUME * bus->dmc;
        full_scale = (uint64_t)MOJO8_MAX_VOLUME * MOJO8_AUDIO_MAX_DMC_LEVEL * cycles * channels;
    }
    return (uint32_t)((level * MOJO8_MAX_OUTPUT + full_scale / 2U) / full_scale);
}

/* ---- Output filter ---- */

/*
 * tan(pi * cutoff / sample_rate) scaled by 2^28, using the continued fraction
 * tan(x) = x / (1 - x^2 / (3 - x^2 / (5 - x^2 / 7))). `cutoff` must be at most 45% of the sample
 * rate, where the error is about 0.2%.
 */
static uint64_t mojo8_prewarp(uint32_t cutoff, uint32_t sample_rate) {
    const uint64_t one = UINT64_C(1) << MOJO8_COEFF_SHIFT;
    const uint64_t x = MOJO8_PI_Q28 * cutoff / sample_rate;
    const uint64_t x2_scaled = x * x; /* x^2 in 2^56, ready to be divided by a 2^28 value. */
    uint64_t d = 7U * one;
    d = 5U * one - x2_scaled / d;
    d = 3U * one - x2_scaled / d;
    d = one - x2_scaled / d;
    return (x << MOJO8_COEFF_SHIFT) / d;
}

/* First-order Butterworth sections from the bilinear transform. */
static void mojo8_filter_init(mojo8_audio_state_t* a, uint32_t sample_rate) {
    const int64_t one = INT64_C(1) << MOJO8_COEFF_SHIFT;

    const int64_t hp = (int64_t)mojo8_prewarp(MOJO8_HIGH_PASS_HZ, sample_rate);
    a->high_pass.gain = one * one / (one + hp);
    a->high_pass.pole = (one - hp) * one / (one + hp);

    uint32_t cutoff = sample_rate / 20U * 9U;
    if (cutoff > MOJO8_LOW_PASS_HZ) {
        cutoff = MOJO8_LOW_PASS_HZ;
    }
    const int64_t lp = (int64_t)mojo8_prewarp(cutoff, sample_rate);
    a->low_pass.gain = lp * one / (one + lp);
    a->low_pass.pole = (one - lp) * one / (one + lp);
}

static int16_t mojo8_filter_run(
    const mojo8_audio_state_t* a,
    mojo8_filter_state_t* f,
    uint32_t input
) {
    /* `/` truncates toward zero, so with a constant input the history decays to exactly 0. */
    const int64_t one = INT64_C(1) << MOJO8_COEFF_SHIFT;

    const int64_t x = (int64_t)input * MOJO8_FILTER_SCALE;
    const int64_t hp =
        (a->high_pass.gain * (x - f->hp_in) + a->high_pass.pole * f->hp_out) / one;
    f->hp_in = x;
    f->hp_out = hp;

    const int64_t lp = (a->low_pass.gain * (hp + f->lp_in) + a->low_pass.pole * f->lp_out) / one;
    f->lp_in = hp;
    f->lp_out = lp;

    const int64_t half = MOJO8_FILTER_SCALE / 2;
    const int64_t out = (lp + (lp < 0 ? -half : half)) / MOJO8_FILTER_SCALE;
    if (out > INT16_MAX) {
        return INT16_MAX;
    }
    if (out < INT16_MIN) {
        return INT16_MIN;
    }
    return (int16_t)out;
}

/* ---- Lifetime ---- */

MOJO8_INTERNAL bool mojo8_audio_compute_layout(
    const mojo8_audio_config_t* config,
    mojo8_audio_layout_t* out_layout
) {
    mojo8_audio_layout_t l;
    size_t total = 0U;
    bool ok = true;

    l.pulse_size = config->pulse_channels;
    ok = ok && mojo8_size_mul(&l.pulse_size, sizeof(mojo8_pulse_channel_t));
    ok = ok && mojo8_size_add(&total, l.pulse_size);
    l.triangle_size = config->triangle_channels;
    ok = ok && mojo8_size_mul(&l.triangle_size, sizeof(mojo8_triangle_channel_t));
    ok = ok && mojo8_size_add(&total, l.triangle_size);
    l.noise_size = config->noise_channels;
    ok = ok && mojo8_size_mul(&l.noise_size, sizeof(mojo8_noise_channel_t));
    ok = ok && mojo8_size_add(&total, l.noise_size);
    l.dmc_size = config->dmc_channels;
    ok = ok && mojo8_size_mul(&l.dmc_size, sizeof(mojo8_dmc_channel_t));
    ok = ok && mojo8_size_add(&total, l.dmc_size);
    l.dmc_memory_size = config->dmc_memory_bytes;
    ok = ok && mojo8_size_add(&total, l.dmc_memory_size);

    if (ok) {
        *out_layout = l;
    }
    return ok;
}

MOJO8_INTERNAL mojo8_status_t mojo8_audio_alloc_state(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    if (!mojo8_audio_compute_layout(cfg, &a->layout)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    const mojo8_allocator_t* al = &ctx->allocator;
    bool ok = true;
    a->pulse = (mojo8_pulse_channel_t*)mojo8_buffer_alloc(al, a->layout.pulse_size, &ok);
    a->triangle = (mojo8_triangle_channel_t*)mojo8_buffer_alloc(al, a->layout.triangle_size, &ok);
    a->noise = (mojo8_noise_channel_t*)mojo8_buffer_alloc(al, a->layout.noise_size, &ok);
    a->dmc = (mojo8_dmc_channel_t*)mojo8_buffer_alloc(al, a->layout.dmc_size, &ok);
    a->dmc_memory = (uint8_t*)mojo8_buffer_alloc(al, a->layout.dmc_memory_size, &ok);
    if (!ok) {
        mojo8_audio_free_state(ctx);
        return MOJO8_ERR_OUT_OF_MEMORY;
    }

    /* Extra channels can push the curve past 1.0; scale it down only then. */
    mojo8_bus_t loudest;
    loudest.pulse = (uint64_t)MOJO8_MAX_VOLUME * cfg->pulse_channels;
    loudest.triangle = (uint64_t)MOJO8_MAX_VOLUME * cfg->triangle_channels;
    loudest.noise = (uint64_t)MOJO8_MAX_VOLUME * cfg->noise_channels;
    loudest.dmc = (uint64_t)MOJO8_AUDIO_MAX_DMC_LEVEL * cfg->dmc_channels;
    const uint64_t unity = UINT64_C(1) << MOJO8_CURVE_SHIFT;
    const uint64_t peak = mojo8_nes_curve(&loudest, 1U);
    a->nes_full_scale = peak > unity ? peak : unity;

    mojo8_filter_init(a, cfg->sample_rate);
    return MOJO8_OK;
}

MOJO8_INTERNAL void mojo8_audio_free_state(mojo8_context_t* ctx) {
    mojo8_audio_state_t* a = &ctx->audio;
    const mojo8_allocator_t* al = &ctx->allocator;
    mojo8_buffer_free(al, a->dmc_memory);
    mojo8_buffer_free(al, a->dmc);
    mojo8_buffer_free(al, a->noise);
    mojo8_buffer_free(al, a->triangle);
    mojo8_buffer_free(al, a->pulse);
    a->dmc_memory = NULL;
    a->dmc = NULL;
    a->noise = NULL;
    a->triangle = NULL;
    a->pulse = NULL;
}

MOJO8_INTERNAL void mojo8_audio_reset_state(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        memset(&a->pulse[i], 0, sizeof(a->pulse[i]));
        a->pulse[i].params.pan = MOJO8_PAN_CENTER;
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        memset(&a->triangle[i], 0, sizeof(a->triangle[i]));
        a->triangle[i].params.pan = MOJO8_PAN_CENTER;
        a->triangle[i].step = MOJO8_TRIANGLE_RESET_STEP;
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        memset(&a->noise[i], 0, sizeof(a->noise[i]));
        a->noise[i].params.pan = MOJO8_PAN_CENTER;
        a->noise[i].lfsr = 1U;
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        memset(&a->dmc[i], 0, sizeof(a->dmc[i]));
        a->dmc[i].pan = MOJO8_PAN_CENTER;
    }
    if (a->dmc_memory != NULL) {
        memset(a->dmc_memory, 0, a->layout.dmc_memory_size);
    }

    a->cycle_accum = 0U;
    a->frame_accum = 0U;
    a->frame_step = 0U;
    memset(a->filter, 0, sizeof(a->filter));
    a->muted = false;
}

/* ---- Frequency helpers ---- */

/* Rounds num / den to the nearest integer and clamps it. A `den` of 0 returns `max`. */
static uint16_t mojo8_divide_period(uint64_t num, uint64_t den, uint16_t min, uint16_t max) {
    if (den == 0U) {
        return max;
    }
    const uint64_t period = (num + den / 2U) / den;
    if (period < min) {
        return min;
    }
    return period > max ? max : (uint16_t)period;
}

/* Period register for a waveform of `steps` clocks: clock / (steps * frequency) - 1. */
static uint16_t mojo8_tone_period(uint32_t clock_hz, uint32_t freq_mhz, uint32_t steps) {
    const uint64_t clock_mhz = (uint64_t)clock_hz * 1000U;
    const uint16_t max = MOJO8_AUDIO_MAX_TIMER_11BIT + 1U;
    return (uint16_t)(mojo8_divide_period(clock_mhz, (uint64_t)freq_mhz * steps, 1U, max) - 1U);
}

uint16_t mojo8_audio_mhz_to_pulse_period(uint32_t clock_hz, uint32_t freq_mhz) {
    return mojo8_tone_period(clock_hz, freq_mhz, 16U);
}

uint16_t mojo8_audio_mhz_to_triangle_period(uint32_t clock_hz, uint32_t freq_mhz) {
    return mojo8_tone_period(clock_hz, freq_mhz, 32U);
}

uint16_t mojo8_audio_hz_to_noise_period(uint32_t clock_hz, uint32_t rate_hz) {
    return mojo8_divide_period(clock_hz, rate_hz, 1U, UINT16_MAX);
}

uint16_t mojo8_audio_hz_to_dmc_period(uint32_t clock_hz, uint32_t rate_hz) {
    return mojo8_divide_period(clock_hz, rate_hz, 1U, UINT16_MAX);
}

/* ---- Channel registers ---- */

MOJO8_INTERNAL bool mojo8_pan_is_valid(mojo8_audio_pan_t pan) {
    return pan == MOJO8_PAN_CENTER || pan == MOJO8_PAN_LEFT || pan == MOJO8_PAN_RIGHT ||
           pan == MOJO8_PAN_OFF;
}

MOJO8_INTERNAL mojo8_status_t mojo8_pulse_params_check(const mojo8_pulse_params_t* params) {
    if ((params->duty != MOJO8_DUTY_12_5 && params->duty != MOJO8_DUTY_25 &&
         params->duty != MOJO8_DUTY_50 && params->duty != MOJO8_DUTY_75) ||
        !mojo8_pan_is_valid(params->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (params->timer_period > MOJO8_AUDIO_MAX_TIMER_11BIT ||
        params->envelope.volume_or_period > MOJO8_MAX_VOLUME || params->sweep.period > 7U ||
        params->sweep.shift > 7U) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_triangle_params_check(const mojo8_triangle_params_t* params) {
    if (!mojo8_pan_is_valid(params->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (params->timer_period > MOJO8_AUDIO_MAX_TIMER_11BIT ||
        params->linear_reload > MOJO8_MAX_LINEAR_RELOAD) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_noise_params_check(const mojo8_noise_params_t* params) {
    if ((params->mode != MOJO8_NOISE_LONG && params->mode != MOJO8_NOISE_SHORT) ||
        !mojo8_pan_is_valid(params->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (params->timer_period == 0U || params->envelope.volume_or_period > MOJO8_MAX_VOLUME) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_dmc_play_check(
    const mojo8_dmc_play_t* play,
    size_t memory_size
) {
    if (!mojo8_pan_is_valid(play->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (play->timer_period == 0U || play->sample_length == 0U ||
        play->sample_offset > memory_size ||
        play->sample_length > memory_size - play->sample_offset) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

/* Disabling a channel clears its length counter, as writing $4015 does. */
static void mojo8_write_length(uint8_t* length, bool enabled, bool reload, uint8_t value) {
    if (!enabled) {
        *length = 0U;
    } else if (reload) {
        *length = value;
    }
}

mojo8_status_t mojo8_audio_set_pulse(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_pulse_params_t* params
) {
    if (ctx == NULL || params == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.pulse_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_pulse_params_check(params);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_pulse_channel_t* c = &ctx->audio.pulse[ch];
    c->params = *params;
    c->envelope.start = c->envelope.start || params->envelope.restart;
    c->sweep_reload = c->sweep_reload || params->sweep.reload;
    mojo8_write_length(
        &c->length, params->enabled, params->reload_length, params->length_counter
    );
    if (params->reset_phase) {
        c->step = 0U;
    }
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_set_triangle(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_triangle_params_t* params
) {
    if (ctx == NULL || params == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.triangle_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_triangle_params_check(params);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_triangle_channel_t* c = &ctx->audio.triangle[ch];
    c->params = *params;
    c->linear_reload_flag = c->linear_reload_flag || params->reload_linear;
    mojo8_write_length(
        &c->length, params->enabled, params->reload_length, params->length_counter
    );
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_set_noise(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_noise_params_t* params
) {
    if (ctx == NULL || params == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.noise_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_noise_params_check(params);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_noise_channel_t* c = &ctx->audio.noise[ch];
    c->params = *params;
    c->envelope.start = c->envelope.start || params->envelope.restart;
    mojo8_write_length(
        &c->length, params->enabled, params->reload_length, params->length_counter
    );
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_write_memory(
    mojo8_context_t* ctx,
    size_t offset,
    const uint8_t* data,
    size_t size
) {
    if (ctx == NULL || (data == NULL && size > 0U)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const size_t capacity = ctx->audio.layout.dmc_memory_size;
    if (offset > capacity || size > capacity - offset) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (size > 0U) {
        memcpy(ctx->audio.dmc_memory + offset, data, size);
    }
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_set_level(mojo8_context_t* ctx, uint8_t ch, uint8_t level_7bit) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels || level_7bit > MOJO8_AUDIO_MAX_DMC_LEVEL) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->audio.dmc[ch].level = level_7bit;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_set_pan(mojo8_context_t* ctx, uint8_t ch, mojo8_audio_pan_t pan) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (!mojo8_pan_is_valid(pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->audio.dmc[ch].pan = pan;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_start(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_dmc_play_t* play
) {
    if (ctx == NULL || play == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_dmc_play_check(play, ctx->audio.layout.dmc_memory_size);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_dmc_channel_t* c = &ctx->audio.dmc[ch];
    c->play = *play;
    c->pan = play->pan;
    c->timer = 0U;
    c->position = 0U;
    c->bit = 0U;
    c->active = true;
    c->finish_pending = false;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_stop(mojo8_context_t* ctx, uint8_t ch) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->audio.dmc[ch].active = false;
    ctx->audio.dmc[ch].finish_pending = false;
    return MOJO8_OK;
}

bool mojo8_audio_dmc_is_active(const mojo8_context_t* ctx, uint8_t ch) {
    if (ctx == NULL || ch >= ctx->config.audio.dmc_channels) {
        return false;
    }
    return ctx->audio.dmc[ch].active;
}

mojo8_status_t mojo8_audio_set_muted(mojo8_context_t* ctx, bool muted) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->audio.muted = muted;
    return MOJO8_OK;
}

bool mojo8_audio_is_muted(const mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return true;
    }
    return ctx->audio.muted;
}

/* ---- Frame sequencer units ---- */

static void mojo8_envelope_clock(mojo8_envelope_state_t* e, const mojo8_audio_envelope_t* params) {
    if (e->start) {
        e->start = false;
        e->decay = MOJO8_MAX_VOLUME;
        e->divider = params->volume_or_period;
    } else if (e->divider > 0U) {
        --e->divider;
    } else {
        e->divider = params->volume_or_period;
        if (e->decay > 0U) {
            --e->decay;
        } else if (params->loop) {
            e->decay = MOJO8_MAX_VOLUME;
        }
    }
}

static void mojo8_length_clock(uint8_t* length, bool enabled, bool halt) {
    if (enabled && !halt && *length > 0U) {
        --*length;
    }
}

/* The period the sweep unit would set next. It can exceed 11 bits, which mutes the channel. */
static uint32_t mojo8_sweep_target(const mojo8_pulse_params_t* p) {
    const uint32_t period = p->timer_period;
    const uint32_t delta = period >> p->sweep.shift;
    if (!p->sweep.negate) {
        return period + delta;
    }
    const uint32_t decrease = delta + (p->sweep.ones_complement ? 1U : 0U);
    return period > decrease ? period - decrease : 0U;
}

/* True while the timer period alone silences the channel. */
static bool mojo8_pulse_period_muted(const mojo8_pulse_params_t* p) {
    return p->timer_period < MOJO8_PULSE_MIN_AUDIBLE_PERIOD ||
           (p->sweep.enabled && mojo8_sweep_target(p) > MOJO8_AUDIO_MAX_TIMER_11BIT);
}

static void mojo8_sweep_clock(mojo8_pulse_channel_t* c) {
    mojo8_pulse_params_t* p = &c->params;
    if (c->sweep_divider == 0U && p->sweep.enabled && p->sweep.shift > 0U &&
        !mojo8_pulse_period_muted(p)) {
        p->timer_period = (uint16_t)mojo8_sweep_target(p);
    }
    if (c->sweep_divider == 0U || c->sweep_reload) {
        c->sweep_divider = p->sweep.period;
        c->sweep_reload = false;
    } else {
        --c->sweep_divider;
    }
}

static void mojo8_linear_clock(mojo8_triangle_channel_t* c) {
    if (c->linear_reload_flag) {
        c->linear = c->params.linear_reload;
    } else if (c->linear > 0U) {
        --c->linear;
    }
    if (!c->params.control_flag) {
        c->linear_reload_flag = false;
    }
}

static void mojo8_clock_quarter_frame(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_envelope_clock(&a->pulse[i].envelope, &a->pulse[i].params.envelope);
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_linear_clock(&a->triangle[i]);
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_envelope_clock(&a->noise[i].envelope, &a->noise[i].params.envelope);
    }
}

static void mojo8_clock_half_frame(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_pulse_channel_t* c = &a->pulse[i];
        mojo8_length_clock(&c->length, c->params.length_enabled, c->params.envelope.loop);
        mojo8_sweep_clock(c);
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_triangle_channel_t* c = &a->triangle[i];
        mojo8_length_clock(&c->length, c->params.length_enabled, c->params.control_flag);
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_noise_channel_t* c = &a->noise[i];
        mojo8_length_clock(&c->length, c->params.length_enabled, c->params.envelope.loop);
    }
}

static void mojo8_clock_frame_sequencer(mojo8_context_t* ctx) {
    mojo8_audio_state_t* a = &ctx->audio;
    const uint8_t step = a->frame_step;
    bool quarter;
    bool half;
    uint8_t step_count;

    if (ctx->config.audio.frame_seq_mode == MOJO8_AUDIO_FRAME_SEQ_5_STEP) {
        quarter = step != 3U;
        half = step == 1U || step == 4U;
        step_count = 5U;
    } else {
        quarter = true;
        half = step == 1U || step == 3U;
        step_count = 4U;
    }

    if (quarter) {
        mojo8_clock_quarter_frame(ctx);
    }
    if (half) {
        mojo8_clock_half_frame(ctx);
    }
    a->frame_step = (uint8_t)((step + 1U) % step_count);
}

/* ---- Channel output ---- */

/* Shared by the oscillators and the status getters, so that both always agree. */

static uint8_t mojo8_envelope_volume(
    const mojo8_envelope_state_t* e,
    const mojo8_audio_envelope_t* params
) {
    return params->constant_volume ? params->volume_or_period : e->decay;
}

/* The level on high duty steps, or 0 while anything silences the channel. */
static uint8_t mojo8_pulse_high_level(const mojo8_pulse_channel_t* c) {
    const mojo8_pulse_params_t* p = &c->params;
    if (!p->enabled || (p->length_enabled && c->length == 0U) || mojo8_pulse_period_muted(p)) {
        return 0U;
    }
    return mojo8_envelope_volume(&c->envelope, &p->envelope);
}

static bool mojo8_triangle_is_running(const mojo8_triangle_channel_t* c) {
    const mojo8_triangle_params_t* p = &c->params;
    return p->enabled && p->timer_period >= MOJO8_TRIANGLE_MIN_RUNNING_PERIOD &&
           !(p->length_enabled && c->length == 0U) && !(p->linear_enabled && c->linear == 0U);
}

/* The level while bit 0 of the LFSR is clear, or 0 while anything silences the channel. */
static uint8_t mojo8_noise_high_level(const mojo8_noise_channel_t* c) {
    const mojo8_noise_params_t* p = &c->params;
    if (!p->enabled || (p->length_enabled && c->length == 0U)) {
        return 0U;
    }
    return mojo8_envelope_volume(&c->envelope, &p->envelope);
}

/* ---- Oscillators ---- */

/*
 * Each mojo8_*_run() advances one channel by `cycles` APU cycles, during which its registers do
 * not change, and returns the sum of its output level over those cycles.
 */

/* Advances a divider without looking at its output. Returns how often it clocked. */
static uint32_t mojo8_timer_skip(uint32_t* timer, uint32_t period, uint32_t cycles) {
    if (*timer == 0U) {
        *timer = period;
    }
    if (cycles < *timer) {
        *timer -= cycles;
        return 0U;
    }
    const uint32_t rest = cycles - *timer;
    const uint32_t partial = rest % period;
    *timer = partial == 0U ? 0U : period - partial;
    return 1U + rest / period;
}

static uint64_t mojo8_pulse_run(mojo8_pulse_channel_t* c, uint32_t cycles) {
    const mojo8_pulse_params_t* p = &c->params;
    const uint32_t period = 2U * (p->timer_period + 1U);
    const uint8_t volume = mojo8_pulse_high_level(c);

    if (volume == 0U) {
        c->step = (uint8_t)((c->step + mojo8_timer_skip(&c->timer, period, cycles)) & 7U);
        return 0U;
    }

    const uint8_t* duty = mojo8_duty_table[p->duty];
    uint64_t high_cycles = 0U;
    while (cycles > 0U) {
        if (c->timer == 0U) {
            c->timer = period;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        high_cycles += (uint64_t)duty[c->step] * run;
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            c->step = (uint8_t)((c->step + 1U) & 7U);
        }
    }
    return high_cycles * volume;
}

static uint64_t mojo8_triangle_run(mojo8_triangle_channel_t* c, uint32_t cycles) {
    const mojo8_triangle_params_t* p = &c->params;

    /* A halted sequencer holds its phase, and the DAC keeps outputting the current level. */
    if (!mojo8_triangle_is_running(c)) {
        return (uint64_t)mojo8_triangle_table[c->step] * cycles;
    }

    uint64_t sum = 0U;
    while (cycles > 0U) {
        if (c->timer == 0U) {
            c->timer = p->timer_period + 1U;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        sum += (uint64_t)mojo8_triangle_table[c->step] * run;
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            c->step = (uint8_t)((c->step + 1U) & 31U);
        }
    }
    return sum;
}

static uint64_t mojo8_noise_run(mojo8_noise_channel_t* c, uint32_t cycles) {
    const mojo8_noise_params_t* p = &c->params;
    if (p->timer_period == 0U) {
        return 0U; /* Not written since the last reset. */
    }

    /* The LFSR keeps shifting while the channel is silent. */
    const uint8_t volume = mojo8_noise_high_level(c);
    const uint32_t tap = p->mode == MOJO8_NOISE_SHORT ? 6U : 1U;

    uint64_t high_cycles = 0U;
    while (cycles > 0U) {
        if (c->timer == 0U) {
            c->timer = p->timer_period;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        if ((c->lfsr & 1U) == 0U) {
            high_cycles += run;
        }
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            const uint32_t lfsr = c->lfsr;
            const uint32_t feedback = (lfsr ^ (lfsr >> tap)) & 1U;
            c->lfsr = (uint16_t)((lfsr >> 1U) | (feedback << 14U));
        }
    }
    return high_cycles * volume;
}

/* Applies the next delta bit, LSB first. A step that would leave 0..127 is skipped. */
static void mojo8_dmc_clock(mojo8_dmc_channel_t* c, const uint8_t* memory) {
    if (c->bit == 0U) {
        c->shift = memory[c->play.sample_offset + c->position];
    }
    if ((c->shift & 1U) != 0U) {
        if (c->level <= MOJO8_AUDIO_MAX_DMC_LEVEL - 2U) {
            c->level = (uint8_t)(c->level + 2U);
        }
    } else if (c->level >= 2U) {
        c->level = (uint8_t)(c->level - 2U);
    }
    c->shift = (uint8_t)(c->shift >> 1U);

    c->bit = (uint8_t)((c->bit + 1U) & 7U);
    if (c->bit != 0U) {
        return;
    }
    ++c->position;
    if (c->position < c->play.sample_length) {
        return;
    }
    c->position = 0U;
    if (!c->play.loop) {
        c->active = false;
        c->finish_pending = c->play.irq_enabled;
    }
}

static uint64_t mojo8_dmc_run(mojo8_dmc_channel_t* c, const uint8_t* memory, uint32_t cycles) {
    uint64_t sum = 0U;
    while (cycles > 0U && c->active) {
        if (c->timer == 0U) {
            c->timer = c->play.timer_period;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        sum += (uint64_t)c->level * run;
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            mojo8_dmc_clock(c, memory);
        }
    }
    return sum + (uint64_t)c->level * cycles;
}

/* ---- Inspection ---- */

/* The getters clear the whole output first, so that no padding stays uninitialized. */

mojo8_status_t mojo8_audio_get_pulse_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_pulse_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.pulse_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_pulse_channel_t* c = &ctx->audio.pulse[ch];
    const mojo8_pulse_params_t* p = &c->params;
    const uint8_t high_level = mojo8_pulse_high_level(c);

    memset(out_status, 0, sizeof(*out_status));
    out_status->enabled = p->enabled;
    out_status->audible = high_level != 0U;
    out_status->period_muted = mojo8_pulse_period_muted(p);
    out_status->timer_period = p->timer_period;
    out_status->duty = p->duty;
    out_status->pan = p->pan;
    out_status->volume = mojo8_envelope_volume(&c->envelope, &p->envelope);
    out_status->envelope_decay = c->envelope.decay;
    out_status->length_remaining = c->length;
    out_status->current_level = mojo8_duty_table[p->duty][c->step] != 0U ? high_level : (uint8_t)0U;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_get_triangle_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_triangle_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.triangle_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_triangle_channel_t* c = &ctx->audio.triangle[ch];

    memset(out_status, 0, sizeof(*out_status));
    out_status->enabled = c->params.enabled;
    out_status->running = mojo8_triangle_is_running(c);
    out_status->timer_period = c->params.timer_period;
    out_status->pan = c->params.pan;
    out_status->length_remaining = c->length;
    out_status->linear_remaining = c->linear;
    out_status->current_level = mojo8_triangle_table[c->step];
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_get_noise_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_noise_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.noise_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_noise_channel_t* c = &ctx->audio.noise[ch];
    const mojo8_noise_params_t* p = &c->params;
    const uint8_t high_level = mojo8_noise_high_level(c);

    memset(out_status, 0, sizeof(*out_status));
    out_status->enabled = p->enabled;
    out_status->audible = high_level != 0U;
    out_status->timer_period = p->timer_period;
    out_status->mode = p->mode;
    out_status->pan = p->pan;
    out_status->volume = mojo8_envelope_volume(&c->envelope, &p->envelope);
    out_status->envelope_decay = c->envelope.decay;
    out_status->length_remaining = c->length;
    out_status->current_level = (c->lfsr & 1U) == 0U ? high_level : (uint8_t)0U;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_get_dmc_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_dmc_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_dmc_channel_t* c = &ctx->audio.dmc[ch];

    memset(out_status, 0, sizeof(*out_status));
    out_status->active = c->active;
    out_status->loop = c->play.loop;
    out_status->irq_enabled = c->play.irq_enabled;
    out_status->timer_period = c->play.timer_period;
    out_status->pan = c->pan; /* mojo8_audio_dmc_set_pan() does not change `play.pan`. */
    out_status->level = c->level;
    out_status->sample_offset = c->play.sample_offset;
    out_status->sample_length = c->play.sample_length;
    out_status->bytes_remaining = c->active ? c->play.sample_length - c->position : 0U;
    return MOJO8_OK;
}

/* ---- Rendering ---- */

/* Shortens `cycles` so that it does not run past the end of a sample that raises a callback. */
static uint32_t mojo8_dmc_limit_run(const mojo8_dmc_channel_t* c, uint32_t cycles) {
    if (!c->active || c->play.loop || !c->play.irq_enabled) {
        return cycles;
    }
    const size_t bytes_left = c->play.sample_length - c->position;
    if (bytes_left > cycles) {
        return cycles; /* Every byte takes at least 8 cycles. */
    }
    const uint32_t period = c->play.timer_period;
    const uint32_t next_bit = c->timer == 0U ? period : c->timer;
    const uint64_t bits_left = (uint64_t)bytes_left * 8U - c->bit;
    const uint64_t left = next_bit + (bits_left - 1U) * period;
    return left < cycles ? (uint32_t)left : cycles;
}

static bool mojo8_pan_feeds_bus(mojo8_audio_pan_t pan, size_t bus, size_t bus_count) {
    if (pan == MOJO8_PAN_OFF) {
        return false;
    }
    if (pan == MOJO8_PAN_CENTER || bus_count == 1U) {
        return true;
    }
    return pan == (bus == 0U ? MOJO8_PAN_LEFT : MOJO8_PAN_RIGHT);
}

/* Runs every channel for `cycles` APU cycles and adds its output to the buses it feeds. */
static void mojo8_run_channels(mojo8_context_t* ctx, uint32_t cycles, mojo8_bus_t* buses) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    const size_t bus_count = cfg->output_channels;

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        const uint64_t sum = mojo8_pulse_run(&a->pulse[i], cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].pulse += mojo8_pan_feeds_bus(a->pulse[i].params.pan, b, bus_count) ? sum : 0U;
        }
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        const uint64_t sum = mojo8_triangle_run(&a->triangle[i], cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].triangle +=
                mojo8_pan_feeds_bus(a->triangle[i].params.pan, b, bus_count) ? sum : 0U;
        }
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        const uint64_t sum = mojo8_noise_run(&a->noise[i], cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].noise += mojo8_pan_feeds_bus(a->noise[i].params.pan, b, bus_count) ? sum : 0U;
        }
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        const uint64_t sum = mojo8_dmc_run(&a->dmc[i], a->dmc_memory, cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].dmc += mojo8_pan_feeds_bus(a->dmc[i].pan, b, bus_count) ? sum : 0U;
        }
    }
}

static void mojo8_call_dmc_finish(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        mojo8_dmc_channel_t* c = &ctx->audio.dmc[i];
        if (c->finish_pending) {
            c->finish_pending = false;
            if (cfg->on_dmc_finish != NULL) {
                cfg->on_dmc_finish(ctx, (uint8_t)i, cfg->callback_user_data);
            }
        }
    }
}

/*
 * Advances the whole APU by `cycles`. The span is split at every frame sequencer step and every
 * sample end that raises a callback, so that both take effect on the exact cycle.
 */
static void mojo8_run_apu(mojo8_context_t* ctx, uint32_t cycles, mojo8_bus_t* buses) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    const bool sequenced = cfg->frame_seq_mode != MOJO8_AUDIO_FRAME_SEQ_OFF;

    while (cycles > 0U) {
        uint32_t run = cycles;
        if (sequenced) {
            const uint32_t to_step = (cfg->clock_hz - a->frame_accum + MOJO8_FRAME_SEQ_HZ - 1U) /
                                     MOJO8_FRAME_SEQ_HZ;
            run = to_step < run ? to_step : run;
        }
        for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
            run = mojo8_dmc_limit_run(&a->dmc[i], run);
        }

        mojo8_run_channels(ctx, run, buses);
        cycles -= run;

        if (sequenced) {
            a->frame_accum += run * MOJO8_FRAME_SEQ_HZ;
            if (a->frame_accum >= cfg->clock_hz) {
                a->frame_accum -= cfg->clock_hz;
                mojo8_clock_frame_sequencer(ctx);
            }
        }
        mojo8_call_dmc_finish(ctx);
    }
}

mojo8_status_t mojo8_audio_render(
    mojo8_context_t* ctx,
    int16_t* out_pcm,
    size_t frame_count
) {
    if (ctx == NULL || ctx->audio.rendering || (out_pcm == NULL && frame_count > 0U)) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    const size_t bus_count = cfg->output_channels;

    a->rendering = true;
    for (size_t i = 0U; i < frame_count; ++i) {
        a->cycle_accum += cfg->clock_hz;
        const uint32_t cycles = a->cycle_accum / cfg->sample_rate;
        a->cycle_accum %= cfg->sample_rate;

        mojo8_bus_t buses[MOJO8_AUDIO_MAX_BUSES] = {{0U, 0U, 0U, 0U}, {0U, 0U, 0U, 0U}};
        /* Callbacks run partway through a frame, so a mute change there waits for the next one. */
        const bool muted = a->muted;
        mojo8_run_apu(ctx, cycles, buses);

        for (size_t b = 0U; b < bus_count; ++b) {
            const uint32_t mixed = mojo8_mix(ctx, &buses[b], cycles);
            const int16_t sample = cfg->enable_filter
                                       ? mojo8_filter_run(a, &a->filter[b], mixed)
                                       : (int16_t)mixed;
            out_pcm[i * bus_count + b] = muted ? (int16_t)0 : sample;
        }
    }
    a->rendering = false;
    return MOJO8_OK;
}
