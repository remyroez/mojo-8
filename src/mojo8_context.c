#include "mojo8_internal.h"

#include <stdlib.h>
#include <string.h>

static void* mojo8_default_alloc(size_t size, void* user_data) {
    (void)user_data;
    return malloc(size);
}

static void mojo8_default_free(void* ptr, void* user_data) {
    (void)user_data;
    free(ptr);
}

const char* mojo8_version_string(void) {
    return "0.1.0";
}

mojo8_status_t mojo8_config_validate(const mojo8_config_t* config) {
    if (config == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const mojo8_video_config_t* v = &config->video;
    const mojo8_audio_config_t* a = &config->audio;

    if (v->width == 0U || v->height == 0U || v->width > MOJO8_MAX_SCREEN_DIMENSION ||
        v->height > MOJO8_MAX_SCREEN_DIMENSION) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->tile_width == 0U || v->tile_height == 0U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if ((v->width % v->tile_width) != 0U || (v->height % v->tile_height) != 0U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->attribute_cell_width == 0U || v->attribute_cell_height == 0U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->palette_size == 0U || v->palette_size > MOJO8_MAX_PALETTE_SIZE) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->colors_per_palette == 0U || v->colors_per_palette > v->palette_size) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->bg_palette_count == 0U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->pattern_table_count == 0U || v->tiles_per_pattern_table == 0U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->nametable_count == 0U || v->nametable_count > MOJO8_MAX_NAMETABLES) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (v->max_sprites > 0U &&
        (v->obj_palette_count == 0U || v->max_sprites_per_scanline == 0U)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    mojo8_video_layout_t layout;
    if (!mojo8_video_compute_layout(v, &layout)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    if (a->sample_rate < 8000U || a->sample_rate > 192000U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (a->output_channels != 1U && a->output_channels != 2U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (a->pulse_channels > MOJO8_MAX_PULSE_CHANNELS) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (a->dac_bits == 0U || a->dac_bits > 16U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    /* Custom allocators must provide both callbacks, or neither. */
    if ((config->allocator.alloc == NULL) != (config->allocator.free == NULL)) {
        return MOJO8_ERR_INVALID_ARG;
    }

    return MOJO8_OK;
}

mojo8_status_t mojo8_create(
    const mojo8_config_t* config,
    mojo8_context_t** out_ctx
) {
    if (config == NULL || out_ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    *out_ctx = NULL;

    mojo8_status_t status = mojo8_config_validate(config);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_allocator_t alloc = config->allocator;
    if (alloc.alloc == NULL) {
        alloc.alloc = mojo8_default_alloc;
        alloc.free = mojo8_default_free;
        alloc.user_data = NULL;
    }

    mojo8_context_t* ctx = (mojo8_context_t*)alloc.alloc(sizeof(mojo8_context_t), alloc.user_data);
    if (ctx == NULL) {
        return MOJO8_ERR_OUT_OF_MEMORY;
    }

    memset(ctx, 0, sizeof(*ctx));
    ctx->config = *config;
    ctx->allocator = alloc;

    status = mojo8_video_alloc_state(ctx);
    if (status != MOJO8_OK) {
        alloc.free(ctx, alloc.user_data);
        return status;
    }

    mojo8_video_reset_state(ctx);
    mojo8_audio_reset_state(ctx);

    *out_ctx = ctx;
    return MOJO8_OK;
}

void mojo8_destroy(mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return;
    }
    mojo8_video_free_state(ctx);
    mojo8_free_fn free_fn = ctx->allocator.free;
    void* user_data = ctx->allocator.user_data;
    free_fn(ctx, user_data);
}

mojo8_status_t mojo8_reset(mojo8_context_t* ctx) {
    /* A reset from a render callback would clear the status flags latched for this frame. */
    if (ctx == NULL || ctx->video.rendering) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->frame_count = 0U;
    mojo8_video_reset_state(ctx);
    mojo8_audio_reset_state(ctx);
    return MOJO8_OK;
}

mojo8_status_t mojo8_step_frame(mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->frame_count += 1U;
    return MOJO8_OK;
}

const mojo8_config_t* mojo8_get_config(const mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return NULL;
    }
    return &ctx->config;
}

uint64_t mojo8_get_frame_count(const mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return 0U;
    }
    return ctx->frame_count;
}
