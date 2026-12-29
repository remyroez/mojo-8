#ifndef MOJO8_PROFILE_H
#define MOJO8_PROFILE_H

#include "mojo8/types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOJO8_MAX_MASTER_PALETTE 64U
#define MOJO8_MAX_PULSE_CHANNELS 4U

typedef enum mojo8_preset {
    /* FES (Fantasy Entertainment System): NES / 2C02 + 2A03-class constraints */
    MOJO8_PRESET_FES_NES = 0,
    /* Classic 8-bit monochrome handheld (DMG-class constraints) */
    MOJO8_PRESET_HANDHELD_8 = 1,
    /* 8-bit RGB222 VDP console (Master System-class constraints) */
    MOJO8_PRESET_MASTER_8 = 2
} mojo8_preset_t;

typedef enum mojo8_palette_kind {
    MOJO8_PALETTE_NES_2C02 = 0,
    MOJO8_PALETTE_DMG_4 = 1,
    MOJO8_PALETTE_RGB222 = 2
} mojo8_palette_kind_t;

typedef struct mojo8_video_profile {
    uint16_t width;
    uint16_t height;
    uint8_t tile_width;
    uint8_t tile_height;
    uint8_t attribute_cell_width;
    uint8_t attribute_cell_height;
    uint8_t master_palette_size;
    uint8_t bg_palette_count;
    uint8_t obj_palette_count;
    uint8_t colors_per_palette;
    uint16_t max_sprites;
    uint8_t max_sprites_per_scanline;
    uint32_t target_fps_num;
    uint32_t target_fps_den;
    mojo8_palette_kind_t palette_kind;
} mojo8_video_profile_t;

typedef struct mojo8_audio_profile {
    uint32_t sample_rate;
    uint8_t output_channels;
    uint8_t pulse_channels;
    uint8_t triangle_channels;
    uint8_t noise_channels;
    uint8_t wave_channels;
    uint8_t dpcm_channels;
    uint8_t dac_bits;
} mojo8_audio_profile_t;

typedef struct mojo8_profile {
    const char* name;
    mojo8_video_profile_t video;
    mojo8_audio_profile_t audio;
} mojo8_profile_t;

MOJO8_API mojo8_status_t mojo8_profile_init_preset(
    mojo8_profile_t* out_profile,
    mojo8_preset_t preset
);

MOJO8_API mojo8_status_t mojo8_profile_validate(const mojo8_profile_t* profile);

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_PROFILE_H */
