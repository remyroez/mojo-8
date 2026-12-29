#ifndef MOJO8_MOJO8_H
#define MOJO8_MOJO8_H

#include "mojo8/audio.h"
#include "mojo8/profile.h"
#include "mojo8/types.h"
#include "mojo8/video.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mojo8_config {
    mojo8_profile_t profile;
    mojo8_allocator_t allocator;
} mojo8_config_t;

MOJO8_API const char* mojo8_version_string(void);

MOJO8_API mojo8_status_t mojo8_config_init_default(
    mojo8_config_t* out_config,
    mojo8_preset_t preset
);

MOJO8_API mojo8_status_t mojo8_create(
    const mojo8_config_t* config,
    mojo8_context_t** out_ctx
);

MOJO8_API void mojo8_destroy(mojo8_context_t* ctx);

MOJO8_API mojo8_status_t mojo8_reset(mojo8_context_t* ctx);

MOJO8_API mojo8_status_t mojo8_step_frame(mojo8_context_t* ctx);

MOJO8_API const mojo8_profile_t* mojo8_get_profile(const mojo8_context_t* ctx);

MOJO8_API uint64_t mojo8_get_frame_count(const mojo8_context_t* ctx);

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_MOJO8_H */
