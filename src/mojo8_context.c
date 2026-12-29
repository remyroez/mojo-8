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

mojo8_status_t mojo8_config_init_default(
    mojo8_config_t* out_config,
    mojo8_preset_t preset
) {
    if (out_config == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    memset(out_config, 0, sizeof(*out_config));
    return mojo8_profile_init_preset(&out_config->profile, preset);
}

mojo8_status_t mojo8_create(
    const mojo8_config_t* config,
    mojo8_context_t** out_ctx
) {
    if (config == NULL || out_ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    *out_ctx = NULL;

    mojo8_status_t status = mojo8_profile_validate(&config->profile);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_allocator_t alloc = config->allocator;
    if (alloc.alloc == NULL && alloc.free == NULL) {
        alloc.alloc = mojo8_default_alloc;
        alloc.free = mojo8_default_free;
        alloc.user_data = NULL;
    } else if (alloc.alloc == NULL || alloc.free == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    mojo8_context_t* ctx = (mojo8_context_t*)alloc.alloc(sizeof(mojo8_context_t), alloc.user_data);
    if (ctx == NULL) {
        return MOJO8_ERR_OUT_OF_MEMORY;
    }

    memset(ctx, 0, sizeof(*ctx));
    ctx->profile = config->profile;
    ctx->allocator = alloc;
    mojo8_video_init_palette(ctx);
    mojo8_audio_reset_state(ctx);

    *out_ctx = ctx;
    return MOJO8_OK;
}

void mojo8_destroy(mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return;
    }
    mojo8_free_fn free_fn = ctx->allocator.free;
    void* user_data = ctx->allocator.user_data;
    free_fn(ctx, user_data);
}

mojo8_status_t mojo8_reset(mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->frame_count = 0U;
    mojo8_video_init_palette(ctx);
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

const mojo8_profile_t* mojo8_get_profile(const mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return NULL;
    }
    return &ctx->profile;
}

uint64_t mojo8_get_frame_count(const mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return 0U;
    }
    return ctx->frame_count;
}
