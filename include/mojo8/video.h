#ifndef MOJO8_VIDEO_H
#define MOJO8_VIDEO_H

#include "mojo8/types.h"

#ifdef __cplusplus
extern "C" {
#endif

MOJO8_API size_t mojo8_pixel_format_bytes_per_pixel(mojo8_pixel_format_t format);

MOJO8_API mojo8_status_t mojo8_video_get_size(
    const mojo8_context_t* ctx,
    uint16_t* out_width,
    uint16_t* out_height
);

MOJO8_API uint32_t mojo8_video_get_master_palette_color(
    const mojo8_context_t* ctx,
    uint8_t index
);

MOJO8_API mojo8_status_t mojo8_video_set_demo_pattern(
    mojo8_context_t* ctx,
    bool enabled
);

MOJO8_API mojo8_status_t mojo8_video_render(
    const mojo8_context_t* ctx,
    void* out_pixels,
    size_t out_stride_bytes,
    mojo8_pixel_format_t format
);

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_VIDEO_H */
