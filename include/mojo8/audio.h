#ifndef MOJO8_AUDIO_H
#define MOJO8_AUDIO_H

#include "mojo8/types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOJO8_MAX_PULSE_CHANNELS 4U

typedef struct mojo8_audio_config {
    uint32_t sample_rate;
    uint8_t output_channels;
    uint8_t pulse_channels;
    uint8_t triangle_channels;
    uint8_t noise_channels;
    uint8_t wave_channels;
    uint8_t dpcm_channels;
    uint8_t dac_bits;
} mojo8_audio_config_t;

typedef enum mojo8_pulse_duty {
    MOJO8_DUTY_12_5 = 0,
    MOJO8_DUTY_25 = 1,
    MOJO8_DUTY_50 = 2,
    MOJO8_DUTY_75 = 3
} mojo8_pulse_duty_t;

MOJO8_API mojo8_status_t mojo8_audio_set_pulse(
    mojo8_context_t* ctx,
    uint8_t channel_index,
    uint32_t frequency_hz,
    mojo8_pulse_duty_t duty,
    uint8_t volume_4bit
);

MOJO8_API mojo8_status_t mojo8_audio_set_muted(
    mojo8_context_t* ctx,
    bool muted
);

MOJO8_API bool mojo8_audio_is_muted(const mojo8_context_t* ctx);

/*
 * Renders `frame_count` audio frames into `out_pcm`.
 * Required length of `out_pcm` is `frame_count * config.audio.output_channels` int16_t samples.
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
