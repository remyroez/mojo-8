#include "mojo8/profile.h"

#include <stddef.h>

mojo8_status_t mojo8_profile_init_preset(
    mojo8_profile_t* out_profile,
    mojo8_preset_t preset
) {
    if (out_profile == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    switch (preset) {
    case MOJO8_PRESET_FES_NES:
        out_profile->name = "FES-NES";
        out_profile->video.width = 256U;
        out_profile->video.height = 240U;
        out_profile->video.tile_width = 8U;
        out_profile->video.tile_height = 8U;
        out_profile->video.attribute_cell_width = 16U;
        out_profile->video.attribute_cell_height = 16U;
        out_profile->video.master_palette_size = 64U;
        out_profile->video.bg_palette_count = 4U;
        out_profile->video.obj_palette_count = 4U;
        out_profile->video.colors_per_palette = 4U;
        out_profile->video.max_sprites = 64U;
        out_profile->video.max_sprites_per_scanline = 8U;
        out_profile->video.target_fps_num = 60U;
        out_profile->video.target_fps_den = 1U;
        out_profile->video.palette_kind = MOJO8_PALETTE_NES_2C02;

        out_profile->audio.sample_rate = 44100U;
        out_profile->audio.output_channels = 2U;
        out_profile->audio.pulse_channels = 2U;
        out_profile->audio.triangle_channels = 1U;
        out_profile->audio.noise_channels = 1U;
        out_profile->audio.wave_channels = 0U;
        out_profile->audio.dpcm_channels = 1U;
        out_profile->audio.dac_bits = 4U;
        return MOJO8_OK;

    case MOJO8_PRESET_HANDHELD_8:
        out_profile->name = "Handheld-8";
        out_profile->video.width = 160U;
        out_profile->video.height = 144U;
        out_profile->video.tile_width = 8U;
        out_profile->video.tile_height = 8U;
        out_profile->video.attribute_cell_width = 8U;
        out_profile->video.attribute_cell_height = 8U;
        out_profile->video.master_palette_size = 4U;
        out_profile->video.bg_palette_count = 1U;
        out_profile->video.obj_palette_count = 2U;
        out_profile->video.colors_per_palette = 4U;
        out_profile->video.max_sprites = 40U;
        out_profile->video.max_sprites_per_scanline = 10U;
        out_profile->video.target_fps_num = 60U;
        out_profile->video.target_fps_den = 1U;
        out_profile->video.palette_kind = MOJO8_PALETTE_DMG_4;

        out_profile->audio.sample_rate = 44100U;
        out_profile->audio.output_channels = 2U;
        out_profile->audio.pulse_channels = 2U;
        out_profile->audio.triangle_channels = 0U;
        out_profile->audio.noise_channels = 1U;
        out_profile->audio.wave_channels = 1U;
        out_profile->audio.dpcm_channels = 0U;
        out_profile->audio.dac_bits = 4U;
        return MOJO8_OK;

    case MOJO8_PRESET_MASTER_8:
        out_profile->name = "Master-8";
        out_profile->video.width = 256U;
        out_profile->video.height = 192U;
        out_profile->video.tile_width = 8U;
        out_profile->video.tile_height = 8U;
        out_profile->video.attribute_cell_width = 8U;
        out_profile->video.attribute_cell_height = 8U;
        out_profile->video.master_palette_size = 64U;
        out_profile->video.bg_palette_count = 1U;
        out_profile->video.obj_palette_count = 1U;
        out_profile->video.colors_per_palette = 16U;
        out_profile->video.max_sprites = 64U;
        out_profile->video.max_sprites_per_scanline = 8U;
        out_profile->video.target_fps_num = 60U;
        out_profile->video.target_fps_den = 1U;
        out_profile->video.palette_kind = MOJO8_PALETTE_RGB222;

        out_profile->audio.sample_rate = 44100U;
        out_profile->audio.output_channels = 2U;
        out_profile->audio.pulse_channels = 3U;
        out_profile->audio.triangle_channels = 0U;
        out_profile->audio.noise_channels = 1U;
        out_profile->audio.wave_channels = 0U;
        out_profile->audio.dpcm_channels = 0U;
        out_profile->audio.dac_bits = 4U;
        return MOJO8_OK;

    default:
        return MOJO8_ERR_INVALID_ARG;
    }
}

mojo8_status_t mojo8_profile_validate(const mojo8_profile_t* profile) {
    if (profile == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const mojo8_video_profile_t* v = &profile->video;
    const mojo8_audio_profile_t* a = &profile->audio;

    if (v->width == 0U || v->height == 0U || v->width > 1024U || v->height > 1024U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (v->tile_width == 0U || v->tile_height == 0U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if ((v->width % v->tile_width) != 0U || (v->height % v->tile_height) != 0U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (v->attribute_cell_width == 0U || v->attribute_cell_height == 0U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (v->master_palette_size == 0U || v->master_palette_size > MOJO8_MAX_MASTER_PALETTE) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (v->colors_per_palette == 0U || v->colors_per_palette > v->master_palette_size) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (v->target_fps_num == 0U || v->target_fps_den == 0U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }

    if (a->sample_rate < 8000U || a->sample_rate > 192000U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (a->output_channels != 1U && a->output_channels != 2U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (a->pulse_channels > MOJO8_MAX_PULSE_CHANNELS) {
        return MOJO8_ERR_INVALID_PROFILE;
    }
    if (a->dac_bits == 0U || a->dac_bits > 16U) {
        return MOJO8_ERR_INVALID_PROFILE;
    }

    return MOJO8_OK;
}
