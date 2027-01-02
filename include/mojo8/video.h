#ifndef MOJO8_VIDEO_H
#define MOJO8_VIDEO_H

#include "mojo8/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Tile / nametable / attribute / sprite PPU. See docs/video-spec.md for the full specification.
 *
 * Unless noted otherwise, functions return:
 *   MOJO8_ERR_INVALID_ARG     a required pointer is NULL, an element count does not match the
 *                             configured size, or an enum / flag value is unknown
 *   MOJO8_ERR_INVALID_CONFIG  the context is audio-only (see mojo8_video_config_t); reported by
 *                             every setter, by every getter that reads VRAM, palettes or sprites,
 *                             and by mojo8_video_render(), right after the NULL checks
 *   MOJO8_ERR_OUT_OF_RANGE    an index, coordinate, or stored value exceeds its configured limit
 * A failed call leaves the context unchanged; bulk writes validate every element first.
 */

#define MOJO8_MAX_PALETTE_SIZE 256U
#define MOJO8_MAX_NAMETABLES 4U

/* OAM Y value used for hidden sprites (the reset default). */
#define MOJO8_SPRITE_HIDDEN_Y UINT16_MAX

#define MOJO8_SPRITE_FLAG_BEHIND_BG ((uint8_t)0x01U)
#define MOJO8_SPRITE_FLAG_FLIP_H ((uint8_t)0x02U)
#define MOJO8_SPRITE_FLAG_FLIP_V ((uint8_t)0x04U)

/* Physical nametable shown in each quadrant of the 2x2 logical background. */
typedef enum mojo8_mirroring {
    MOJO8_MIRROR_HORIZONTAL = 0, /* [0, 0 / 1, 1], needs nametable_count >= 2 */
    MOJO8_MIRROR_VERTICAL = 1,   /* [0, 1 / 0, 1], needs nametable_count >= 2 */
    MOJO8_MIRROR_SINGLE = 2,     /* [0, 0 / 0, 0] */
    MOJO8_MIRROR_FOUR_SCREEN = 3 /* [0, 1 / 2, 3], needs nametable_count >= 4 */
} mojo8_mirroring_t;

/* Sprites are one tile (8X8) or two vertically stacked tiles (8X16) of the configured tile size. */
typedef enum mojo8_sprite_mode {
    MOJO8_SPRITE_MODE_8X8 = 0,
    MOJO8_SPRITE_MODE_8X16 = 1
} mojo8_sprite_mode_t;

/*
 * Called at the start of every scanline, before its sprites are evaluated and its pixels are
 * rendered. Changes made here affect this scanline and all following ones.
 */
typedef void (*mojo8_scanline_cb)(mojo8_context_t* ctx, uint16_t scanline, void* user_data);

/*
 * Called at most once per frame with the position of the first sprite 0 hit. It runs once the
 * scanline containing the hit is complete, so changes made here affect the next scanline onward.
 */
typedef void (*mojo8_sprite0_hit_cb)(mojo8_context_t* ctx, uint16_t x, uint16_t y, void* user_data);

/*
 * Callbacks may call any mojo8_video_* setter or getter. They must not call mojo8_destroy().
 * mojo8_reset(), mojo8_state_save(), mojo8_state_load(), and a nested mojo8_video_render() on the
 * same context fail with MOJO8_ERR_INVALID_ARG.
 *
 * Both callbacks must return normally. Escaping via a C++ exception or longjmp skips clearing
 * the rendering flag and may leave the context unusable. Record errors or destruction requests
 * in the host and handle them after mojo8_video_render() returns.
 *
 * If every field is 0 / NULL, the video subsystem is disabled and the context is audio-only: it
 * allocates no VRAM. A config that only sets some of the required fields is invalid.
 */
typedef struct mojo8_video_config {
    uint16_t width;
    uint16_t height;
    uint8_t tile_width;
    uint8_t tile_height;
    uint8_t attribute_cell_width;
    uint8_t attribute_cell_height;
    uint16_t palette_size;
    uint8_t bg_palette_count;
    uint8_t obj_palette_count; /* May be 0 only when max_sprites is 0. */
    uint8_t colors_per_palette;
    uint8_t pattern_table_count;
    uint16_t tiles_per_pattern_table;
    uint8_t nametable_count; /* 1..MOJO8_MAX_NAMETABLES */
    uint16_t max_sprites;
    uint8_t max_sprites_per_scanline; /* May be 0 only when max_sprites is 0. */
    mojo8_scanline_cb on_scanline;       /* Optional. */
    mojo8_sprite0_hit_cb on_sprite0_hit; /* Optional. */
    void* callback_user_data;
} mojo8_video_config_t;

/* One OAM entry. The on-screen position is (x, y) plus the sprite plane offset. */
typedef struct mojo8_sprite {
    uint16_t x;
    uint16_t y;
    uint16_t tile_index;
    uint8_t palette;
    uint8_t flags; /* MOJO8_SPRITE_FLAG_* */
} mojo8_sprite_t;

