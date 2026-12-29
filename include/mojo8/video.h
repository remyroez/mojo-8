#ifndef MOJO8_VIDEO_H
#define MOJO8_VIDEO_H

#include "mojo8/types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOJO8_MAX_PALETTE_SIZE 256U

typedef struct mojo8_video_config {
    uint16_t width;
    uint16_t height;
    uint8_t tile_width;
    uint8_t tile_height;
    uint8_t attribute_cell_width;
    uint8_t attribute_cell_height;
    uint16_t palette_size;
    uint8_t bg_palette_count;
    uint8_t obj_palette_count;
    uint8_t colors_per_palette;
    uint16_t max_sprites;
    uint8_t max_sprites_per_scanline;
} mojo8_video_config_t;

MOJO8_API mojo8_status_t mojo8_video_get_size(
    const mojo8_context_t* ctx,
    uint16_t* out_width,
    uint16_t* out_height
);

/*
 * Renders the current frame into `out_indices` as 8-bit palette indices in
 * `[0, palette_size - 1]`, one byte per pixel. Mapping indices to colors is up to the host.
 * Until tile and sprite VRAM are implemented, every pixel is palette index 0.
 * `out_stride_bytes` is the distance between rows and must be >= `width`; `out_indices` must
 * hold `out_stride_bytes * (height - 1) + width` bytes. Row padding is never written.
 */
MOJO8_API mojo8_status_t mojo8_video_render(
    const mojo8_context_t* ctx,
    uint8_t* out_indices,
    size_t out_stride_bytes
);

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_VIDEO_H */
