#include "mojo8_internal.h"

#include <string.h>

mojo8_status_t mojo8_video_get_size(
    const mojo8_context_t* ctx,
    uint16_t* out_width,
    uint16_t* out_height
) {
    if (ctx == NULL || out_width == NULL || out_height == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    *out_width = ctx->config.video.width;
    *out_height = ctx->config.video.height;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_render(
    const mojo8_context_t* ctx,
    uint8_t* out_indices,
    size_t out_stride_bytes
) {
    if (ctx == NULL || out_indices == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const uint16_t width = ctx->config.video.width;
    const uint16_t height = ctx->config.video.height;
    if (out_stride_bytes < (size_t)width) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    for (uint16_t y = 0; y < height; ++y) {
        memset(out_indices + ((size_t)y * out_stride_bytes), 0, width);
    }

    return MOJO8_OK;
}