/* `clip_*_left` hides that plane in the leftmost `tile_width` pixels. */
typedef struct mojo8_video_mask {
    bool show_bg;
    bool show_sprites;
    bool clip_bg_left;
    bool clip_sprites_left;
} mojo8_video_mask_t;

/* Latched while rendering; cleared at the start of the next render and by mojo8_reset(). */
typedef struct mojo8_video_status {
    bool sprite_0_hit;
    bool sprite_overflow;
} mojo8_video_status_t;

/* Snapshot of the PPU registers, as returned by mojo8_video_get_registers(). */
typedef struct mojo8_video_registers {
    uint32_t bg_scroll_x; /* As written, before wrapping. */
    uint32_t bg_scroll_y;
    int32_t sprite_offset_x;
    int32_t sprite_offset_y;
    mojo8_mirroring_t mirroring;
    mojo8_sprite_mode_t sprite_mode;
    uint8_t backdrop_color;
    uint8_t bg_pattern_table;
    uint8_t obj_pattern_table;
} mojo8_video_registers_t;

/*
 * Returns true if the video subsystem is enabled in `ctx`, or false if `ctx` is NULL or
 * audio-only.
 */
MOJO8_API bool mojo8_video_is_enabled(const mojo8_context_t* ctx);

/* Reports the configured screen size, or 0 x 0 if `ctx` is audio-only. */
MOJO8_API mojo8_status_t mojo8_video_get_size(
    const mojo8_context_t* ctx,
    uint16_t* out_width,
    uint16_t* out_height
);

/*
 * Reports the dimensions of one nametable, which are all 0 if `ctx` is audio-only. Any output
 * pointer may be NULL to skip it.
 */
MOJO8_API mojo8_status_t mojo8_video_get_nametable_size(
    const mojo8_context_t* ctx,
    uint16_t* out_tile_cols,
    uint16_t* out_tile_rows,
    uint16_t* out_block_cols,
    uint16_t* out_block_rows
);

/* ---- Pattern tables ---- */

/*
 * Writes one tile as `tile_width * tile_height` row-major bytes. Each byte is a palette-local
 * color index in `[0, colors_per_palette - 1]`; 0 is transparent.
 */
MOJO8_API mojo8_status_t mojo8_video_set_pattern_tile(
    mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t tile_index,
    const uint8_t* pixels,
    size_t pixel_count
);

/*
 * Writes `tile_count` consecutive tiles starting at `start_tile` in `table_index`.
 * `pixels` holds `tile_count * tile_width * tile_height` row-major palette-local indices in
 * `[0, colors_per_palette - 1]`. `pixels` may be NULL only when `tile_count` is 0.
 * Atomic: validates all pixels before copying; a failed call leaves pattern memory unchanged.
 */
MOJO8_API mojo8_status_t mojo8_video_write_pattern_tiles(
    mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t start_tile,
    const uint8_t* pixels,
    size_t tile_count
);

/* ---- Backdrop and palettes ---- */

/* Sets the master palette index shown where both planes are transparent. */
MOJO8_API mojo8_status_t mojo8_video_set_backdrop_color(
    mojo8_context_t* ctx,
    uint8_t color_index
);

/*
 * Write one sub-palette of `colors_per_palette` master palette indices. Entry 0 is stored but
 * never displayed because pattern value 0 is transparent.
 */
MOJO8_API mojo8_status_t mojo8_video_set_bg_palette(
    mojo8_context_t* ctx,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
);

MOJO8_API mojo8_status_t mojo8_video_set_obj_palette(
    mojo8_context_t* ctx,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
);

/* ---- Background plane ---- */

MOJO8_API mojo8_status_t mojo8_video_set_bg_pattern_table(
    mojo8_context_t* ctx,
    uint8_t table_index
);

/* Returns MOJO8_ERR_OUT_OF_RANGE when `nametable_count` is too small for the mode. */
MOJO8_API mojo8_status_t mojo8_video_set_mirroring(
    mojo8_context_t* ctx,
    mojo8_mirroring_t mirroring
);

/* Any value is valid; the scroll position wraps modulo (2 * width, 2 * height). */
MOJO8_API mojo8_status_t mojo8_video_set_bg_scroll(
    mojo8_context_t* ctx,
    uint32_t scroll_x,
    uint32_t scroll_y
);

MOJO8_API mojo8_status_t mojo8_video_set_nametable_tile(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t tile_x,
    uint16_t tile_y,
    uint16_t tile_index
);

/* Assigns a BG sub-palette to one attribute cell. */
MOJO8_API mojo8_status_t mojo8_video_set_nametable_block(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t block_x,
    uint16_t block_y,
    uint8_t palette_index
);

/* Replace a whole row-major table; the count must be exactly cols * rows. */
MOJO8_API mojo8_status_t mojo8_video_write_nametable_tiles(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    const uint16_t* tiles,
    size_t tile_count
);

MOJO8_API mojo8_status_t mojo8_video_write_nametable_blocks(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    const uint8_t* blocks,
    size_t block_count
);

