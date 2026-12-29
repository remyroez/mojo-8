#ifndef MOJO8_INTERNAL_H
#define MOJO8_INTERNAL_H

#include "mojo8/mojo8.h"

typedef struct mojo8_pulse_channel {
    uint32_t frequency_hz;
    uint32_t phase;
    mojo8_pulse_duty_t duty;
    uint8_t volume_4bit;
} mojo8_pulse_channel_t;

struct mojo8_context {
    mojo8_config_t config;
    mojo8_allocator_t allocator;
    uint64_t frame_count;
    bool audio_muted;
    mojo8_pulse_channel_t pulse[MOJO8_MAX_PULSE_CHANNELS];
};

void mojo8_audio_reset_state(mojo8_context_t* ctx);

#endif /* MOJO8_INTERNAL_H */
