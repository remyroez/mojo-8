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

MOJO8_INTERNAL bool mojo8_size_mul(size_t* value, size_t factor) {
    if (factor != 0U && *value > SIZE_MAX / factor) {
        return false;
    }
    *value *= factor;
    return true;
}

MOJO8_INTERNAL bool mojo8_size_add(size_t* value, size_t amount) {
    if (amount > SIZE_MAX - *value) {
        return false;
    }
    *value += amount;
    return true;
}

MOJO8_INTERNAL void* mojo8_buffer_alloc(const mojo8_allocator_t* allocator, size_t size, bool* ok) {
    if (!*ok || size == 0U) {
        return NULL;
    }
    void* ptr = allocator->alloc(size, allocator->user_data);
    if (ptr == NULL) {
        *ok = false;
    }
    return ptr;
}

MOJO8_INTERNAL void mojo8_buffer_free(const mojo8_allocator_t* allocator, void* ptr) {
    if (ptr != NULL) {
        allocator->free(ptr, allocator->user_data);
    }
}

#define MOJO8_VERSION_STR_IMPL(value) #value
#define MOJO8_VERSION_STR(value) MOJO8_VERSION_STR_IMPL(value)

const char* mojo8_version_string(void) {
    return MOJO8_VERSION_STR(MOJO8_VERSION_MAJOR) "."
           MOJO8_VERSION_STR(MOJO8_VERSION_MINOR) "."
           MOJO8_VERSION_STR(MOJO8_VERSION_PATCH);
}

/* Checks the fields of an enabled video config; its VRAM sizes are checked separately. */
static bool mojo8_video_config_is_valid(const mojo8_video_config_t* v) {
    if (v->width == 0U || v->height == 0U || v->width > MOJO8_MAX_SCREEN_DIMENSION ||
        v->height > MOJO8_MAX_SCREEN_DIMENSION) {
        return false;
    }
    if (v->tile_width == 0U || v->tile_height == 0U) {
        return false;
    }
    if ((v->width % v->tile_width) != 0U || (v->height % v->tile_height) != 0U) {
        return false;
    }
    if (v->attribute_cell_width == 0U || v->attribute_cell_height == 0U) {
        return false;
    }
    if (v->palette_size == 0U || v->palette_size > MOJO8_MAX_PALETTE_SIZE) {
        return false;
    }
    if (v->colors_per_palette == 0U || v->colors_per_palette > v->palette_size) {
        return false;
    }
    if (v->bg_palette_count == 0U) {
        return false;
    }
    if (v->pattern_table_count == 0U || v->tiles_per_pattern_table == 0U) {
        return false;
    }
    if (v->nametable_count == 0U || v->nametable_count > MOJO8_MAX_NAMETABLES) {
        return false;
    }
    if (v->max_sprites > 0U &&
        (v->obj_palette_count == 0U || v->max_sprites_per_scanline == 0U)) {
        return false;
    }
    return true;
}

mojo8_status_t mojo8_config_validate(const mojo8_config_t* config) {
    if (config == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const mojo8_video_config_t* v = &config->video;
    const mojo8_audio_config_t* a = &config->audio;

    /* All fields 0 / NULL selects an audio-only context. Anything else must be a complete config. */
    if (!mojo8_video_config_is_disabled(v) && !mojo8_video_config_is_valid(v)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    mojo8_video_layout_t layout;
    if (!mojo8_video_compute_layout(v, &layout)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    if (a->sample_rate < MOJO8_AUDIO_MIN_SAMPLE_RATE ||
        a->sample_rate > MOJO8_AUDIO_MAX_SAMPLE_RATE) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (a->clock_hz < a->sample_rate || a->clock_hz > MOJO8_AUDIO_MAX_CLOCK_HZ) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (a->output_channels != 1U && a->output_channels != 2U) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (a->mixer != MOJO8_AUDIO_MIXER_NES_NONLINEAR && a->mixer != MOJO8_AUDIO_MIXER_LINEAR) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (a->frame_seq_mode != MOJO8_AUDIO_FRAME_SEQ_OFF &&
        a->frame_seq_mode != MOJO8_AUDIO_FRAME_SEQ_4_STEP &&
        a->frame_seq_mode != MOJO8_AUDIO_FRAME_SEQ_5_STEP) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    mojo8_audio_layout_t audio_layout;
    if (!mojo8_audio_compute_layout(a, &audio_layout)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    size_t state_size;
    if (!mojo8_state_compute_size(config, &layout, &audio_layout, &state_size)) {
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
    status = mojo8_audio_alloc_state(ctx);
    if (status != MOJO8_OK) {
        mojo8_video_free_state(ctx);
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
    mojo8_audio_free_state(ctx);
    mojo8_video_free_state(ctx);
    mojo8_free_fn free_fn = ctx->allocator.free;
    void* user_data = ctx->allocator.user_data;
    free_fn(ctx, user_data);
}

mojo8_status_t mojo8_reset(mojo8_context_t* ctx) {
    /* A reset from a render callback would clear state that the renderer is still using. */
    if (ctx == NULL || ctx->video.rendering || ctx->audio.rendering) {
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