/* ---- Sprite plane ---- */

/* Pattern table for 8X8 sprites. 8X16 sprites select theirs with bit 0 of the tile index. */
MOJO8_API mojo8_status_t mojo8_video_set_obj_pattern_table(
    mojo8_context_t* ctx,
    uint8_t table_index
);

MOJO8_API mojo8_status_t mojo8_video_set_sprite_mode(
    mojo8_context_t* ctx,
    mojo8_sprite_mode_t mode
);

/* Offset added to every sprite position, e.g. (0, 1) for the NES or (-8, -16) for the DMG. */
MOJO8_API mojo8_status_t mojo8_video_set_sprite_offset(
    mojo8_context_t* ctx,
    int32_t offset_x,
    int32_t offset_y
);

MOJO8_API mojo8_status_t mojo8_video_set_sprite(
    mojo8_context_t* ctx,
    uint16_t sprite_index,
    const mojo8_sprite_t* sprite
);

/* Zeroes every OAM entry and hides it with `y = MOJO8_SPRITE_HIDDEN_Y`. */
MOJO8_API mojo8_status_t mojo8_video_clear_sprites(mojo8_context_t* ctx);

/* ---- Mask and status ---- */

MOJO8_API mojo8_status_t mojo8_video_set_mask(
    mojo8_context_t* ctx,
    const mojo8_video_mask_t* mask
);

MOJO8_API mojo8_status_t mojo8_video_get_mask(
    const mojo8_context_t* ctx,
    mojo8_video_mask_t* out_mask
);

MOJO8_API mojo8_status_t mojo8_video_get_status(
    const mojo8_context_t* ctx,
    mojo8_video_status_t* out_status
);

/* ---- Inspection ---- */

/*
 * Read-only access to registers and VRAM for debuggers and tools. These functions copy the current
 * values, never allocate, and may be called from the video callbacks, where they see every change
 * made so far in the frame. Element counts must match the configured size exactly, as for the
 * setters. A failed call leaves the output untouched.
 *
 * If `ctx` is audio-only, mojo8_video_get_registers() succeeds and reports the reset values. The
 * other functions in this section have nothing to read and return MOJO8_ERR_INVALID_CONFIG, which
 * takes precedence over every check except those for NULL pointers.
 */

/*
 * Reads all registers except the mask and the status flags, which have their own getters above.
 * If `ctx` is audio-only, `mirroring` is MOJO8_MIRROR_SINGLE, `sprite_mode` is
 * MOJO8_SPRITE_MODE_8X8, and all other fields are 0.
 */
MOJO8_API mojo8_status_t mojo8_video_get_registers(
    const mojo8_context_t* ctx,
    mojo8_video_registers_t* out_regs
);

/* Reads one tile as `tile_width * tile_height` row-major palette-local color indices. */
MOJO8_API mojo8_status_t mojo8_video_get_pattern_tile(
    const mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t tile_index,
    uint8_t* out_pixels,
    size_t pixel_count
);

/* Read one sub-palette of `colors_per_palette` master palette indices, including entry 0. */
MOJO8_API mojo8_status_t mojo8_video_get_bg_palette(
    const mojo8_context_t* ctx,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
);

MOJO8_API mojo8_status_t mojo8_video_get_obj_palette(
    const mojo8_context_t* ctx,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
);

/* `nametable_index` is a physical nametable; mirroring does not apply. */
MOJO8_API mojo8_status_t mojo8_video_get_nametable_tile(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t tile_x,
    uint16_t tile_y,
    uint16_t* out_tile_index
);

/* Reads the BG sub-palette of one attribute cell. */
MOJO8_API mojo8_status_t mojo8_video_get_nametable_block(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t block_x,
    uint16_t block_y,
    uint8_t* out_palette_index
);

/* Read a whole row-major table; the count must be exactly cols * rows. */
MOJO8_API mojo8_status_t mojo8_video_read_nametable_tiles(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t* out_tiles,
    size_t tile_count
);

MOJO8_API mojo8_status_t mojo8_video_read_nametable_blocks(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint8_t* out_blocks,
    size_t block_count
);

/* Reads one OAM entry as it was written, without the sprite plane offset. */
MOJO8_API mojo8_status_t mojo8_video_get_sprite(
    const mojo8_context_t* ctx,
    uint16_t sprite_index,
    mojo8_sprite_t* out_sprite
);

/* ---- Rendering ---- */

/*
 * Renders one frame into `out_indices` as master palette indices in `[0, palette_size - 1]`, one
 * byte per pixel. Mapping indices to colors is up to the host.
 * `out_stride_bytes` is the distance between rows and must be >= `width` (otherwise
 * MOJO8_ERR_BUFFER_TOO_SMALL); `out_indices` must hold `out_stride_bytes * (height - 1) + width`
 * bytes. Row padding is never written.
 */
MOJO8_API mojo8_status_t mojo8_video_render(
    mojo8_context_t* ctx,
    uint8_t* out_indices,
    size_t out_stride_bytes
);

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_VIDEO_H */
