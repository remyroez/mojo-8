#ifndef MOJO8_MOJO8_H
#define MOJO8_MOJO8_H

#include "mojo8/audio.h"
#include "mojo8/types.h"
#include "mojo8/video.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mojo8_config {
    mojo8_video_config_t video;
    mojo8_audio_config_t audio;
    mojo8_allocator_t allocator;
} mojo8_config_t;

MOJO8_API const char* mojo8_version_string(void);

MOJO8_API mojo8_status_t mojo8_config_validate(const mojo8_config_t* config);

MOJO8_API mojo8_status_t mojo8_create(
    const mojo8_config_t* config,
    mojo8_context_t** out_ctx
);

MOJO8_API void mojo8_destroy(mojo8_context_t* ctx);

/* Restores the power-on state. Returns MOJO8_ERR_INVALID_ARG when called from a render callback. */
MOJO8_API mojo8_status_t mojo8_reset(mojo8_context_t* ctx);

MOJO8_API mojo8_status_t mojo8_step_frame(mojo8_context_t* ctx);

MOJO8_API const mojo8_config_t* mojo8_get_config(const mojo8_context_t* ctx);

MOJO8_API uint64_t mojo8_get_frame_count(const mojo8_context_t* ctx);

/* ---- State serialization. See docs/state-spec.md for the format and all validation rules. ---- */

/*
 * Returns the exact serialized byte size for `ctx`.
 * Constant for the lifetime of `ctx`, or 0 if `ctx` is NULL.
 */
MOJO8_API size_t mojo8_state_size(const mojo8_context_t* ctx);

/*
 * Serializes the complete video and audio runtime state of `ctx` into `out_data`.
 * `out_size` must be >= `mojo8_state_size(ctx)`.
 * If `out_written` is non-NULL, receives the exact number of bytes written on success.
 * Performs zero dynamic allocations. Rejects calls made from render callbacks.
 * Does NOT serialize host callbacks, allocator, or `audio.muted`.
 */
MOJO8_API mojo8_status_t mojo8_state_save(
    const mojo8_context_t* ctx,
    void* out_data,
    size_t out_size,
    size_t* out_written
);

/*
 * Validates and restores a serialized state from `data` (`size` bytes) into `ctx`.
 * `size` must be >= the serialized state size (trailing bytes are ignored for libretro
 * compatibility). Atomic: validates header, version, CRC32, full config match, and all
 * internal invariants before mutating `ctx`. Preserves host callbacks, allocator, and
 * `audio.muted`. Performs zero dynamic allocations. Rejects calls made from render callbacks.
 */
MOJO8_API mojo8_status_t mojo8_state_load(
    mojo8_context_t* ctx,
    const void* data,
    size_t size
);

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_MOJO8_H */
