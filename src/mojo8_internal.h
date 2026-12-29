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
    mojo8_profile_t profile;
    mojo8_allocator_t allocator;
    uint64_t frame_count;
    bool demo_pattern_enabled;
    bool audio_muted;
    uint32_t master_palette[MOJO8_MAX_MASTER_PALETTE];
    mojo8_pulse_channel_t pulse[MOJO8_MAX_PULSE_CHANNELS];
};

void mojo8_video_init_palette(mojo8_context_t* ctx);
void mojo8_audio_reset_state(mojo8_context_t* ctx);

#endif /* MOJO8_INTERNAL_H */
