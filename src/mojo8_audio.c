#include "mojo8_internal.h"

#include <string.h>

void mojo8_audio_reset_state(mojo8_context_t* ctx) {
    memset(ctx->pulse, 0, sizeof(ctx->pulse));
    ctx->audio_muted = false;
}

mojo8_status_t mojo8_audio_set_pulse(
    mojo8_context_t* ctx,
    uint8_t channel_index,
    uint32_t frequency_hz,
    mojo8_pulse_duty_t duty,
    uint8_t volume_4bit
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (channel_index >= ctx->profile.audio.pulse_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (duty < MOJO8_DUTY_12_5 || duty > MOJO8_DUTY_75) {
        return MOJO8_ERR_INVALID_ARG;
    }

    mojo8_pulse_channel_t* ch = &ctx->pulse[channel_index];
    ch->frequency_hz = frequency_hz;
    ch->duty = duty;
    ch->volume_4bit = (uint8_t)(volume_4bit & 0x0FU);
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_set_muted(mojo8_context_t* ctx, bool muted) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->audio_muted = muted;
    return MOJO8_OK;
}

bool mojo8_audio_is_muted(const mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return true;
    }
    return ctx->audio_muted;
}

static bool mojo8_pulse_duty_high(mojo8_pulse_duty_t duty, uint32_t phase) {
    uint32_t step = phase >> 29U; /* 0..7 (8-step hardware duty sequencer) */
    switch (duty) {
    case MOJO8_DUTY_12_5:
        return step == 1U;
    case MOJO8_DUTY_25:
        return step == 1U || step == 2U;
    case MOJO8_DUTY_50:
        return step >= 1U && step <= 4U;
    case MOJO8_DUTY_75:
        return !(step == 1U || step == 2U);
    default:
        return false;
    }
}

mojo8_status_t mojo8_audio_render(
    mojo8_context_t* ctx,
    int16_t* out_pcm,
    size_t frame_count
) {
    if (ctx == NULL || (out_pcm == NULL && frame_count > 0U)) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const uint8_t out_ch = ctx->profile.audio.output_channels;
    const uint32_t sample_rate = ctx->profile.audio.sample_rate;
    const uint8_t pulse_count = ctx->profile.audio.pulse_channels;

    if (ctx->audio_muted || pulse_count == 0U) {
        if (frame_count > 0U) {
            memset(out_pcm, 0, frame_count * (size_t)out_ch * sizeof(int16_t));
        }
        return MOJO8_OK;
    }

    /* Precompute phase increments using deterministic 64-bit integer arithmetic. */
    uint32_t phase_inc[MOJO8_MAX_PULSE_CHANNELS];
    for (uint8_t c = 0; c < pulse_count; ++c) {
        uint64_t freq = ctx->pulse[c].frequency_hz;
        phase_inc[c] = (uint32_t)((freq << 32U) / (uint64_t)sample_rate);
    }

    /* Scale each 4-bit channel (0..15) cleanly into signed 16-bit headroom. */
    const int32_t per_channel_step = 480;

    for (size_t i = 0; i < frame_count; ++i) {
        int32_t mix = 0;
        for (uint8_t c = 0; c < pulse_count; ++c) {
            mojo8_pulse_channel_t* ch = &ctx->pulse[c];
            if (ch->frequency_hz > 0U && ch->volume_4bit > 0U) {
                bool high = mojo8_pulse_duty_high(ch->duty, ch->phase);
                int32_t amp = (int32_t)ch->volume_4bit * per_channel_step;
                mix += high ? amp : -amp;
                ch->phase += phase_inc[c];
            }
        }

        if (mix > 32767) {
            mix = 32767;
        } else if (mix < -32768) {
            mix = -32768;
        }

        int16_t sample = (int16_t)mix;
        if (out_ch == 1U) {
            out_pcm[i] = sample;
        } else {
            out_pcm[i * 2U] = sample;
            out_pcm[i * 2U + 1U] = sample;
        }
    }

    return MOJO8_OK;
}
