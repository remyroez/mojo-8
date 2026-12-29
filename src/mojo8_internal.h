#ifndef MOJO8_INTERNAL_H
#define MOJO8_INTERNAL_H

#include "mojo8/mojo8.h"

/* Largest supported width and height; also sizes the renderer's scanline buffers. */
#define MOJO8_MAX_SCREEN_DIMENSION 1024U

typedef struct mojo8_pulse_channel {
    uint32_t frequency_hz;
    uint32_t phase;
    mojo8_pulse_duty_t duty;
    uint8_t volume_4bit;
} mojo8_pulse_channel_t;

/* Element counts and byte sizes derived from a mojo8_video_config_t. */
typedef struct mojo8_video_layout {
    uint16_t tile_cols;
    uint16_t tile_rows;
    uint16_t block_cols;
    uint16_t block_rows;
    size_t tile_pixels;      /* Bytes per pattern tile. */
    size_t nametable_tiles;  /* Tile entries per nametable. */
    size_t nametable_blocks; /* Block entries per nametable. */
    size_t patterns_size;
    size_t tiles_size;
    size_t blocks_size;
    size_t bg_palettes_size;
    size_t obj_palettes_size;
    size_t sprites_size;
} mojo8_video_layout_t;

typedef struct mojo8_video_state {
    mojo8_video_layout_t layout;

    /* VRAM, allocated once in mojo8_create(). A buffer is NULL only when its size is 0. */
    uint8_t* patterns;       /* [table][tile][tile_height][tile_width] */
    uint16_t* tiles;         /* [nametable][tile_rows][tile_cols] */
    uint8_t* blocks;         /* [nametable][block_rows][block_cols] */
    uint8_t* bg_palettes;    /* [palette][colors_per_palette] */
    uint8_t* obj_palettes;   /* [palette][colors_per_palette] */
    mojo8_sprite_t* sprites; /* [max_sprites] */

    uint32_t bg_scroll_x;
    uint32_t bg_scroll_y;
    int32_t sprite_offset_x;
    int32_t sprite_offset_y;
    mojo8_mirroring_t mirroring;
    mojo8_sprite_mode_t sprite_mode;
    uint8_t backdrop_color;
    uint8_t bg_pattern_table;
    uint8_t obj_pattern_table;
    mojo8_video_mask_t mask;
    mojo8_video_status_t status;
    bool rendering; /* True while mojo8_video_render() is running. */
} mojo8_video_state_t;

struct mojo8_context {
    mojo8_config_t config;
    mojo8_allocator_t allocator;
    uint64_t frame_count;
    mojo8_video_state_t video;
    bool audio_muted;
    mojo8_pulse_channel_t pulse[MOJO8_MAX_PULSE_CHANNELS];
};

void mojo8_audio_reset_state(mojo8_context_t* ctx);

/* Computes VRAM sizes for an otherwise valid config. Returns false if a size overflows size_t. */
bool mojo8_video_compute_layout(
    const mojo8_video_config_t* config,
    mojo8_video_layout_t* out_layout
);

/* Allocates VRAM with `ctx->allocator`; on failure everything it allocated is freed again. */
mojo8_status_t mojo8_video_alloc_state(mojo8_context_t* ctx);
void mojo8_video_free_state(mojo8_context_t* ctx);
void mojo8_video_reset_state(mojo8_context_t* ctx);

#endif /* MOJO8_INTERNAL_H */
