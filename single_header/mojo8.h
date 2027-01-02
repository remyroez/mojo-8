/*
 * MOJO-8 0.1.1 - hardware-constrained 8-bit video and audio library (single-header build)
 *
 * GENERATED FILE - DO NOT EDIT DIRECTLY. Created by scripts/amalgamate.py from include/mojo8/ and
 * src/ of https://github.com/remyroez/mojo-8. The documents under docs/ that the comments mention
 * are in that repository.
 *
 * Usage: works as C11 and as C++11 or later. Include this file wherever you need the API, and in
 * exactly ONE .c or .cpp file define MOJO8_IMPLEMENTATION first:
 *
 *     #define MOJO8_IMPLEMENTATION
 *     #include "mojo8.h"
 *
 * Optionally, define MOJO8_STATIC as well to make every function static. The API is then private
 * to that file, so define both macros before its first (direct or indirect) include of mojo8.h,
 * and do not define MOJO8_STATIC in files without the implementation:
 *
 *     #define MOJO8_STATIC
 *     #define MOJO8_IMPLEMENTATION
 *     #include "mojo8.h"
 *
 * zlib License
 *
 * Copyright (c) 2026 remyroez
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be misrepresented or removed from any source
 *    distribution.
 */

#ifndef MOJO8_MOJO8_H
#define MOJO8_MOJO8_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ======== include/mojo8/types.h ======== */

#define MOJO8_VERSION_MAJOR 0
#define MOJO8_VERSION_MINOR 1
#define MOJO8_VERSION_PATCH 1

/*
 * Linkage of the public functions. Define MOJO8_STATIC to compile the implementation into a single
 * translation unit without exporting anything, or MOJO8_API to supply your own specifiers.
 */
#ifndef MOJO8_API
#  if defined(MOJO8_STATIC)
#    if defined(__GNUC__) || defined(__clang__)
#      define MOJO8_API __attribute__((unused)) static
#    else
#      define MOJO8_API static
#    endif
#  elif defined(_WIN32)
#    if defined(MOJO8_BUILDING_SHARED)
#      define MOJO8_API __declspec(dllexport)
#    elif defined(MOJO8_USING_SHARED)
#      define MOJO8_API __declspec(dllimport)
#    else
#      define MOJO8_API
#    endif
#  elif defined(__GNUC__) || defined(__clang__)
#    if defined(MOJO8_BUILDING_SHARED)
#      define MOJO8_API __attribute__((visibility("default")))
#    else
#      define MOJO8_API
#    endif
#  else
#    define MOJO8_API
#  endif
#endif

typedef enum mojo8_status {
    MOJO8_OK = 0,
    MOJO8_ERR_INVALID_ARG = -1,
    MOJO8_ERR_INVALID_CONFIG = -2,
    MOJO8_ERR_OUT_OF_MEMORY = -3,
    MOJO8_ERR_BUFFER_TOO_SMALL = -4,
    MOJO8_ERR_OUT_OF_RANGE = -5,
    MOJO8_ERR_INVALID_STATE = -6,       /* Serialized state is corrupted. */
    MOJO8_ERR_UNSUPPORTED_VERSION = -7, /* Serialized state has an unknown format version. */
    MOJO8_ERR_CONFIG_MISMATCH = -8      /* Serialized state belongs to a different config. */
} mojo8_status_t;

typedef void* (*mojo8_alloc_fn)(size_t size, void* user_data);
typedef void (*mojo8_free_fn)(void* ptr, void* user_data);

/*
 * Supply both callbacks or neither. Like malloc, `alloc` must return storage aligned for
 * max_align_t or NULL on failure. MOJO-8 releases each allocation with the matching `free`.
 */
typedef struct mojo8_allocator {
    mojo8_alloc_fn alloc;
    mojo8_free_fn free;
    void* user_data;
} mojo8_allocator_t;

typedef struct mojo8_context mojo8_context_t;

/* ======== include/mojo8/video.h ======== */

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

/* ======== include/mojo8/audio.h ======== */

/*
 * Pulse / triangle / noise / DMC APU. See docs/audio-spec.md for the full specification.
 *
 * Unless noted otherwise, functions return:
 *   MOJO8_ERR_INVALID_ARG   a required pointer is NULL or an enum value is unknown
 *   MOJO8_ERR_OUT_OF_RANGE  a channel index, period, volume, or memory range exceeds its limit
 * A failed call leaves the context unchanged; setters validate every field first.
 */

#define MOJO8_AUDIO_MIN_SAMPLE_RATE 8000U
#define MOJO8_AUDIO_MAX_SAMPLE_RATE 192000U
#define MOJO8_AUDIO_MAX_CLOCK_HZ 50000000U
#define MOJO8_AUDIO_MAX_TIMER_11BIT 2047U
#define MOJO8_AUDIO_MAX_DMC_LEVEL 127U

typedef enum mojo8_audio_mixer {
    MOJO8_AUDIO_MIXER_NES_NONLINEAR = 0, /* 2A03 resistor-ladder curve. */
    MOJO8_AUDIO_MIXER_LINEAR = 1         /* Equal weight for every configured channel. */
} mojo8_audio_mixer_t;

/* The frame sequencer clocks envelopes, sweeps, and length / linear counters. */
typedef enum mojo8_audio_frame_seq_mode {
    MOJO8_AUDIO_FRAME_SEQ_OFF = 0,    /* Never clocks: the host shapes every note itself. */
    MOJO8_AUDIO_FRAME_SEQ_4_STEP = 1, /* 240 Hz quarter frames, 120 Hz half frames. */
    MOJO8_AUDIO_FRAME_SEQ_5_STEP = 2  /* 192 Hz / 96 Hz on average. */
} mojo8_audio_frame_seq_mode_t;

/* Output buses a channel feeds. With mono output, everything except OFF feeds the single bus. */
typedef enum mojo8_audio_pan {
    MOJO8_PAN_CENTER = 0,
    MOJO8_PAN_LEFT = 1,
    MOJO8_PAN_RIGHT = 2,
    MOJO8_PAN_OFF = 3
} mojo8_audio_pan_t;

typedef enum mojo8_pulse_duty {
    MOJO8_DUTY_12_5 = 0,
    MOJO8_DUTY_25 = 1,
    MOJO8_DUTY_50 = 2,
    MOJO8_DUTY_75 = 3
} mojo8_pulse_duty_t;

typedef enum mojo8_noise_mode {
    MOJO8_NOISE_LONG = 0, /* 32767-step sequence (hiss). */
    MOJO8_NOISE_SHORT = 1 /* 93- or 31-step sequence (metallic). */
} mojo8_noise_mode_t;

/*
 * Called from inside mojo8_audio_render() when a non-looping sample started with `irq_enabled`
 * has played its last bit. The channel is already inactive, so starting the next sample here
 * continues without a gap. Channel changes take effect on the very next APU cycle, and
 * mojo8_audio_set_muted() on the next PCM frame.
 *
 * The callback may call any other mojo8_audio_* function. It must not call mojo8_destroy().
 * mojo8_reset(), mojo8_state_save(), mojo8_state_load(), and a nested mojo8_audio_render() on the
 * same context fail with MOJO8_ERR_INVALID_ARG.
 *
 * The callback must return normally. Escaping via a C++ exception or longjmp skips clearing
 * the rendering flag and may leave the context unusable. Record errors or destruction requests
 * in the host and handle them after mojo8_audio_render() returns.
 */
typedef void (*mojo8_dmc_finish_cb)(mojo8_context_t* ctx, uint8_t channel_index, void* user_data);

/* APU constraints. Fixed for the lifetime of a context. */
typedef struct mojo8_audio_config {
    uint32_t sample_rate; /* MOJO8_AUDIO_MIN_SAMPLE_RATE..MOJO8_AUDIO_MAX_SAMPLE_RATE */
    uint32_t clock_hz;    /* APU clock: sample_rate..MOJO8_AUDIO_MAX_CLOCK_HZ */
    uint8_t output_channels; /* 1 (mono) or 2 (interleaved stereo) */
    uint8_t pulse_channels;
    uint8_t triangle_channels;
    uint8_t noise_channels;
    uint8_t dmc_channels;
    size_t dmc_memory_bytes; /* Sample RAM shared by all DMC channels. May be 0. */
    mojo8_audio_mixer_t mixer;
    mojo8_audio_frame_seq_mode_t frame_seq_mode;
    bool enable_filter; /* DC-blocking high-pass and low-pass; false returns the raw mix. */
    mojo8_dmc_finish_cb on_dmc_finish; /* Optional. Called only when mojo8_dmc_play_t.irq_enabled is true and loop is false. */
    void* callback_user_data;
} mojo8_audio_config_t;

/*
 * Channel parameters. All structs are safe to zero-initialize.
 *
 * Fields named `restart`, `reload`, `reload_*`, and `reset_phase` are one-shot triggers: true
 * performs the action, false leaves the running unit alone. Set them when a note starts and leave
 * them false when changing only pitch, volume, or duty.
 */

typedef struct mojo8_audio_envelope {
    bool constant_volume;     /* true: output `volume_or_period`; false: hardware decay 15..0 */
    bool loop;                /* Restart the decay at 0. Also halts the length counter. */
    uint8_t volume_or_period; /* 0..15: volume, or quarter frames per decay step minus 1 */
    bool restart;             /* Reload the decay level to 15 on the next quarter frame. */
} mojo8_audio_envelope_t;

typedef struct mojo8_audio_sweep {
    bool enabled;
    uint8_t period;       /* 0..7: half frames per update minus 1 */
    bool negate;          /* true: period decreases (pitch up); false: it increases */
    uint8_t shift;        /* 0..7: change is `timer_period >> shift`; 0 never changes the pitch */
    bool ones_complement; /* Negate as NES pulse 1 (one extra step down) instead of pulse 2. */
    bool reload;          /* Restart the sweep divider on the next half frame. */
} mojo8_audio_sweep_t;

typedef struct mojo8_pulse_params {
    bool enabled;
    uint16_t timer_period; /* 0..2047: f = clock_hz / (16 * (timer_period + 1)); < 8 is muted */
    mojo8_pulse_duty_t duty;
    mojo8_audio_pan_t pan;
    mojo8_audio_envelope_t envelope;
    mojo8_audio_sweep_t sweep;
    bool length_enabled;    /* Silence the channel when its length counter reaches 0. */
    uint8_t length_counter; /* Half frames to play; loaded only if `reload_length` is true. */
    bool reload_length;
    bool reset_phase; /* Restart the duty sequence. */
} mojo8_pulse_params_t;

typedef struct mojo8_triangle_params {
    bool enabled;
    uint16_t timer_period; /* 0..2047: f = clock_hz / (32 * (timer_period + 1)); < 2 is halted */
    mojo8_audio_pan_t pan;
    bool linear_enabled;   /* Halt the channel when its linear counter reaches 0. */
    bool control_flag;     /* Halt the length counter and keep reloading the linear counter. */
    uint8_t linear_reload; /* 0..127 quarter frames */
    bool reload_linear;    /* Reload the linear counter on the next quarter frame. */
    bool length_enabled;
    uint8_t length_counter; /* Half frames to play; loaded only if `reload_length` is true. */
    bool reload_length;
} mojo8_triangle_params_t;

typedef struct mojo8_noise_params {
    bool enabled;
    uint16_t timer_period; /* >= 1: APU cycles per LFSR shift */
    mojo8_noise_mode_t mode;
    mojo8_audio_pan_t pan;
    mojo8_audio_envelope_t envelope;
    bool length_enabled;
    uint8_t length_counter; /* Half frames to play; loaded only if `reload_length` is true. */
    bool reload_length;
} mojo8_noise_params_t;

typedef struct mojo8_dmc_play {
    uint16_t timer_period; /* >= 1: APU cycles per 1-bit delta */
    size_t sample_offset;  /* Byte offset into the DMC sample RAM. */
    size_t sample_length;  /* >= 1 byte; the sample must end within `dmc_memory_bytes` */
    bool loop;
    bool irq_enabled; /* Call `on_dmc_finish` at the end. Ignored while looping. */
    mojo8_audio_pan_t pan;
} mojo8_dmc_play_t;

/*
 * Live channel state, as returned by the mojo8_audio_get_*_status() functions. Levels are DAC
 * inputs before panning, mixing, and filtering. The length and linear counters are reported even
 * when the channel ignores them because `length_enabled` or `linear_enabled` is false.
 */

typedef struct mojo8_pulse_status {
    bool enabled;
    bool audible;          /* Producing sound: ignores the duty step, global mute, and pan. */
    bool period_muted;     /* timer_period < 8 or enabled sweep target > 2047. */
    uint16_t timer_period; /* Live effective timer period (reflects sweep updates). */
    mojo8_pulse_duty_t duty;
    mojo8_audio_pan_t pan;
    uint8_t volume;           /* Effective volume 0..15 (constant volume or hardware decay). */
    uint8_t envelope_decay;   /* Live hardware envelope decay level 0..15. */
    uint8_t length_remaining; /* Remaining length counter (half frames). */
    uint8_t current_level;    /* Instantaneous DAC output level 0..15 at current duty step. */
} mojo8_pulse_status_t;

typedef struct mojo8_triangle_status {
    bool enabled;
    bool running; /* Sequencer is advancing (not halted by enable/length/linear/period). */
    uint16_t timer_period;
    mojo8_audio_pan_t pan;
    uint8_t length_remaining; /* Remaining length counter (half frames). */
    uint8_t linear_remaining; /* Remaining linear counter (quarter frames). */
    uint8_t current_level;    /* Instantaneous DAC output level 0..15 (held while halted). */
} mojo8_triangle_status_t;

typedef struct mojo8_noise_status {
    bool enabled;
    bool audible;          /* Producing sound: ignores the LFSR bit, global mute, and pan. */
    uint16_t timer_period; /* 0 until first mojo8_audio_set_noise() after reset. */
    mojo8_noise_mode_t mode;
    mojo8_audio_pan_t pan;
    uint8_t volume;           /* Effective volume 0..15. */
    uint8_t envelope_decay;   /* Live hardware envelope decay level 0..15. */
    uint8_t length_remaining; /* Remaining length counter (half frames). */
    uint8_t current_level;    /* Instantaneous DAC output level 0..15 at current LFSR state. */
} mojo8_noise_status_t;

typedef struct mojo8_dmc_status {
    bool active;
    bool loop;
    bool irq_enabled;
    uint16_t timer_period; /* 0 until first mojo8_audio_dmc_start() after reset. */
    mojo8_audio_pan_t pan;
    uint8_t level; /* Current 7-bit DAC level 0..127. */
    size_t sample_offset;
    size_t sample_length;
    size_t bytes_remaining; /* Remaining sample bytes while active, 0 when inactive. */
} mojo8_dmc_status_t;

/* ---- Frequency helpers ---- */

/*
 * Convert a frequency in millihertz (440 Hz = 440000) to the nearest timer period, clamped to
 * 0..2047. A frequency of 0 returns the lowest pitch, 2047.
 */
MOJO8_API uint16_t mojo8_audio_mhz_to_pulse_period(uint32_t clock_hz, uint32_t freq_mhz);
MOJO8_API uint16_t mojo8_audio_mhz_to_triangle_period(uint32_t clock_hz, uint32_t freq_mhz);

/*
 * Convert an LFSR shift rate or DMC bit rate in hertz to the nearest timer period, clamped to
 * 1..65535. A rate of 0 returns 65535.
 */
MOJO8_API uint16_t mojo8_audio_hz_to_noise_period(uint32_t clock_hz, uint32_t rate_hz);
MOJO8_API uint16_t mojo8_audio_hz_to_dmc_period(uint32_t clock_hz, uint32_t rate_hz);

/* ---- Channels ---- */

MOJO8_API mojo8_status_t mojo8_audio_set_pulse(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_pulse_params_t* params
);

MOJO8_API mojo8_status_t mojo8_audio_set_triangle(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_triangle_params_t* params
);

MOJO8_API mojo8_status_t mojo8_audio_set_noise(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_noise_params_t* params
);

/* Copies `size` bytes into the DMC sample RAM. `data` may be NULL only when `size` is 0. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_write_memory(
    mojo8_context_t* ctx,
    size_t offset,
    const uint8_t* data,
    size_t size
);

/* Loads the 7-bit DAC directly. Works with or without a sample playing. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_set_level(
    mojo8_context_t* ctx,
    uint8_t ch,
    uint8_t level_7bit
);

MOJO8_API mojo8_status_t mojo8_audio_dmc_set_pan(
    mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_audio_pan_t pan
);

/* Starts a sample from the current DAC level, replacing any sample already playing. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_start(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_dmc_play_t* play
);

/* Stops at once and holds the current DAC level. Does not call `on_dmc_finish`. */
MOJO8_API mojo8_status_t mojo8_audio_dmc_stop(mojo8_context_t* ctx, uint8_t ch);

/* Returns false for a NULL context or an invalid channel. */
MOJO8_API bool mojo8_audio_dmc_is_active(const mojo8_context_t* ctx, uint8_t ch);

/* ---- Inspection ---- */

/*
 * Read-only access to the live channel state for debuggers and tools. These functions never
 * allocate and may be called from `on_dmc_finish`, where they see the state at that exact cycle.
 * A failed call leaves `out_status` untouched.
 */
MOJO8_API mojo8_status_t mojo8_audio_get_pulse_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_pulse_status_t* out_status
);

MOJO8_API mojo8_status_t mojo8_audio_get_triangle_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_triangle_status_t* out_status
);

MOJO8_API mojo8_status_t mojo8_audio_get_noise_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_noise_status_t* out_status
);

MOJO8_API mojo8_status_t mojo8_audio_get_dmc_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_dmc_status_t* out_status
);

/* ---- Output ---- */

/* While muted, the APU keeps running and callbacks still fire, but the output is all zeros. */
MOJO8_API mojo8_status_t mojo8_audio_set_muted(mojo8_context_t* ctx, bool muted);

/* Returns true for a NULL context. */
MOJO8_API bool mojo8_audio_is_muted(const mojo8_context_t* ctx);

/*
 * Renders `frame_count` audio frames into `out_pcm`, which must hold
 * `frame_count * config.audio.output_channels` samples (interleaved left, right for stereo).
 * `out_pcm` may be NULL only when `frame_count` is 0, which changes nothing.
 */
MOJO8_API mojo8_status_t mojo8_audio_render(
    mojo8_context_t* ctx,
    int16_t* out_pcm,
    size_t frame_count
);

/* ======== include/mojo8/mojo8.h ======== */

typedef struct mojo8_config {
    mojo8_video_config_t video;
    mojo8_audio_config_t audio;
    mojo8_allocator_t allocator;
} mojo8_config_t;

MOJO8_API const char* mojo8_version_string(void);

/*
 * Validation checks the config and size calculations. Success does not guarantee that the host
 * has enough memory or can render in real time. For untrusted content, set limits on screen and
 * tile dimensions, total tile count, DMC RAM, APU clock and channel counts before mojo8_create().
 */
MOJO8_API mojo8_status_t mojo8_config_validate(const mojo8_config_t* config);

MOJO8_API mojo8_status_t mojo8_create(
    const mojo8_config_t* config,
    mojo8_context_t** out_ctx
);

/* Never call from a render callback. Wait until the render call has returned. */
MOJO8_API void mojo8_destroy(mojo8_context_t* ctx);

/* Restores the power-on state. Returns MOJO8_ERR_INVALID_ARG when called from a render callback. */
MOJO8_API mojo8_status_t mojo8_reset(mojo8_context_t* ctx);

/*
 * Only increments `frame_count` by one. The host calls mojo8_video_render() to draw a frame
 * and mojo8_audio_render() to advance the audio clock and produce PCM.
 */
MOJO8_API mojo8_status_t mojo8_step_frame(mojo8_context_t* ctx);

/*
 * Returns the context's config, valid until mojo8_destroy(), or NULL if `ctx` is NULL.
 * Do not modify or free it. The host retains ownership of all callback user data.
 */
MOJO8_API const mojo8_config_t* mojo8_get_config(const mojo8_context_t* ctx);

/* Returns the frame counter, or 0 if `ctx` is NULL. */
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

/* Outside the guard above, so that an earlier plain include does not disable it. */
#ifdef MOJO8_IMPLEMENTATION
#ifndef MOJO8_IMPLEMENTATION_INCLUDED
#define MOJO8_IMPLEMENTATION_INCLUDED

#include <stdlib.h>
#include <string.h>

/* MSVC reports unused static functions at the end of the file, so this cannot be undone. */
#if defined(MOJO8_STATIC) && defined(_MSC_VER) && !defined(__clang__)
#  pragma warning(disable : 4505)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define MOJO8_INTERNAL static

/* ======== src/mojo8_internal.h ======== */

/* Largest supported width and height; also sizes the renderer's scanline buffers. */
#define MOJO8_MAX_SCREEN_DIMENSION 1024U

#define MOJO8_AUDIO_MAX_BUSES 2U
#define MOJO8_MAX_VOLUME 15U
#define MOJO8_MAX_LINEAR_RELOAD 127U
#define MOJO8_MAX_OUTPUT 32767U

/* Fixed-point formats: 1.0 in the filter coefficients and in the filter history. */
#define MOJO8_COEFF_SHIFT 28U
#define MOJO8_FILTER_SCALE INT64_C(65536)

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

/*
 * Runtime state of each audio channel. `params` holds the last values written by the host.
 *
 * A `timer` counts the APU cycles left until the channel's next clock. 0 means that the divider
 * reloads from the current period before it counts again, so period changes never cut a step short.
 */
typedef struct mojo8_envelope_state {
    bool start;
    uint8_t divider;
    uint8_t decay;
} mojo8_envelope_state_t;

typedef struct mojo8_pulse_channel {
    mojo8_pulse_params_t params; /* The sweep unit updates `params.timer_period`. */
    mojo8_envelope_state_t envelope;
    uint32_t timer;
    uint8_t step; /* 0..7 */
    uint8_t length;
    uint8_t sweep_divider;
    bool sweep_reload;
} mojo8_pulse_channel_t;

typedef struct mojo8_triangle_channel {
    mojo8_triangle_params_t params;
    uint32_t timer;
    uint8_t step; /* 0..31 */
    uint8_t length;
    uint8_t linear;
    bool linear_reload_flag;
} mojo8_triangle_channel_t;

typedef struct mojo8_noise_channel {
    mojo8_noise_params_t params; /* `timer_period` is 0 only until the first write. */
    mojo8_envelope_state_t envelope;
    uint32_t timer;
    uint16_t lfsr; /* 15 bits, never 0 */
    uint8_t length;
} mojo8_noise_channel_t;

typedef struct mojo8_dmc_channel {
    mojo8_dmc_play_t play;
    mojo8_audio_pan_t pan;
    uint32_t timer;
    size_t position; /* Byte index within the sample. */
    uint8_t bit;     /* Next bit of that byte, 0..7. */
    uint8_t shift;
    uint8_t level; /* 0..127 */
    bool active;
    bool finish_pending; /* on_dmc_finish must be called at the current cycle. */
} mojo8_dmc_channel_t;

/* Byte sizes of the audio allocations. */
typedef struct mojo8_audio_layout {
    size_t pulse_size;
    size_t triangle_size;
    size_t noise_size;
    size_t dmc_size;
    size_t dmc_memory_size;
} mojo8_audio_layout_t;

/* First-order filter section: y = (gain * (x -/+ x1) + pole * y1) / 2^28. */
typedef struct mojo8_filter_coeffs {
    int64_t gain;
    int64_t pole;
} mojo8_filter_coeffs_t;

/* Per-bus filter history in 1/65536 of an output step. */
typedef struct mojo8_filter_state {
    int64_t hp_in;
    int64_t hp_out;
    int64_t lp_in;
    int64_t lp_out;
} mojo8_filter_state_t;

typedef struct mojo8_audio_state {
    mojo8_audio_layout_t layout;

    /* Allocated once in mojo8_create(). A buffer is NULL only when its size is 0. */
    mojo8_pulse_channel_t* pulse;
    mojo8_triangle_channel_t* triangle;
    mojo8_noise_channel_t* noise;
    mojo8_dmc_channel_t* dmc;
    uint8_t* dmc_memory;

    /* Derived from the config by mojo8_audio_alloc_state(). */
    uint64_t nes_full_scale;
    mojo8_filter_coeffs_t high_pass;
    mojo8_filter_coeffs_t low_pass;

    uint32_t cycle_accum; /* Bresenham remainder of clock_hz / sample_rate. */
    uint32_t frame_accum; /* Bresenham remainder of the 240 Hz step clock. */
    uint8_t frame_step;
    mojo8_filter_state_t filter[MOJO8_AUDIO_MAX_BUSES];
    bool muted;
    bool rendering; /* True while mojo8_audio_render() is running. */
} mojo8_audio_state_t;

struct mojo8_context {
    mojo8_config_t config;
    mojo8_allocator_t allocator;
    uint64_t frame_count;
    mojo8_video_state_t video;
    mojo8_audio_state_t audio;
};

/* Multiply or increase `*value`, returning false (and leaving it unchanged) on size_t overflow. */
MOJO8_INTERNAL bool mojo8_size_mul(size_t* value, size_t factor);
MOJO8_INTERNAL bool mojo8_size_add(size_t* value, size_t amount);

/* Allocates `size` bytes. A size of 0 succeeds with NULL. Does nothing once `*ok` is false. */
MOJO8_INTERNAL void* mojo8_buffer_alloc(const mojo8_allocator_t* allocator, size_t size, bool* ok);
MOJO8_INTERNAL void mojo8_buffer_free(const mojo8_allocator_t* allocator, void* ptr);

/* Returns true if every field is 0 / NULL, which selects an audio-only context. */
MOJO8_INTERNAL bool mojo8_video_config_is_disabled(const mojo8_video_config_t* config);

/*
 * Computes VRAM sizes for an otherwise valid config; all are 0 if video is disabled. Returns false
 * if a size overflows size_t.
 */
MOJO8_INTERNAL bool mojo8_video_compute_layout(
    const mojo8_video_config_t* config,
    mojo8_video_layout_t* out_layout
);

/* Allocates VRAM with `ctx->allocator`; on failure everything it allocated is freed again. */
MOJO8_INTERNAL mojo8_status_t mojo8_video_alloc_state(mojo8_context_t* ctx);
MOJO8_INTERNAL void mojo8_video_free_state(mojo8_context_t* ctx);
MOJO8_INTERNAL void mojo8_video_reset_state(mojo8_context_t* ctx);

/*
 * The rules for stored values, shared by the setters and mojo8_state_load(). The *_check()
 * functions return the status that the matching setter reports.
 */
MOJO8_INTERNAL bool mojo8_all_below(const uint8_t* values, size_t count, uint16_t limit);
MOJO8_INTERNAL mojo8_status_t mojo8_mirroring_check(
    const mojo8_video_config_t* cfg,
    mojo8_mirroring_t mirroring
);
MOJO8_INTERNAL mojo8_status_t mojo8_sprite_check(
    const mojo8_video_config_t* cfg,
    const mojo8_sprite_t* sprite
);

MOJO8_INTERNAL bool mojo8_pan_is_valid(mojo8_audio_pan_t pan);
MOJO8_INTERNAL mojo8_status_t mojo8_pulse_params_check(const mojo8_pulse_params_t* params);
MOJO8_INTERNAL mojo8_status_t mojo8_triangle_params_check(const mojo8_triangle_params_t* params);
MOJO8_INTERNAL mojo8_status_t mojo8_noise_params_check(const mojo8_noise_params_t* params);
MOJO8_INTERNAL mojo8_status_t mojo8_dmc_play_check(
    const mojo8_dmc_play_t* play,
    size_t memory_size
);

/* Computes allocation sizes. Returns false if they (or their sum) overflow size_t. */
MOJO8_INTERNAL bool mojo8_audio_compute_layout(
    const mojo8_audio_config_t* config,
    mojo8_audio_layout_t* out_layout
);

/* Allocates channels and DMC RAM; on failure everything it allocated is freed again. */
MOJO8_INTERNAL mojo8_status_t mojo8_audio_alloc_state(mojo8_context_t* ctx);
MOJO8_INTERNAL void mojo8_audio_free_state(mojo8_context_t* ctx);
MOJO8_INTERNAL void mojo8_audio_reset_state(mojo8_context_t* ctx);

/* Computes the serialized state size. Returns false if it overflows size_t. */
MOJO8_INTERNAL bool mojo8_state_compute_size(
    const mojo8_config_t* config,
    const mojo8_video_layout_t* video,
    const mojo8_audio_layout_t* audio,
    size_t* out_size
);

/* ======== src/mojo8_context.c ======== */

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

/* ======== src/mojo8_video.c ======== */

#define MOJO8_SPRITE_FLAGS_ALL \
    (MOJO8_SPRITE_FLAG_BEHIND_BG | MOJO8_SPRITE_FLAG_FLIP_H | MOJO8_SPRITE_FLAG_FLIP_V)

/* Physical nametable for each logical quadrant (top-left, top-right, bottom-left, bottom-right). */
static const uint8_t mojo8_mirroring_map[4][4] = {
    {0U, 0U, 1U, 1U}, /* MOJO8_MIRROR_HORIZONTAL */
    {0U, 1U, 0U, 1U}, /* MOJO8_MIRROR_VERTICAL */
    {0U, 0U, 0U, 0U}, /* MOJO8_MIRROR_SINGLE */
    {0U, 1U, 2U, 3U}, /* MOJO8_MIRROR_FOUR_SCREEN */
};

/* ---- VRAM layout and lifetime ---- */

static uint16_t mojo8_div_ceil(uint16_t value, uint8_t divisor) {
    return (uint16_t)(((uint32_t)value + divisor - 1U) / divisor);
}

MOJO8_INTERNAL bool mojo8_video_config_is_disabled(const mojo8_video_config_t* config) {
    return config->width == 0U && config->height == 0U && config->tile_width == 0U &&
           config->tile_height == 0U && config->attribute_cell_width == 0U &&
           config->attribute_cell_height == 0U && config->palette_size == 0U &&
           config->bg_palette_count == 0U && config->obj_palette_count == 0U &&
           config->colors_per_palette == 0U && config->pattern_table_count == 0U &&
           config->tiles_per_pattern_table == 0U && config->nametable_count == 0U &&
           config->max_sprites == 0U && config->max_sprites_per_scanline == 0U &&
           config->on_scanline == NULL && config->on_sprite0_hit == NULL &&
           config->callback_user_data == NULL;
}

MOJO8_INTERNAL bool mojo8_video_compute_layout(
    const mojo8_video_config_t* config,
    mojo8_video_layout_t* out_layout
) {
    if (mojo8_video_config_is_disabled(config)) {
        memset(out_layout, 0, sizeof(*out_layout));
        return true;
    }

    mojo8_video_layout_t l;
    l.tile_cols = (uint16_t)(config->width / config->tile_width);
    l.tile_rows = (uint16_t)(config->height / config->tile_height);
    l.block_cols = mojo8_div_ceil(config->width, config->attribute_cell_width);
    l.block_rows = mojo8_div_ceil(config->height, config->attribute_cell_height);

    bool ok = true;

    l.tile_pixels = config->tile_width;
    ok = ok && mojo8_size_mul(&l.tile_pixels, config->tile_height);
    l.patterns_size = l.tile_pixels;
    ok = ok && mojo8_size_mul(&l.patterns_size, config->tiles_per_pattern_table);
    ok = ok && mojo8_size_mul(&l.patterns_size, config->pattern_table_count);

    l.nametable_tiles = l.tile_cols;
    ok = ok && mojo8_size_mul(&l.nametable_tiles, l.tile_rows);
    l.tiles_size = l.nametable_tiles;
    ok = ok && mojo8_size_mul(&l.tiles_size, config->nametable_count);
    ok = ok && mojo8_size_mul(&l.tiles_size, sizeof(uint16_t));

    l.nametable_blocks = l.block_cols;
    ok = ok && mojo8_size_mul(&l.nametable_blocks, l.block_rows);
    l.blocks_size = l.nametable_blocks;
    ok = ok && mojo8_size_mul(&l.blocks_size, config->nametable_count);

    l.bg_palettes_size = config->bg_palette_count;
    ok = ok && mojo8_size_mul(&l.bg_palettes_size, config->colors_per_palette);
    l.obj_palettes_size = config->obj_palette_count;
    ok = ok && mojo8_size_mul(&l.obj_palettes_size, config->colors_per_palette);

    l.sprites_size = config->max_sprites;
    ok = ok && mojo8_size_mul(&l.sprites_size, sizeof(mojo8_sprite_t));

    if (ok) {
        *out_layout = l;
    }
    return ok;
}

MOJO8_INTERNAL mojo8_status_t mojo8_video_alloc_state(mojo8_context_t* ctx) {
    mojo8_video_state_t* v = &ctx->video;
    if (!mojo8_video_compute_layout(&ctx->config.video, &v->layout)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    const mojo8_allocator_t* a = &ctx->allocator;
    bool ok = true;
    v->patterns = (uint8_t*)mojo8_buffer_alloc(a, v->layout.patterns_size, &ok);
    v->tiles = (uint16_t*)mojo8_buffer_alloc(a, v->layout.tiles_size, &ok);
    v->blocks = (uint8_t*)mojo8_buffer_alloc(a, v->layout.blocks_size, &ok);
    v->bg_palettes = (uint8_t*)mojo8_buffer_alloc(a, v->layout.bg_palettes_size, &ok);
    v->obj_palettes = (uint8_t*)mojo8_buffer_alloc(a, v->layout.obj_palettes_size, &ok);
    v->sprites = (mojo8_sprite_t*)mojo8_buffer_alloc(a, v->layout.sprites_size, &ok);
    if (!ok) {
        mojo8_video_free_state(ctx);
        return MOJO8_ERR_OUT_OF_MEMORY;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL void mojo8_video_free_state(mojo8_context_t* ctx) {
    mojo8_video_state_t* v = &ctx->video;
    const mojo8_allocator_t* a = &ctx->allocator;
    mojo8_buffer_free(a, v->sprites);
    mojo8_buffer_free(a, v->obj_palettes);
    mojo8_buffer_free(a, v->bg_palettes);
    mojo8_buffer_free(a, v->blocks);
    mojo8_buffer_free(a, v->tiles);
    mojo8_buffer_free(a, v->patterns);
    v->sprites = NULL;
    v->obj_palettes = NULL;
    v->bg_palettes = NULL;
    v->blocks = NULL;
    v->tiles = NULL;
    v->patterns = NULL;
}

static void mojo8_hide_sprites(mojo8_context_t* ctx) {
    mojo8_sprite_t hidden;
    memset(&hidden, 0, sizeof(hidden));
    hidden.y = MOJO8_SPRITE_HIDDEN_Y;
    for (uint16_t i = 0; i < ctx->config.video.max_sprites; ++i) {
        ctx->video.sprites[i] = hidden;
    }
}

MOJO8_INTERNAL void mojo8_video_reset_state(mojo8_context_t* ctx) {
    mojo8_video_state_t* v = &ctx->video;
    const bool enabled = mojo8_video_is_enabled(ctx);

    /* An audio-only context has no VRAM; passing its NULL buffers to memset() is undefined. */
    if (enabled) {
        memset(v->patterns, 0, v->layout.patterns_size);
        memset(v->tiles, 0, v->layout.tiles_size);
        memset(v->blocks, 0, v->layout.blocks_size);
        memset(v->bg_palettes, 0, v->layout.bg_palettes_size);
        if (v->obj_palettes != NULL) {
            memset(v->obj_palettes, 0, v->layout.obj_palettes_size);
        }
        mojo8_hide_sprites(ctx);
    }

    v->bg_scroll_x = 0U;
    v->bg_scroll_y = 0U;
    v->sprite_offset_x = 0;
    v->sprite_offset_y = 0;
    v->mirroring = (ctx->config.video.nametable_count >= 2U) ? MOJO8_MIRROR_HORIZONTAL
                                                             : MOJO8_MIRROR_SINGLE;
    v->sprite_mode = MOJO8_SPRITE_MODE_8X8;
    v->backdrop_color = 0U;
    v->bg_pattern_table = 0U;
    v->obj_pattern_table = 0U;
    memset(&v->mask, 0, sizeof(v->mask));
    v->mask.show_bg = enabled;
    v->mask.show_sprites = enabled;
    memset(&v->status, 0, sizeof(v->status));
}

/* ---- Queries ---- */

bool mojo8_video_is_enabled(const mojo8_context_t* ctx) {
    /* mojo8_config_validate() accepts a width of 0 only if video is disabled. */
    return ctx != NULL && ctx->config.video.width != 0U;
}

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

mojo8_status_t mojo8_video_get_nametable_size(
    const mojo8_context_t* ctx,
    uint16_t* out_tile_cols,
    uint16_t* out_tile_rows,
    uint16_t* out_block_cols,
    uint16_t* out_block_rows
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (out_tile_cols != NULL) {
        *out_tile_cols = l->tile_cols;
    }
    if (out_tile_rows != NULL) {
        *out_tile_rows = l->tile_rows;
    }
    if (out_block_cols != NULL) {
        *out_block_cols = l->block_cols;
    }
    if (out_block_rows != NULL) {
        *out_block_rows = l->block_rows;
    }
    return MOJO8_OK;
}

/* ---- Pattern tables ---- */

MOJO8_INTERNAL bool mojo8_all_below(const uint8_t* values, size_t count, uint16_t limit) {
    for (size_t i = 0; i < count; ++i) {
        if (values[i] >= limit) {
            return false;
        }
    }
    return true;
}

/* `table` and `tile` must already be in range. */
static uint8_t* mojo8_pattern_tile(const mojo8_context_t* ctx, uint32_t table, uint32_t tile) {
    const size_t tiles_per_table = ctx->config.video.tiles_per_pattern_table;
    const size_t index = ((size_t)table * tiles_per_table) + tile;
    return ctx->video.patterns + (index * ctx->video.layout.tile_pixels);
}

mojo8_status_t mojo8_video_set_pattern_tile(
    mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t tile_index,
    const uint8_t* pixels,
    size_t pixel_count
) {
    if (ctx == NULL || pixels == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (pixel_count != ctx->video.layout.tile_pixels) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (table_index >= cfg->pattern_table_count || tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (!mojo8_all_below(pixels, pixel_count, cfg->colors_per_palette)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(mojo8_pattern_tile(ctx, table_index, tile_index), pixels, pixel_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_write_pattern_tiles(
    mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t start_tile,
    const uint8_t* pixels,
    size_t tile_count
) {
    if (ctx == NULL || (pixels == NULL && tile_count > 0U)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (table_index >= cfg->pattern_table_count || start_tile > cfg->tiles_per_pattern_table ||
        tile_count > (size_t)cfg->tiles_per_pattern_table - start_tile) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (tile_count == 0U) {
        return MOJO8_OK;
    }
    /* Cannot overflow: this is at most the size of one pattern table. */
    const size_t total_pixels = tile_count * ctx->video.layout.tile_pixels;
    if (!mojo8_all_below(pixels, total_pixels, cfg->colors_per_palette)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(mojo8_pattern_tile(ctx, table_index, start_tile), pixels, total_pixels);
    return MOJO8_OK;
}

/* ---- Backdrop and palettes ---- */

mojo8_status_t mojo8_video_set_backdrop_color(mojo8_context_t* ctx, uint8_t color_index) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (color_index >= ctx->config.video.palette_size) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.backdrop_color = color_index;
    return MOJO8_OK;
}

/* The callers have checked `ctx` and `colors`. */
static mojo8_status_t mojo8_write_palette(
    const mojo8_video_config_t* cfg,
    uint8_t* palettes,
    uint8_t palette_count,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
) {
    if (color_count != cfg->colors_per_palette) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (palette_index >= palette_count ||
        !mojo8_all_below(colors, color_count, cfg->palette_size)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(palettes + ((size_t)palette_index * color_count), colors, color_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_bg_palette(
    mojo8_context_t* ctx,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
) {
    if (ctx == NULL || colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_write_palette(
        cfg, ctx->video.bg_palettes, cfg->bg_palette_count, palette_index, colors, color_count
    );
}

mojo8_status_t mojo8_video_set_obj_palette(
    mojo8_context_t* ctx,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
) {
    if (ctx == NULL || colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_write_palette(
        cfg, ctx->video.obj_palettes, cfg->obj_palette_count, palette_index, colors, color_count
    );
}

/* ---- Background plane ---- */

mojo8_status_t mojo8_video_set_bg_pattern_table(mojo8_context_t* ctx, uint8_t table_index) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (table_index >= ctx->config.video.pattern_table_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.bg_pattern_table = table_index;
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_mirroring_check(
    const mojo8_video_config_t* cfg,
    mojo8_mirroring_t mirroring
) {
    uint8_t required = 0U;
    switch (mirroring) {
    case MOJO8_MIRROR_HORIZONTAL:
    case MOJO8_MIRROR_VERTICAL:
        required = 2U;
        break;
    case MOJO8_MIRROR_SINGLE:
        required = 1U;
        break;
    case MOJO8_MIRROR_FOUR_SCREEN:
        required = 4U;
        break;
    default:
        return MOJO8_ERR_INVALID_ARG;
    }
    return cfg->nametable_count < required ? MOJO8_ERR_OUT_OF_RANGE : MOJO8_OK;
}

mojo8_status_t mojo8_video_set_mirroring(mojo8_context_t* ctx, mojo8_mirroring_t mirroring) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_status_t status = mojo8_mirroring_check(&ctx->config.video, mirroring);
    if (status != MOJO8_OK) {
        return status;
    }
    ctx->video.mirroring = mirroring;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_bg_scroll(
    mojo8_context_t* ctx,
    uint32_t scroll_x,
    uint32_t scroll_y
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    ctx->video.bg_scroll_x = scroll_x;
    ctx->video.bg_scroll_y = scroll_y;
    return MOJO8_OK;
}

static uint16_t* mojo8_nametable_tiles(const mojo8_context_t* ctx, uint8_t nametable_index) {
    return ctx->video.tiles + ((size_t)nametable_index * ctx->video.layout.nametable_tiles);
}

static uint8_t* mojo8_nametable_blocks(const mojo8_context_t* ctx, uint8_t nametable_index) {
    return ctx->video.blocks + ((size_t)nametable_index * ctx->video.layout.nametable_blocks);
}

mojo8_status_t mojo8_video_set_nametable_tile(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t tile_x,
    uint16_t tile_y,
    uint16_t tile_index
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= cfg->nametable_count || tile_x >= l->tile_cols ||
        tile_y >= l->tile_rows || tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    uint16_t* tiles = mojo8_nametable_tiles(ctx, nametable_index);
    tiles[((size_t)tile_y * l->tile_cols) + tile_x] = tile_index;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_nametable_block(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t block_x,
    uint16_t block_y,
    uint8_t palette_index
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= cfg->nametable_count || block_x >= l->block_cols ||
        block_y >= l->block_rows || palette_index >= cfg->bg_palette_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    uint8_t* blocks = mojo8_nametable_blocks(ctx, nametable_index);
    blocks[((size_t)block_y * l->block_cols) + block_x] = palette_index;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_write_nametable_tiles(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    const uint16_t* tiles,
    size_t tile_count
) {
    if (ctx == NULL || tiles == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (tile_count != ctx->video.layout.nametable_tiles) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (nametable_index >= cfg->nametable_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    for (size_t i = 0; i < tile_count; ++i) {
        if (tiles[i] >= cfg->tiles_per_pattern_table) {
            return MOJO8_ERR_OUT_OF_RANGE;
        }
    }
    memcpy(mojo8_nametable_tiles(ctx, nametable_index), tiles, tile_count * sizeof(*tiles));
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_write_nametable_blocks(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    const uint8_t* blocks,
    size_t block_count
) {
    if (ctx == NULL || blocks == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (block_count != ctx->video.layout.nametable_blocks) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (nametable_index >= cfg->nametable_count ||
        !mojo8_all_below(blocks, block_count, cfg->bg_palette_count)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(mojo8_nametable_blocks(ctx, nametable_index), blocks, block_count);
    return MOJO8_OK;
}

/* ---- Sprite plane ---- */

mojo8_status_t mojo8_video_set_obj_pattern_table(mojo8_context_t* ctx, uint8_t table_index) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (table_index >= ctx->config.video.pattern_table_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.obj_pattern_table = table_index;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_sprite_mode(mojo8_context_t* ctx, mojo8_sprite_mode_t mode) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (mode != MOJO8_SPRITE_MODE_8X8 && mode != MOJO8_SPRITE_MODE_8X16) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->video.sprite_mode = mode;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_sprite_offset(
    mojo8_context_t* ctx,
    int32_t offset_x,
    int32_t offset_y
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    ctx->video.sprite_offset_x = offset_x;
    ctx->video.sprite_offset_y = offset_y;
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_sprite_check(
    const mojo8_video_config_t* cfg,
    const mojo8_sprite_t* sprite
) {
    if ((sprite->flags & ~MOJO8_SPRITE_FLAGS_ALL) != 0) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (sprite->palette >= cfg->obj_palette_count ||
        sprite->tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_sprite(
    mojo8_context_t* ctx,
    uint16_t sprite_index,
    const mojo8_sprite_t* sprite
) {
    if (ctx == NULL || sprite == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_status_t status = mojo8_sprite_check(&ctx->config.video, sprite);
    if (status != MOJO8_OK) {
        return status;
    }
    if (sprite_index >= ctx->config.video.max_sprites) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.sprites[sprite_index] = *sprite;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_clear_sprites(mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    mojo8_hide_sprites(ctx);
    return MOJO8_OK;
}

/* ---- Mask and status ---- */

mojo8_status_t mojo8_video_set_mask(mojo8_context_t* ctx, const mojo8_video_mask_t* mask) {
    if (ctx == NULL || mask == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    ctx->video.mask = *mask;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_mask(const mojo8_context_t* ctx, mojo8_video_mask_t* out_mask) {
    if (ctx == NULL || out_mask == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    *out_mask = ctx->video.mask;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_status(
    const mojo8_context_t* ctx,
    mojo8_video_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    *out_status = ctx->video.status;
    return MOJO8_OK;
}

/* ---- Inspection ---- */

mojo8_status_t mojo8_video_get_registers(
    const mojo8_context_t* ctx,
    mojo8_video_registers_t* out_regs
) {
    if (ctx == NULL || out_regs == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_state_t* v = &ctx->video;
    memset(out_regs, 0, sizeof(*out_regs)); /* Also clears the padding. */
    out_regs->bg_scroll_x = v->bg_scroll_x;
    out_regs->bg_scroll_y = v->bg_scroll_y;
    out_regs->sprite_offset_x = v->sprite_offset_x;
    out_regs->sprite_offset_y = v->sprite_offset_y;
    out_regs->mirroring = v->mirroring;
    out_regs->sprite_mode = v->sprite_mode;
    out_regs->backdrop_color = v->backdrop_color;
    out_regs->bg_pattern_table = v->bg_pattern_table;
    out_regs->obj_pattern_table = v->obj_pattern_table;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_pattern_tile(
    const mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t tile_index,
    uint8_t* out_pixels,
    size_t pixel_count
) {
    if (ctx == NULL || out_pixels == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (pixel_count != ctx->video.layout.tile_pixels) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (table_index >= cfg->pattern_table_count || tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(out_pixels, mojo8_pattern_tile(ctx, table_index, tile_index), pixel_count);
    return MOJO8_OK;
}

/*
 * The callers have checked `ctx` and `out_colors`. `palettes` may be NULL only when `palette_count`
 * is 0.
 */
static mojo8_status_t mojo8_copy_palette(
    const mojo8_video_config_t* cfg,
    const uint8_t* palettes,
    uint8_t palette_count,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
) {
    if (color_count != cfg->colors_per_palette) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (palette_index >= palette_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(out_colors, palettes + ((size_t)palette_index * color_count), color_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_bg_palette(
    const mojo8_context_t* ctx,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
) {
    if (ctx == NULL || out_colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_copy_palette(
        cfg, ctx->video.bg_palettes, cfg->bg_palette_count, palette_index, out_colors, color_count
    );
}

mojo8_status_t mojo8_video_get_obj_palette(
    const mojo8_context_t* ctx,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
) {
    if (ctx == NULL || out_colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_copy_palette(
        cfg, ctx->video.obj_palettes, cfg->obj_palette_count, palette_index, out_colors, color_count
    );
}

mojo8_status_t mojo8_video_get_nametable_tile(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t tile_x,
    uint16_t tile_y,
    uint16_t* out_tile_index
) {
    if (ctx == NULL || out_tile_index == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= ctx->config.video.nametable_count || tile_x >= l->tile_cols ||
        tile_y >= l->tile_rows) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const uint16_t* tiles = mojo8_nametable_tiles(ctx, nametable_index);
    *out_tile_index = tiles[((size_t)tile_y * l->tile_cols) + tile_x];
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_nametable_block(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t block_x,
    uint16_t block_y,
    uint8_t* out_palette_index
) {
    if (ctx == NULL || out_palette_index == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= ctx->config.video.nametable_count || block_x >= l->block_cols ||
        block_y >= l->block_rows) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const uint8_t* blocks = mojo8_nametable_blocks(ctx, nametable_index);
    *out_palette_index = blocks[((size_t)block_y * l->block_cols) + block_x];
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_read_nametable_tiles(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t* out_tiles,
    size_t tile_count
) {
    if (ctx == NULL || out_tiles == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (tile_count != ctx->video.layout.nametable_tiles) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (nametable_index >= ctx->config.video.nametable_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(
        out_tiles, mojo8_nametable_tiles(ctx, nametable_index), tile_count * sizeof(*out_tiles)
    );
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_read_nametable_blocks(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint8_t* out_blocks,
    size_t block_count
) {
    if (ctx == NULL || out_blocks == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (block_count != ctx->video.layout.nametable_blocks) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (nametable_index >= ctx->config.video.nametable_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(out_blocks, mojo8_nametable_blocks(ctx, nametable_index), block_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_sprite(
    const mojo8_context_t* ctx,
    uint16_t sprite_index,
    mojo8_sprite_t* out_sprite
) {
    if (ctx == NULL || out_sprite == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (sprite_index >= ctx->config.video.max_sprites) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    *out_sprite = ctx->video.sprites[sprite_index];
    return MOJO8_OK;
}

/* ---- Rendering ---- */

/* One plane's pixels for the current scanline. */
typedef struct mojo8_line {
    uint8_t color[MOJO8_MAX_SCREEN_DIMENSION]; /* Master palette index; valid where opaque. */
    bool opaque[MOJO8_MAX_SCREEN_DIMENSION];
} mojo8_line_t;

typedef struct mojo8_sprite_line {
    mojo8_line_t pixels;
    bool behind_bg[MOJO8_MAX_SCREEN_DIMENSION]; /* Valid where opaque. */
    bool sprite_0[MOJO8_MAX_SCREEN_DIMENSION];  /* Valid where opaque. */
} mojo8_sprite_line_t;

static void mojo8_render_bg_line(const mojo8_context_t* ctx, uint16_t y, mojo8_line_t* line) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_state_t* v = &ctx->video;
    const uint16_t width = cfg->width;

    memset(line->opaque, 0, width * sizeof(line->opaque[0]));
    if (!v->mask.show_bg) {
        return;
    }

    const uint32_t world_w = 2U * (uint32_t)width;
    const uint32_t world_h = 2U * (uint32_t)cfg->height;
    /* 64-bit sums keep scroll values near UINT32_MAX from wrapping before the modulo. */
    const uint32_t world_y = (uint32_t)(((uint64_t)v->bg_scroll_y + y) % world_h);
    const uint32_t local_y = world_y % cfg->height;
    const uint32_t row_quadrant = (world_y / cfg->height) * 2U;
    const size_t tile_row = (size_t)(local_y / cfg->tile_height) * v->layout.tile_cols;
    const size_t block_row = (size_t)(local_y / cfg->attribute_cell_height) * v->layout.block_cols;
    const size_t fine_row = (size_t)(local_y % cfg->tile_height) * cfg->tile_width;

    for (uint16_t x = v->mask.clip_bg_left ? cfg->tile_width : 0U; x < width; ++x) {
        const uint32_t world_x = (uint32_t)(((uint64_t)v->bg_scroll_x + x) % world_w);
        const uint32_t local_x = world_x % width;
        const uint8_t nametable =
            mojo8_mirroring_map[v->mirroring][row_quadrant + (world_x / width)];

        const uint16_t tile =
            mojo8_nametable_tiles(ctx, nametable)[tile_row + (local_x / cfg->tile_width)];
        const uint8_t pixel = mojo8_pattern_tile(
            ctx, v->bg_pattern_table, tile
        )[fine_row + (local_x % cfg->tile_width)];
        if (pixel != 0U) {
            const uint8_t palette = mojo8_nametable_blocks(
                ctx, nametable
            )[block_row + (local_x / cfg->attribute_cell_width)];
            line->color[x] = v->bg_palettes[((size_t)palette * cfg->colors_per_palette) + pixel];
            line->opaque[x] = true;
        }
    }
}

/*
 * Draws row `row` (0 = top of the sprite as displayed) of OAM entry `index`. Pixels already
 * covered by an earlier sprite are kept, so lower OAM indices win.
 */
static void mojo8_render_sprite_row(
    const mojo8_context_t* ctx,
    uint16_t index,
    uint32_t row,
    mojo8_sprite_line_t* line
) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_state_t* v = &ctx->video;
    const mojo8_sprite_t* sp = &v->sprites[index];
    const uint32_t tile_w = cfg->tile_width;
    const uint32_t tile_h = cfg->tile_height;
    const bool tall = v->sprite_mode == MOJO8_SPRITE_MODE_8X16;

    if ((sp->flags & MOJO8_SPRITE_FLAG_FLIP_V) != 0U) {
        row = (tall ? 2U * tile_h : tile_h) - 1U - row;
    }

    uint32_t table = v->obj_pattern_table;
    uint32_t tile = sp->tile_index;
    if (tall) {
        table = (cfg->pattern_table_count > 1U) ? (tile & 1U) : 0U;
        tile = (tile & ~(uint32_t)1U) + (row / tile_h);
        row %= tile_h;
        if (tile >= cfg->tiles_per_pattern_table) {
            return; /* Bottom half past the end of an odd-sized table is transparent. */
        }
    }

    const uint8_t* pattern = mojo8_pattern_tile(ctx, table, tile) + ((size_t)row * tile_w);
    const uint8_t* palette = v->obj_palettes + ((size_t)sp->palette * cfg->colors_per_palette);
    const bool flip_h = (sp->flags & MOJO8_SPRITE_FLAG_FLIP_H) != 0U;
    const int64_t left = (int64_t)sp->x + (int64_t)v->sprite_offset_x;
    const int64_t min_x = v->mask.clip_sprites_left ? (int64_t)tile_w : 0;

    for (uint32_t i = 0; i < tile_w; ++i) {
        const int64_t screen_x = left + (int64_t)i;
        if (screen_x < min_x || screen_x >= (int64_t)cfg->width) {
            continue;
        }
        const size_t x = (size_t)screen_x;
        const uint8_t pixel = pattern[flip_h ? (tile_w - 1U - i) : i];
        if (pixel == 0U || line->pixels.opaque[x]) {
            continue;
        }
        line->pixels.color[x] = palette[pixel];
        line->pixels.opaque[x] = true;
        line->behind_bg[x] = (sp->flags & MOJO8_SPRITE_FLAG_BEHIND_BG) != 0U;
        line->sprite_0[x] = index == 0U;
    }
}

/* Evaluates OAM for scanline `y` and draws the selected sprites. Overflow ignores the mask. */
static void mojo8_render_sprite_line(mojo8_context_t* ctx, uint16_t y, mojo8_sprite_line_t* line) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    mojo8_video_state_t* v = &ctx->video;
    const int64_t sprite_h = (v->sprite_mode == MOJO8_SPRITE_MODE_8X16)
                                 ? 2 * (int64_t)cfg->tile_height
                                 : (int64_t)cfg->tile_height;

    memset(line->pixels.opaque, 0, cfg->width * sizeof(line->pixels.opaque[0]));

    uint32_t selected = 0U;
    for (uint16_t i = 0; i < cfg->max_sprites; ++i) {
        const int64_t row =
            (int64_t)y - ((int64_t)v->sprites[i].y + (int64_t)v->sprite_offset_y);
        if (row < 0 || row >= sprite_h) {
            continue;
        }
        if (selected == cfg->max_sprites_per_scanline) {
            v->status.sprite_overflow = true;
            break;
        }
        ++selected;
        if (v->mask.show_sprites) {
            mojo8_render_sprite_row(ctx, i, (uint32_t)row, line);
        }
    }
}

/*
 * Combines both planes into `out`. Returns true and sets `*out_hit_x` if sprite 0 hits for the
 * first time this frame. Hidden and clipped pixels are already transparent in both planes, which
 * covers the mask conditions of the sprite 0 hit test.
 */
static bool mojo8_compose_line(
    mojo8_context_t* ctx,
    const mojo8_line_t* bg,
    const mojo8_sprite_line_t* sp,
    uint8_t* out,
    uint16_t* out_hit_x
) {
    const uint16_t width = ctx->config.video.width;
    const uint8_t backdrop = ctx->video.backdrop_color;
    bool hit = false;

    for (uint16_t x = 0; x < width; ++x) {
        const bool bg_opaque = bg->opaque[x];
        const bool sp_opaque = sp->pixels.opaque[x];
        uint8_t color = backdrop;
        if (sp_opaque && !(bg_opaque && sp->behind_bg[x])) {
            color = sp->pixels.color[x];
        } else if (bg_opaque) {
            color = bg->color[x];
        }
        out[x] = color;

        if (bg_opaque && sp_opaque && sp->sprite_0[x] && !ctx->video.status.sprite_0_hit &&
            (uint32_t)x + 1U < width) {
            ctx->video.status.sprite_0_hit = true;
            *out_hit_x = x;
            hit = true;
        }
    }
    return hit;
}

mojo8_status_t mojo8_video_render(
    mojo8_context_t* ctx,
    uint8_t* out_indices,
    size_t out_stride_bytes
) {
    if (ctx == NULL || out_indices == NULL || ctx->video.rendering) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (out_stride_bytes < (size_t)cfg->width) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    ctx->video.rendering = true;
    memset(&ctx->video.status, 0, sizeof(ctx->video.status));

    mojo8_line_t bg_line;
    mojo8_sprite_line_t sprite_line;
    for (uint16_t y = 0; y < cfg->height; ++y) {
        if (cfg->on_scanline != NULL) {
            cfg->on_scanline(ctx, y, cfg->callback_user_data);
        }

        mojo8_render_sprite_line(ctx, y, &sprite_line);
        mojo8_render_bg_line(ctx, y, &bg_line);

        uint16_t hit_x = 0U;
        uint8_t* out = out_indices + ((size_t)y * out_stride_bytes);
        const bool hit = mojo8_compose_line(ctx, &bg_line, &sprite_line, out, &hit_x);
        if (hit && cfg->on_sprite0_hit != NULL) {
            cfg->on_sprite0_hit(ctx, hit_x, y, cfg->callback_user_data);
        }
    }

    ctx->video.rendering = false;
    return MOJO8_OK;
}

/* ======== src/mojo8_audio.c ======== */

/* Shorter pulse periods are muted; shorter triangle periods halt the sequencer. */
#define MOJO8_PULSE_MIN_AUDIBLE_PERIOD 8U
#define MOJO8_TRIANGLE_MIN_RUNNING_PERIOD 2U

/* The first step of the triangle's rising half, so that a reset channel outputs 0. */
#define MOJO8_TRIANGLE_RESET_STEP 16U

#define MOJO8_FRAME_SEQ_HZ 240U

/* Fixed-point format: 1.0 in the NES mixer curve. */
#define MOJO8_CURVE_SHIFT 20U

#define MOJO8_PI_Q28 UINT64_C(843314857)
#define MOJO8_HIGH_PASS_HZ 90U
#define MOJO8_LOW_PASS_HZ 14000U

static const uint8_t mojo8_duty_table[4][8] = {
    {0U, 1U, 0U, 0U, 0U, 0U, 0U, 0U}, /* MOJO8_DUTY_12_5 */
    {0U, 1U, 1U, 0U, 0U, 0U, 0U, 0U}, /* MOJO8_DUTY_25 */
    {0U, 1U, 1U, 1U, 1U, 0U, 0U, 0U}, /* MOJO8_DUTY_50 */
    {1U, 0U, 0U, 1U, 1U, 1U, 1U, 1U}, /* MOJO8_DUTY_75 */
};

static const uint8_t mojo8_triangle_table[32] = {
    15U, 14U, 13U, 12U, 11U, 10U, 9U, 8U, 7U, 6U, 5U,  4U,  3U,  2U,  1U,  0U,
    0U,  1U,  2U,  3U,  4U,  5U,  6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U,
};

/*
 * Channel levels summed over the APU cycles of one PCM frame. Dividing by the cycle count gives
 * the average level (a box filter); the mixers do that inside their own divisions.
 */
typedef struct mojo8_bus {
    uint64_t pulse;
    uint64_t triangle;
    uint64_t noise;
    uint64_t dmc;
} mojo8_bus_t;

/* ---- Mixers ---- */

/*
 * NES mixer curve scaled by 2^20:
 *
 *   pulse = 95.88 / (8128 / p + 100)
 *   tnd   = 159.79 / (1 / (t / 8227 + n / 12241 + d / 22638) + 100)
 *
 * p, t, n, and d are `bus` sums divided by `cycles`. With 255 channels of each type and 6250
 * cycles per frame (the maximum), no intermediate value exceeds 64 bits.
 */
static uint64_t mojo8_nes_curve(const mojo8_bus_t* bus, uint32_t cycles) {
    const uint64_t n = cycles;

    const uint64_t pulse =
        ((9588U * bus->pulse) << MOJO8_CURVE_SHIFT) / (100U * (8128U * n + 100U * bus->pulse));

    /* The inner sum of the tnd formula, scaled by 2^28. */
    const uint64_t x = (bus->triangle << 28U) / (8227U * n) + (bus->noise << 28U) / (12241U * n) +
                       (bus->dmc << 28U) / (22638U * n);
    const uint64_t tnd =
        ((15979U * x) << MOJO8_CURVE_SHIFT) / ((UINT64_C(100) << 28U) + 10000U * x);

    return pulse + tnd;
}

/* Returns the mixed bus level in 0..MOJO8_MAX_OUTPUT. */
static uint32_t mojo8_mix(const mojo8_context_t* ctx, const mojo8_bus_t* bus, uint32_t cycles) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    uint64_t level;
    uint64_t full_scale;

    if (cfg->mixer == MOJO8_AUDIO_MIXER_NES_NONLINEAR) {
        level = mojo8_nes_curve(bus, cycles);
        full_scale = ctx->audio.nes_full_scale;
    } else {
        const uint32_t channels = (uint32_t)cfg->pulse_channels + cfg->triangle_channels +
                                  cfg->noise_channels + cfg->dmc_channels;
        if (channels == 0U) {
            return 0U;
        }
        level = MOJO8_AUDIO_MAX_DMC_LEVEL * (bus->pulse + bus->triangle + bus->noise) +
                MOJO8_MAX_VOLUME * bus->dmc;
        full_scale = (uint64_t)MOJO8_MAX_VOLUME * MOJO8_AUDIO_MAX_DMC_LEVEL * cycles * channels;
    }
    return (uint32_t)((level * MOJO8_MAX_OUTPUT + full_scale / 2U) / full_scale);
}

/* ---- Output filter ---- */

/*
 * tan(pi * cutoff / sample_rate) scaled by 2^28, using the continued fraction
 * tan(x) = x / (1 - x^2 / (3 - x^2 / (5 - x^2 / 7))). `cutoff` must be at most 45% of the sample
 * rate, where the error is about 0.2%.
 */
static uint64_t mojo8_prewarp(uint32_t cutoff, uint32_t sample_rate) {
    const uint64_t one = UINT64_C(1) << MOJO8_COEFF_SHIFT;
    const uint64_t x = MOJO8_PI_Q28 * cutoff / sample_rate;
    const uint64_t x2_scaled = x * x; /* x^2 in 2^56, ready to be divided by a 2^28 value. */
    uint64_t d = 7U * one;
    d = 5U * one - x2_scaled / d;
    d = 3U * one - x2_scaled / d;
    d = one - x2_scaled / d;
    return (x << MOJO8_COEFF_SHIFT) / d;
}

/* First-order Butterworth sections from the bilinear transform. */
static void mojo8_filter_init(mojo8_audio_state_t* a, uint32_t sample_rate) {
    const int64_t one = INT64_C(1) << MOJO8_COEFF_SHIFT;

    const int64_t hp = (int64_t)mojo8_prewarp(MOJO8_HIGH_PASS_HZ, sample_rate);
    a->high_pass.gain = one * one / (one + hp);
    a->high_pass.pole = (one - hp) * one / (one + hp);

    uint32_t cutoff = sample_rate / 20U * 9U;
    if (cutoff > MOJO8_LOW_PASS_HZ) {
        cutoff = MOJO8_LOW_PASS_HZ;
    }
    const int64_t lp = (int64_t)mojo8_prewarp(cutoff, sample_rate);
    a->low_pass.gain = lp * one / (one + lp);
    a->low_pass.pole = (one - lp) * one / (one + lp);
}

static int16_t mojo8_filter_run(
    const mojo8_audio_state_t* a,
    mojo8_filter_state_t* f,
    uint32_t input
) {
    /* `/` truncates toward zero, so with a constant input the history decays to exactly 0. */
    const int64_t one = INT64_C(1) << MOJO8_COEFF_SHIFT;

    const int64_t x = (int64_t)input * MOJO8_FILTER_SCALE;
    const int64_t hp =
        (a->high_pass.gain * (x - f->hp_in) + a->high_pass.pole * f->hp_out) / one;
    f->hp_in = x;
    f->hp_out = hp;

    const int64_t lp = (a->low_pass.gain * (hp + f->lp_in) + a->low_pass.pole * f->lp_out) / one;
    f->lp_in = hp;
    f->lp_out = lp;

    const int64_t half = MOJO8_FILTER_SCALE / 2;
    const int64_t out = (lp + (lp < 0 ? -half : half)) / MOJO8_FILTER_SCALE;
    if (out > INT16_MAX) {
        return INT16_MAX;
    }
    if (out < INT16_MIN) {
        return INT16_MIN;
    }
    return (int16_t)out;
}

/* ---- Lifetime ---- */

MOJO8_INTERNAL bool mojo8_audio_compute_layout(
    const mojo8_audio_config_t* config,
    mojo8_audio_layout_t* out_layout
) {
    mojo8_audio_layout_t l;
    size_t total = 0U;
    bool ok = true;

    l.pulse_size = config->pulse_channels;
    ok = ok && mojo8_size_mul(&l.pulse_size, sizeof(mojo8_pulse_channel_t));
    ok = ok && mojo8_size_add(&total, l.pulse_size);
    l.triangle_size = config->triangle_channels;
    ok = ok && mojo8_size_mul(&l.triangle_size, sizeof(mojo8_triangle_channel_t));
    ok = ok && mojo8_size_add(&total, l.triangle_size);
    l.noise_size = config->noise_channels;
    ok = ok && mojo8_size_mul(&l.noise_size, sizeof(mojo8_noise_channel_t));
    ok = ok && mojo8_size_add(&total, l.noise_size);
    l.dmc_size = config->dmc_channels;
    ok = ok && mojo8_size_mul(&l.dmc_size, sizeof(mojo8_dmc_channel_t));
    ok = ok && mojo8_size_add(&total, l.dmc_size);
    l.dmc_memory_size = config->dmc_memory_bytes;
    ok = ok && mojo8_size_add(&total, l.dmc_memory_size);

    if (ok) {
        *out_layout = l;
    }
    return ok;
}

MOJO8_INTERNAL mojo8_status_t mojo8_audio_alloc_state(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    if (!mojo8_audio_compute_layout(cfg, &a->layout)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    const mojo8_allocator_t* al = &ctx->allocator;
    bool ok = true;
    a->pulse = (mojo8_pulse_channel_t*)mojo8_buffer_alloc(al, a->layout.pulse_size, &ok);
    a->triangle = (mojo8_triangle_channel_t*)mojo8_buffer_alloc(al, a->layout.triangle_size, &ok);
    a->noise = (mojo8_noise_channel_t*)mojo8_buffer_alloc(al, a->layout.noise_size, &ok);
    a->dmc = (mojo8_dmc_channel_t*)mojo8_buffer_alloc(al, a->layout.dmc_size, &ok);
    a->dmc_memory = (uint8_t*)mojo8_buffer_alloc(al, a->layout.dmc_memory_size, &ok);
    if (!ok) {
        mojo8_audio_free_state(ctx);
        return MOJO8_ERR_OUT_OF_MEMORY;
    }

    /* Extra channels can push the curve past 1.0; scale it down only then. */
    mojo8_bus_t loudest;
    loudest.pulse = (uint64_t)MOJO8_MAX_VOLUME * cfg->pulse_channels;
    loudest.triangle = (uint64_t)MOJO8_MAX_VOLUME * cfg->triangle_channels;
    loudest.noise = (uint64_t)MOJO8_MAX_VOLUME * cfg->noise_channels;
    loudest.dmc = (uint64_t)MOJO8_AUDIO_MAX_DMC_LEVEL * cfg->dmc_channels;
    const uint64_t unity = UINT64_C(1) << MOJO8_CURVE_SHIFT;
    const uint64_t peak = mojo8_nes_curve(&loudest, 1U);
    a->nes_full_scale = peak > unity ? peak : unity;

    mojo8_filter_init(a, cfg->sample_rate);
    return MOJO8_OK;
}

MOJO8_INTERNAL void mojo8_audio_free_state(mojo8_context_t* ctx) {
    mojo8_audio_state_t* a = &ctx->audio;
    const mojo8_allocator_t* al = &ctx->allocator;
    mojo8_buffer_free(al, a->dmc_memory);
    mojo8_buffer_free(al, a->dmc);
    mojo8_buffer_free(al, a->noise);
    mojo8_buffer_free(al, a->triangle);
    mojo8_buffer_free(al, a->pulse);
    a->dmc_memory = NULL;
    a->dmc = NULL;
    a->noise = NULL;
    a->triangle = NULL;
    a->pulse = NULL;
}

MOJO8_INTERNAL void mojo8_audio_reset_state(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        memset(&a->pulse[i], 0, sizeof(a->pulse[i]));
        a->pulse[i].params.pan = MOJO8_PAN_CENTER;
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        memset(&a->triangle[i], 0, sizeof(a->triangle[i]));
        a->triangle[i].params.pan = MOJO8_PAN_CENTER;
        a->triangle[i].step = MOJO8_TRIANGLE_RESET_STEP;
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        memset(&a->noise[i], 0, sizeof(a->noise[i]));
        a->noise[i].params.pan = MOJO8_PAN_CENTER;
        a->noise[i].lfsr = 1U;
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        memset(&a->dmc[i], 0, sizeof(a->dmc[i]));
        a->dmc[i].pan = MOJO8_PAN_CENTER;
    }
    if (a->dmc_memory != NULL) {
        memset(a->dmc_memory, 0, a->layout.dmc_memory_size);
    }

    a->cycle_accum = 0U;
    a->frame_accum = 0U;
    a->frame_step = 0U;
    memset(a->filter, 0, sizeof(a->filter));
    a->muted = false;
}

/* ---- Frequency helpers ---- */

/* Rounds num / den to the nearest integer and clamps it. A `den` of 0 returns `max`. */
static uint16_t mojo8_divide_period(uint64_t num, uint64_t den, uint16_t min, uint16_t max) {
    if (den == 0U) {
        return max;
    }
    const uint64_t period = (num + den / 2U) / den;
    if (period < min) {
        return min;
    }
    return period > max ? max : (uint16_t)period;
}

/* Period register for a waveform of `steps` clocks: clock / (steps * frequency) - 1. */
static uint16_t mojo8_tone_period(uint32_t clock_hz, uint32_t freq_mhz, uint32_t steps) {
    const uint64_t clock_mhz = (uint64_t)clock_hz * 1000U;
    const uint16_t max = MOJO8_AUDIO_MAX_TIMER_11BIT + 1U;
    return (uint16_t)(mojo8_divide_period(clock_mhz, (uint64_t)freq_mhz * steps, 1U, max) - 1U);
}

uint16_t mojo8_audio_mhz_to_pulse_period(uint32_t clock_hz, uint32_t freq_mhz) {
    return mojo8_tone_period(clock_hz, freq_mhz, 16U);
}

uint16_t mojo8_audio_mhz_to_triangle_period(uint32_t clock_hz, uint32_t freq_mhz) {
    return mojo8_tone_period(clock_hz, freq_mhz, 32U);
}

uint16_t mojo8_audio_hz_to_noise_period(uint32_t clock_hz, uint32_t rate_hz) {
    return mojo8_divide_period(clock_hz, rate_hz, 1U, UINT16_MAX);
}

uint16_t mojo8_audio_hz_to_dmc_period(uint32_t clock_hz, uint32_t rate_hz) {
    return mojo8_divide_period(clock_hz, rate_hz, 1U, UINT16_MAX);
}

/* ---- Channel registers ---- */

MOJO8_INTERNAL bool mojo8_pan_is_valid(mojo8_audio_pan_t pan) {
    return pan == MOJO8_PAN_CENTER || pan == MOJO8_PAN_LEFT || pan == MOJO8_PAN_RIGHT ||
           pan == MOJO8_PAN_OFF;
}

MOJO8_INTERNAL mojo8_status_t mojo8_pulse_params_check(const mojo8_pulse_params_t* params) {
    if ((params->duty != MOJO8_DUTY_12_5 && params->duty != MOJO8_DUTY_25 &&
         params->duty != MOJO8_DUTY_50 && params->duty != MOJO8_DUTY_75) ||
        !mojo8_pan_is_valid(params->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (params->timer_period > MOJO8_AUDIO_MAX_TIMER_11BIT ||
        params->envelope.volume_or_period > MOJO8_MAX_VOLUME || params->sweep.period > 7U ||
        params->sweep.shift > 7U) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_triangle_params_check(const mojo8_triangle_params_t* params) {
    if (!mojo8_pan_is_valid(params->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (params->timer_period > MOJO8_AUDIO_MAX_TIMER_11BIT ||
        params->linear_reload > MOJO8_MAX_LINEAR_RELOAD) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_noise_params_check(const mojo8_noise_params_t* params) {
    if ((params->mode != MOJO8_NOISE_LONG && params->mode != MOJO8_NOISE_SHORT) ||
        !mojo8_pan_is_valid(params->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (params->timer_period == 0U || params->envelope.volume_or_period > MOJO8_MAX_VOLUME) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_dmc_play_check(
    const mojo8_dmc_play_t* play,
    size_t memory_size
) {
    if (!mojo8_pan_is_valid(play->pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (play->timer_period == 0U || play->sample_length == 0U ||
        play->sample_offset > memory_size ||
        play->sample_length > memory_size - play->sample_offset) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

/* Disabling a channel clears its length counter, as writing $4015 does. */
static void mojo8_write_length(uint8_t* length, bool enabled, bool reload, uint8_t value) {
    if (!enabled) {
        *length = 0U;
    } else if (reload) {
        *length = value;
    }
}

mojo8_status_t mojo8_audio_set_pulse(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_pulse_params_t* params
) {
    if (ctx == NULL || params == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.pulse_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_pulse_params_check(params);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_pulse_channel_t* c = &ctx->audio.pulse[ch];
    c->params = *params;
    c->envelope.start = c->envelope.start || params->envelope.restart;
    c->sweep_reload = c->sweep_reload || params->sweep.reload;
    mojo8_write_length(
        &c->length, params->enabled, params->reload_length, params->length_counter
    );
    if (params->reset_phase) {
        c->step = 0U;
    }
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_set_triangle(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_triangle_params_t* params
) {
    if (ctx == NULL || params == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.triangle_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_triangle_params_check(params);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_triangle_channel_t* c = &ctx->audio.triangle[ch];
    c->params = *params;
    c->linear_reload_flag = c->linear_reload_flag || params->reload_linear;
    mojo8_write_length(
        &c->length, params->enabled, params->reload_length, params->length_counter
    );
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_set_noise(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_noise_params_t* params
) {
    if (ctx == NULL || params == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.noise_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_noise_params_check(params);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_noise_channel_t* c = &ctx->audio.noise[ch];
    c->params = *params;
    c->envelope.start = c->envelope.start || params->envelope.restart;
    mojo8_write_length(
        &c->length, params->enabled, params->reload_length, params->length_counter
    );
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_write_memory(
    mojo8_context_t* ctx,
    size_t offset,
    const uint8_t* data,
    size_t size
) {
    if (ctx == NULL || (data == NULL && size > 0U)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const size_t capacity = ctx->audio.layout.dmc_memory_size;
    if (offset > capacity || size > capacity - offset) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (size > 0U) {
        memcpy(ctx->audio.dmc_memory + offset, data, size);
    }
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_set_level(mojo8_context_t* ctx, uint8_t ch, uint8_t level_7bit) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels || level_7bit > MOJO8_AUDIO_MAX_DMC_LEVEL) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->audio.dmc[ch].level = level_7bit;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_set_pan(mojo8_context_t* ctx, uint8_t ch, mojo8_audio_pan_t pan) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (!mojo8_pan_is_valid(pan)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->audio.dmc[ch].pan = pan;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_start(
    mojo8_context_t* ctx,
    uint8_t ch,
    const mojo8_dmc_play_t* play
) {
    if (ctx == NULL || play == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_status_t status = mojo8_dmc_play_check(play, ctx->audio.layout.dmc_memory_size);
    if (status != MOJO8_OK) {
        return status;
    }

    mojo8_dmc_channel_t* c = &ctx->audio.dmc[ch];
    c->play = *play;
    c->pan = play->pan;
    c->timer = 0U;
    c->position = 0U;
    c->bit = 0U;
    c->active = true;
    c->finish_pending = false;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_dmc_stop(mojo8_context_t* ctx, uint8_t ch) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->audio.dmc[ch].active = false;
    ctx->audio.dmc[ch].finish_pending = false;
    return MOJO8_OK;
}

bool mojo8_audio_dmc_is_active(const mojo8_context_t* ctx, uint8_t ch) {
    if (ctx == NULL || ch >= ctx->config.audio.dmc_channels) {
        return false;
    }
    return ctx->audio.dmc[ch].active;
}

mojo8_status_t mojo8_audio_set_muted(mojo8_context_t* ctx, bool muted) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->audio.muted = muted;
    return MOJO8_OK;
}

bool mojo8_audio_is_muted(const mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return true;
    }
    return ctx->audio.muted;
}

/* ---- Frame sequencer units ---- */

static void mojo8_envelope_clock(mojo8_envelope_state_t* e, const mojo8_audio_envelope_t* params) {
    if (e->start) {
        e->start = false;
        e->decay = MOJO8_MAX_VOLUME;
        e->divider = params->volume_or_period;
    } else if (e->divider > 0U) {
        --e->divider;
    } else {
        e->divider = params->volume_or_period;
        if (e->decay > 0U) {
            --e->decay;
        } else if (params->loop) {
            e->decay = MOJO8_MAX_VOLUME;
        }
    }
}

static void mojo8_length_clock(uint8_t* length, bool enabled, bool halt) {
    if (enabled && !halt && *length > 0U) {
        --*length;
    }
}

/* The period the sweep unit would set next. It can exceed 11 bits, which mutes the channel. */
static uint32_t mojo8_sweep_target(const mojo8_pulse_params_t* p) {
    const uint32_t period = p->timer_period;
    const uint32_t delta = period >> p->sweep.shift;
    if (!p->sweep.negate) {
        return period + delta;
    }
    const uint32_t decrease = delta + (p->sweep.ones_complement ? 1U : 0U);
    return period > decrease ? period - decrease : 0U;
}

/* True while the timer period alone silences the channel. */
static bool mojo8_pulse_period_muted(const mojo8_pulse_params_t* p) {
    return p->timer_period < MOJO8_PULSE_MIN_AUDIBLE_PERIOD ||
           (p->sweep.enabled && mojo8_sweep_target(p) > MOJO8_AUDIO_MAX_TIMER_11BIT);
}

static void mojo8_sweep_clock(mojo8_pulse_channel_t* c) {
    mojo8_pulse_params_t* p = &c->params;
    if (c->sweep_divider == 0U && p->sweep.enabled && p->sweep.shift > 0U &&
        !mojo8_pulse_period_muted(p)) {
        p->timer_period = (uint16_t)mojo8_sweep_target(p);
    }
    if (c->sweep_divider == 0U || c->sweep_reload) {
        c->sweep_divider = p->sweep.period;
        c->sweep_reload = false;
    } else {
        --c->sweep_divider;
    }
}

static void mojo8_linear_clock(mojo8_triangle_channel_t* c) {
    if (c->linear_reload_flag) {
        c->linear = c->params.linear_reload;
    } else if (c->linear > 0U) {
        --c->linear;
    }
    if (!c->params.control_flag) {
        c->linear_reload_flag = false;
    }
}

static void mojo8_clock_quarter_frame(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_envelope_clock(&a->pulse[i].envelope, &a->pulse[i].params.envelope);
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_linear_clock(&a->triangle[i]);
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_envelope_clock(&a->noise[i].envelope, &a->noise[i].params.envelope);
    }
}

static void mojo8_clock_half_frame(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_pulse_channel_t* c = &a->pulse[i];
        mojo8_length_clock(&c->length, c->params.length_enabled, c->params.envelope.loop);
        mojo8_sweep_clock(c);
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_triangle_channel_t* c = &a->triangle[i];
        mojo8_length_clock(&c->length, c->params.length_enabled, c->params.control_flag);
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_noise_channel_t* c = &a->noise[i];
        mojo8_length_clock(&c->length, c->params.length_enabled, c->params.envelope.loop);
    }
}

static void mojo8_clock_frame_sequencer(mojo8_context_t* ctx) {
    mojo8_audio_state_t* a = &ctx->audio;
    const uint8_t step = a->frame_step;
    bool quarter;
    bool half;
    uint8_t step_count;

    if (ctx->config.audio.frame_seq_mode == MOJO8_AUDIO_FRAME_SEQ_5_STEP) {
        quarter = step != 3U;
        half = step == 1U || step == 4U;
        step_count = 5U;
    } else {
        quarter = true;
        half = step == 1U || step == 3U;
        step_count = 4U;
    }

    if (quarter) {
        mojo8_clock_quarter_frame(ctx);
    }
    if (half) {
        mojo8_clock_half_frame(ctx);
    }
    a->frame_step = (uint8_t)((step + 1U) % step_count);
}

/* ---- Channel output ---- */

/* Shared by the oscillators and the status getters, so that both always agree. */

static uint8_t mojo8_envelope_volume(
    const mojo8_envelope_state_t* e,
    const mojo8_audio_envelope_t* params
) {
    return params->constant_volume ? params->volume_or_period : e->decay;
}

/* The level on high duty steps, or 0 while anything silences the channel. */
static uint8_t mojo8_pulse_high_level(const mojo8_pulse_channel_t* c) {
    const mojo8_pulse_params_t* p = &c->params;
    if (!p->enabled || (p->length_enabled && c->length == 0U) || mojo8_pulse_period_muted(p)) {
        return 0U;
    }
    return mojo8_envelope_volume(&c->envelope, &p->envelope);
}

static bool mojo8_triangle_is_running(const mojo8_triangle_channel_t* c) {
    const mojo8_triangle_params_t* p = &c->params;
    return p->enabled && p->timer_period >= MOJO8_TRIANGLE_MIN_RUNNING_PERIOD &&
           !(p->length_enabled && c->length == 0U) && !(p->linear_enabled && c->linear == 0U);
}

/* The level while bit 0 of the LFSR is clear, or 0 while anything silences the channel. */
static uint8_t mojo8_noise_high_level(const mojo8_noise_channel_t* c) {
    const mojo8_noise_params_t* p = &c->params;
    if (!p->enabled || (p->length_enabled && c->length == 0U)) {
        return 0U;
    }
    return mojo8_envelope_volume(&c->envelope, &p->envelope);
}

/* ---- Oscillators ---- */

/*
 * Each mojo8_*_run() advances one channel by `cycles` APU cycles, during which its registers do
 * not change, and returns the sum of its output level over those cycles.
 */

/* Advances a divider without looking at its output. Returns how often it clocked. */
static uint32_t mojo8_timer_skip(uint32_t* timer, uint32_t period, uint32_t cycles) {
    if (*timer == 0U) {
        *timer = period;
    }
    if (cycles < *timer) {
        *timer -= cycles;
        return 0U;
    }
    const uint32_t rest = cycles - *timer;
    const uint32_t partial = rest % period;
    *timer = partial == 0U ? 0U : period - partial;
    return 1U + rest / period;
}

static uint64_t mojo8_pulse_run(mojo8_pulse_channel_t* c, uint32_t cycles) {
    const mojo8_pulse_params_t* p = &c->params;
    const uint32_t period = 2U * (p->timer_period + 1U);
    const uint8_t volume = mojo8_pulse_high_level(c);

    if (volume == 0U) {
        c->step = (uint8_t)((c->step + mojo8_timer_skip(&c->timer, period, cycles)) & 7U);
        return 0U;
    }

    const uint8_t* duty = mojo8_duty_table[p->duty];
    uint64_t high_cycles = 0U;
    while (cycles > 0U) {
        if (c->timer == 0U) {
            c->timer = period;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        high_cycles += (uint64_t)duty[c->step] * run;
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            c->step = (uint8_t)((c->step + 1U) & 7U);
        }
    }
    return high_cycles * volume;
}

static uint64_t mojo8_triangle_run(mojo8_triangle_channel_t* c, uint32_t cycles) {
    const mojo8_triangle_params_t* p = &c->params;

    /* A halted sequencer holds its phase, and the DAC keeps outputting the current level. */
    if (!mojo8_triangle_is_running(c)) {
        return (uint64_t)mojo8_triangle_table[c->step] * cycles;
    }

    uint64_t sum = 0U;
    while (cycles > 0U) {
        if (c->timer == 0U) {
            c->timer = p->timer_period + 1U;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        sum += (uint64_t)mojo8_triangle_table[c->step] * run;
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            c->step = (uint8_t)((c->step + 1U) & 31U);
        }
    }
    return sum;
}

static uint64_t mojo8_noise_run(mojo8_noise_channel_t* c, uint32_t cycles) {
    const mojo8_noise_params_t* p = &c->params;
    if (p->timer_period == 0U) {
        return 0U; /* Not written since the last reset. */
    }

    /* The LFSR keeps shifting while the channel is silent. */
    const uint8_t volume = mojo8_noise_high_level(c);
    const uint32_t tap = p->mode == MOJO8_NOISE_SHORT ? 6U : 1U;

    uint64_t high_cycles = 0U;
    while (cycles > 0U) {
        if (c->timer == 0U) {
            c->timer = p->timer_period;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        if ((c->lfsr & 1U) == 0U) {
            high_cycles += run;
        }
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            const uint32_t lfsr = c->lfsr;
            const uint32_t feedback = (lfsr ^ (lfsr >> tap)) & 1U;
            c->lfsr = (uint16_t)((lfsr >> 1U) | (feedback << 14U));
        }
    }
    return high_cycles * volume;
}

/* Applies the next delta bit, LSB first. A step that would leave 0..127 is skipped. */
static void mojo8_dmc_clock(mojo8_dmc_channel_t* c, const uint8_t* memory) {
    if (c->bit == 0U) {
        c->shift = memory[c->play.sample_offset + c->position];
    }
    if ((c->shift & 1U) != 0U) {
        if (c->level <= MOJO8_AUDIO_MAX_DMC_LEVEL - 2U) {
            c->level = (uint8_t)(c->level + 2U);
        }
    } else if (c->level >= 2U) {
        c->level = (uint8_t)(c->level - 2U);
    }
    c->shift = (uint8_t)(c->shift >> 1U);

    c->bit = (uint8_t)((c->bit + 1U) & 7U);
    if (c->bit != 0U) {
        return;
    }
    ++c->position;
    if (c->position < c->play.sample_length) {
        return;
    }
    c->position = 0U;
    if (!c->play.loop) {
        c->active = false;
        c->finish_pending = c->play.irq_enabled;
    }
}

static uint64_t mojo8_dmc_run(mojo8_dmc_channel_t* c, const uint8_t* memory, uint32_t cycles) {
    uint64_t sum = 0U;
    while (cycles > 0U && c->active) {
        if (c->timer == 0U) {
            c->timer = c->play.timer_period;
        }
        const uint32_t run = c->timer < cycles ? c->timer : cycles;
        sum += (uint64_t)c->level * run;
        c->timer -= run;
        cycles -= run;
        if (c->timer == 0U) {
            mojo8_dmc_clock(c, memory);
        }
    }
    return sum + (uint64_t)c->level * cycles;
}

/* ---- Inspection ---- */

/* The getters clear the whole output first, so that no padding stays uninitialized. */

mojo8_status_t mojo8_audio_get_pulse_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_pulse_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.pulse_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_pulse_channel_t* c = &ctx->audio.pulse[ch];
    const mojo8_pulse_params_t* p = &c->params;
    const uint8_t high_level = mojo8_pulse_high_level(c);

    memset(out_status, 0, sizeof(*out_status));
    out_status->enabled = p->enabled;
    out_status->audible = high_level != 0U;
    out_status->period_muted = mojo8_pulse_period_muted(p);
    out_status->timer_period = p->timer_period;
    out_status->duty = p->duty;
    out_status->pan = p->pan;
    out_status->volume = mojo8_envelope_volume(&c->envelope, &p->envelope);
    out_status->envelope_decay = c->envelope.decay;
    out_status->length_remaining = c->length;
    out_status->current_level = mojo8_duty_table[p->duty][c->step] != 0U ? high_level : (uint8_t)0U;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_get_triangle_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_triangle_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.triangle_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_triangle_channel_t* c = &ctx->audio.triangle[ch];

    memset(out_status, 0, sizeof(*out_status));
    out_status->enabled = c->params.enabled;
    out_status->running = mojo8_triangle_is_running(c);
    out_status->timer_period = c->params.timer_period;
    out_status->pan = c->params.pan;
    out_status->length_remaining = c->length;
    out_status->linear_remaining = c->linear;
    out_status->current_level = mojo8_triangle_table[c->step];
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_get_noise_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_noise_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.noise_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_noise_channel_t* c = &ctx->audio.noise[ch];
    const mojo8_noise_params_t* p = &c->params;
    const uint8_t high_level = mojo8_noise_high_level(c);

    memset(out_status, 0, sizeof(*out_status));
    out_status->enabled = p->enabled;
    out_status->audible = high_level != 0U;
    out_status->timer_period = p->timer_period;
    out_status->mode = p->mode;
    out_status->pan = p->pan;
    out_status->volume = mojo8_envelope_volume(&c->envelope, &p->envelope);
    out_status->envelope_decay = c->envelope.decay;
    out_status->length_remaining = c->length;
    out_status->current_level = (c->lfsr & 1U) == 0U ? high_level : (uint8_t)0U;
    return MOJO8_OK;
}

mojo8_status_t mojo8_audio_get_dmc_status(
    const mojo8_context_t* ctx,
    uint8_t ch,
    mojo8_dmc_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (ch >= ctx->config.audio.dmc_channels) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const mojo8_dmc_channel_t* c = &ctx->audio.dmc[ch];

    memset(out_status, 0, sizeof(*out_status));
    out_status->active = c->active;
    out_status->loop = c->play.loop;
    out_status->irq_enabled = c->play.irq_enabled;
    out_status->timer_period = c->play.timer_period;
    out_status->pan = c->pan; /* mojo8_audio_dmc_set_pan() does not change `play.pan`. */
    out_status->level = c->level;
    out_status->sample_offset = c->play.sample_offset;
    out_status->sample_length = c->play.sample_length;
    out_status->bytes_remaining = c->active ? c->play.sample_length - c->position : 0U;
    return MOJO8_OK;
}

/* ---- Rendering ---- */

/* Shortens `cycles` so that it does not run past the end of a sample that raises a callback. */
static uint32_t mojo8_dmc_limit_run(const mojo8_dmc_channel_t* c, uint32_t cycles) {
    if (!c->active || c->play.loop || !c->play.irq_enabled) {
        return cycles;
    }
    const size_t bytes_left = c->play.sample_length - c->position;
    if (bytes_left > cycles) {
        return cycles; /* Every byte takes at least 8 cycles. */
    }
    const uint32_t period = c->play.timer_period;
    const uint32_t next_bit = c->timer == 0U ? period : c->timer;
    const uint64_t bits_left = (uint64_t)bytes_left * 8U - c->bit;
    const uint64_t left = next_bit + (bits_left - 1U) * period;
    return left < cycles ? (uint32_t)left : cycles;
}

static bool mojo8_pan_feeds_bus(mojo8_audio_pan_t pan, size_t bus, size_t bus_count) {
    if (pan == MOJO8_PAN_OFF) {
        return false;
    }
    if (pan == MOJO8_PAN_CENTER || bus_count == 1U) {
        return true;
    }
    return pan == (bus == 0U ? MOJO8_PAN_LEFT : MOJO8_PAN_RIGHT);
}

/* Runs every channel for `cycles` APU cycles and adds its output to the buses it feeds. */
static void mojo8_run_channels(mojo8_context_t* ctx, uint32_t cycles, mojo8_bus_t* buses) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    const size_t bus_count = cfg->output_channels;

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        const uint64_t sum = mojo8_pulse_run(&a->pulse[i], cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].pulse += mojo8_pan_feeds_bus(a->pulse[i].params.pan, b, bus_count) ? sum : 0U;
        }
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        const uint64_t sum = mojo8_triangle_run(&a->triangle[i], cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].triangle +=
                mojo8_pan_feeds_bus(a->triangle[i].params.pan, b, bus_count) ? sum : 0U;
        }
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        const uint64_t sum = mojo8_noise_run(&a->noise[i], cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].noise += mojo8_pan_feeds_bus(a->noise[i].params.pan, b, bus_count) ? sum : 0U;
        }
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        const uint64_t sum = mojo8_dmc_run(&a->dmc[i], a->dmc_memory, cycles);
        for (size_t b = 0U; b < bus_count; ++b) {
            buses[b].dmc += mojo8_pan_feeds_bus(a->dmc[i].pan, b, bus_count) ? sum : 0U;
        }
    }
}

static void mojo8_call_dmc_finish(mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        mojo8_dmc_channel_t* c = &ctx->audio.dmc[i];
        if (c->finish_pending) {
            c->finish_pending = false;
            if (cfg->on_dmc_finish != NULL) {
                cfg->on_dmc_finish(ctx, (uint8_t)i, cfg->callback_user_data);
            }
        }
    }
}

/*
 * Advances the whole APU by `cycles`. The span is split at every frame sequencer step and every
 * sample end that raises a callback, so that both take effect on the exact cycle.
 */
static void mojo8_run_apu(mojo8_context_t* ctx, uint32_t cycles, mojo8_bus_t* buses) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    const bool sequenced = cfg->frame_seq_mode != MOJO8_AUDIO_FRAME_SEQ_OFF;

    while (cycles > 0U) {
        uint32_t run = cycles;
        if (sequenced) {
            const uint32_t to_step = (cfg->clock_hz - a->frame_accum + MOJO8_FRAME_SEQ_HZ - 1U) /
                                     MOJO8_FRAME_SEQ_HZ;
            run = to_step < run ? to_step : run;
        }
        for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
            run = mojo8_dmc_limit_run(&a->dmc[i], run);
        }

        mojo8_run_channels(ctx, run, buses);
        cycles -= run;

        if (sequenced) {
            a->frame_accum += run * MOJO8_FRAME_SEQ_HZ;
            if (a->frame_accum >= cfg->clock_hz) {
                a->frame_accum -= cfg->clock_hz;
                mojo8_clock_frame_sequencer(ctx);
            }
        }
        mojo8_call_dmc_finish(ctx);
    }
}

mojo8_status_t mojo8_audio_render(
    mojo8_context_t* ctx,
    int16_t* out_pcm,
    size_t frame_count
) {
    if (ctx == NULL || ctx->audio.rendering || (out_pcm == NULL && frame_count > 0U)) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    mojo8_audio_state_t* a = &ctx->audio;
    const size_t bus_count = cfg->output_channels;

    a->rendering = true;
    for (size_t i = 0U; i < frame_count; ++i) {
        a->cycle_accum += cfg->clock_hz;
        const uint32_t cycles = a->cycle_accum / cfg->sample_rate;
        a->cycle_accum %= cfg->sample_rate;

        mojo8_bus_t buses[MOJO8_AUDIO_MAX_BUSES] = {{0U, 0U, 0U, 0U}, {0U, 0U, 0U, 0U}};
        /* Callbacks run partway through a frame, so a mute change there waits for the next one. */
        const bool muted = a->muted;
        mojo8_run_apu(ctx, cycles, buses);

        for (size_t b = 0U; b < bus_count; ++b) {
            const uint32_t mixed = mojo8_mix(ctx, &buses[b], cycles);
            const int16_t sample = cfg->enable_filter
                                       ? mojo8_filter_run(a, &a->filter[b], mixed)
                                       : (int16_t)mixed;
            out_pcm[i * bus_count + b] = muted ? (int16_t)0 : sample;
        }
    }
    a->rendering = false;
    return MOJO8_OK;
}

/* ======== src/mojo8_state.c ======== */

/*
 * Save states. docs/state-spec.md specifies the format; every value is little-endian and written
 * field by field, so struct padding, enum sizes, and the host's byte order never reach the stream.
 */

#define MOJO8_STATE_VERSION 1U

/* Header: magic (8), version (4), total size (8), CRC-32 (4). */
#define MOJO8_STATE_MAGIC_SIZE 8U
#define MOJO8_STATE_CRC_OFFSET 20U
#define MOJO8_STATE_HEADER_SIZE 24U

/* Serialized sizes. Each must match its mojo8_write_*() and mojo8_read_*() functions. */
#define MOJO8_STATE_CONFIG_SIZE 44U
#define MOJO8_STATE_CONTEXT_SIZE 8U
#define MOJO8_STATE_VIDEO_REGISTERS_SIZE 27U
#define MOJO8_STATE_SPRITE_SIZE 8U
#define MOJO8_STATE_AUDIO_GLOBALS_SIZE 73U
#define MOJO8_STATE_PULSE_SIZE 30U
#define MOJO8_STATE_TRIANGLE_SIZE 19U
#define MOJO8_STATE_NOISE_SIZE 22U
#define MOJO8_STATE_DMC_SIZE 39U

#define MOJO8_STATE_FIXED_SIZE                                                                 \
    (MOJO8_STATE_HEADER_SIZE + MOJO8_STATE_CONFIG_SIZE + MOJO8_STATE_CONTEXT_SIZE +            \
     MOJO8_STATE_VIDEO_REGISTERS_SIZE + MOJO8_STATE_AUDIO_GLOBALS_SIZE)

static const uint8_t mojo8_state_magic[MOJO8_STATE_MAGIC_SIZE] = {
    'M', 'O', 'J', 'O', '8', 'S', 'T', '\0',
};

/* ---- CRC-32 ---- */

/* IEEE 802.3 CRC-32 (reflected polynomial 0xEDB88320), four bits at a time. */
static uint32_t mojo8_crc32_update(uint32_t crc, const uint8_t* data, size_t size) {
    static const uint32_t table[16] = {
        0x00000000U, 0x1DB71064U, 0x3B6E20C8U, 0x26D930ACU, 0x76DC4190U, 0x6B6B51F4U,
        0x4DB26158U, 0x5005713CU, 0xEDB88320U, 0xF00F9344U, 0xD6D6A3E8U, 0xCB61B38CU,
        0x9B64C2B0U, 0x86D3D2D4U, 0xA00AE278U, 0xBDBDF21CU,
    };
    for (size_t i = 0U; i < size; ++i) {
        crc ^= data[i];
        crc = (crc >> 4U) ^ table[crc & 0xFU];
        crc = (crc >> 4U) ^ table[crc & 0xFU];
    }
    return crc;
}

/* Covers the whole state except the CRC field itself. */
static uint32_t mojo8_state_crc(const uint8_t* data, size_t total_size) {
    uint32_t crc = UINT32_MAX;
    crc = mojo8_crc32_update(crc, data, MOJO8_STATE_CRC_OFFSET);
    crc = mojo8_crc32_update(
        crc, data + MOJO8_STATE_HEADER_SIZE, total_size - MOJO8_STATE_HEADER_SIZE
    );
    return crc ^ UINT32_MAX;
}

/* ---- Size ---- */

static bool mojo8_size_add_items(size_t* total, size_t count, size_t item_size) {
    return mojo8_size_mul(&count, item_size) && mojo8_size_add(total, count);
}

MOJO8_INTERNAL bool mojo8_state_compute_size(
    const mojo8_config_t* config,
    const mojo8_video_layout_t* video,
    const mojo8_audio_layout_t* audio,
    size_t* out_size
) {
    const mojo8_audio_config_t* a = &config->audio;
    size_t total = MOJO8_STATE_FIXED_SIZE;
    const bool ok =
        mojo8_size_add(&total, video->patterns_size) &&
        mojo8_size_add(&total, video->tiles_size) &&
        mojo8_size_add(&total, video->blocks_size) &&
        mojo8_size_add(&total, video->bg_palettes_size) &&
        mojo8_size_add(&total, video->obj_palettes_size) &&
        mojo8_size_add_items(&total, config->video.max_sprites, MOJO8_STATE_SPRITE_SIZE) &&
        mojo8_size_add_items(&total, a->pulse_channels, MOJO8_STATE_PULSE_SIZE) &&
        mojo8_size_add_items(&total, a->triangle_channels, MOJO8_STATE_TRIANGLE_SIZE) &&
        mojo8_size_add_items(&total, a->noise_channels, MOJO8_STATE_NOISE_SIZE) &&
        mojo8_size_add_items(&total, a->dmc_channels, MOJO8_STATE_DMC_SIZE) &&
        mojo8_size_add(&total, audio->dmc_memory_size);
    if (ok) {
        *out_size = total;
    }
    return ok;
}

size_t mojo8_state_size(const mojo8_context_t* ctx) {
    size_t size = 0U;
    if (ctx != NULL) {
        /* Cannot fail: mojo8_config_validate() rejects configs whose state size overflows. */
        (void)mojo8_state_compute_size(
            &ctx->config, &ctx->video.layout, &ctx->audio.layout, &size
        );
    }
    return size;
}

/* ---- Writer ---- */

/* Each function stores one value at `*out` and advances it. */

static void mojo8_put_u8(uint8_t** out, uint8_t value) {
    *(*out)++ = value;
}

static void mojo8_put_bool(uint8_t** out, bool value) {
    mojo8_put_u8(out, value ? 1U : 0U);
}

static void mojo8_put_u16(uint8_t** out, uint16_t value) {
    mojo8_put_u8(out, (uint8_t)(value & 0xFFU));
    mojo8_put_u8(out, (uint8_t)(value >> 8U));
}

static void mojo8_put_u32(uint8_t** out, uint32_t value) {
    mojo8_put_u16(out, (uint16_t)(value & 0xFFFFU));
    mojo8_put_u16(out, (uint16_t)(value >> 16U));
}

static void mojo8_put_u64(uint8_t** out, uint64_t value) {
    mojo8_put_u32(out, (uint32_t)(value & UINT32_MAX));
    mojo8_put_u32(out, (uint32_t)(value >> 32U));
}

static void mojo8_put_bytes(uint8_t** out, const uint8_t* bytes, size_t size) {
    if (size > 0U) {
        memcpy(*out, bytes, size);
        *out += size;
    }
}

static void mojo8_write_config(uint8_t** out, const mojo8_config_t* config) {
    const mojo8_video_config_t* v = &config->video;
    mojo8_put_u16(out, v->width);
    mojo8_put_u16(out, v->height);
    mojo8_put_u8(out, v->tile_width);
    mojo8_put_u8(out, v->tile_height);
    mojo8_put_u8(out, v->attribute_cell_width);
    mojo8_put_u8(out, v->attribute_cell_height);
    mojo8_put_u16(out, v->palette_size);
    mojo8_put_u8(out, v->bg_palette_count);
    mojo8_put_u8(out, v->obj_palette_count);
    mojo8_put_u8(out, v->colors_per_palette);
    mojo8_put_u8(out, v->pattern_table_count);
    mojo8_put_u16(out, v->tiles_per_pattern_table);
    mojo8_put_u8(out, v->nametable_count);
    mojo8_put_u16(out, v->max_sprites);
    mojo8_put_u8(out, v->max_sprites_per_scanline);

    const mojo8_audio_config_t* a = &config->audio;
    mojo8_put_u32(out, a->sample_rate);
    mojo8_put_u32(out, a->clock_hz);
    mojo8_put_u8(out, a->output_channels);
    mojo8_put_u8(out, a->pulse_channels);
    mojo8_put_u8(out, a->triangle_channels);
    mojo8_put_u8(out, a->noise_channels);
    mojo8_put_u8(out, a->dmc_channels);
    mojo8_put_u64(out, a->dmc_memory_bytes);
    mojo8_put_u8(out, (uint8_t)a->mixer);
    mojo8_put_u8(out, (uint8_t)a->frame_seq_mode);
    mojo8_put_bool(out, a->enable_filter);
}

static void mojo8_write_video(uint8_t** out, const mojo8_context_t* ctx) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_state_t* v = &ctx->video;

    mojo8_put_u32(out, v->bg_scroll_x);
    mojo8_put_u32(out, v->bg_scroll_y);
    mojo8_put_u32(out, (uint32_t)v->sprite_offset_x);
    mojo8_put_u32(out, (uint32_t)v->sprite_offset_y);
    mojo8_put_u8(out, (uint8_t)v->mirroring);
    mojo8_put_u8(out, (uint8_t)v->sprite_mode);
    mojo8_put_u8(out, v->backdrop_color);
    mojo8_put_u8(out, v->bg_pattern_table);
    mojo8_put_u8(out, v->obj_pattern_table);
    mojo8_put_bool(out, v->mask.show_bg);
    mojo8_put_bool(out, v->mask.show_sprites);
    mojo8_put_bool(out, v->mask.clip_bg_left);
    mojo8_put_bool(out, v->mask.clip_sprites_left);
    mojo8_put_bool(out, v->status.sprite_0_hit);
    mojo8_put_bool(out, v->status.sprite_overflow);

    mojo8_put_bytes(out, v->patterns, v->layout.patterns_size);
    const size_t tile_count = v->layout.nametable_tiles * cfg->nametable_count;
    for (size_t i = 0U; i < tile_count; ++i) {
        mojo8_put_u16(out, v->tiles[i]);
    }
    mojo8_put_bytes(out, v->blocks, v->layout.blocks_size);
    mojo8_put_bytes(out, v->bg_palettes, v->layout.bg_palettes_size);
    mojo8_put_bytes(out, v->obj_palettes, v->layout.obj_palettes_size);
    for (size_t i = 0U; i < cfg->max_sprites; ++i) {
        const mojo8_sprite_t* sprite = &v->sprites[i];
        mojo8_put_u16(out, sprite->x);
        mojo8_put_u16(out, sprite->y);
        mojo8_put_u16(out, sprite->tile_index);
        mojo8_put_u8(out, sprite->palette);
        mojo8_put_u8(out, sprite->flags);
    }
}

static void mojo8_write_envelope_params(uint8_t** out, const mojo8_audio_envelope_t* envelope) {
    mojo8_put_bool(out, envelope->constant_volume);
    mojo8_put_bool(out, envelope->loop);
    mojo8_put_u8(out, envelope->volume_or_period);
    mojo8_put_bool(out, envelope->restart);
}

static void mojo8_write_envelope_state(uint8_t** out, const mojo8_envelope_state_t* envelope) {
    mojo8_put_bool(out, envelope->start);
    mojo8_put_u8(out, envelope->divider);
    mojo8_put_u8(out, envelope->decay);
}

static void mojo8_write_pulse(uint8_t** out, const mojo8_pulse_channel_t* c) {
    const mojo8_pulse_params_t* p = &c->params;
    mojo8_put_bool(out, p->enabled);
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u8(out, (uint8_t)p->duty);
    mojo8_put_u8(out, (uint8_t)p->pan);
    mojo8_write_envelope_params(out, &p->envelope);
    mojo8_put_bool(out, p->sweep.enabled);
    mojo8_put_u8(out, p->sweep.period);
    mojo8_put_bool(out, p->sweep.negate);
    mojo8_put_u8(out, p->sweep.shift);
    mojo8_put_bool(out, p->sweep.ones_complement);
    mojo8_put_bool(out, p->sweep.reload);
    mojo8_put_bool(out, p->length_enabled);
    mojo8_put_u8(out, p->length_counter);
    mojo8_put_bool(out, p->reload_length);
    mojo8_put_bool(out, p->reset_phase);

    mojo8_write_envelope_state(out, &c->envelope);
    mojo8_put_u32(out, c->timer);
    mojo8_put_u8(out, c->step);
    mojo8_put_u8(out, c->length);
    mojo8_put_u8(out, c->sweep_divider);
    mojo8_put_bool(out, c->sweep_reload);
}

static void mojo8_write_triangle(uint8_t** out, const mojo8_triangle_channel_t* c) {
    const mojo8_triangle_params_t* p = &c->params;
    mojo8_put_bool(out, p->enabled);
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u8(out, (uint8_t)p->pan);
    mojo8_put_bool(out, p->linear_enabled);
    mojo8_put_bool(out, p->control_flag);
    mojo8_put_u8(out, p->linear_reload);
    mojo8_put_bool(out, p->reload_linear);
    mojo8_put_bool(out, p->length_enabled);
    mojo8_put_u8(out, p->length_counter);
    mojo8_put_bool(out, p->reload_length);

    mojo8_put_u32(out, c->timer);
    mojo8_put_u8(out, c->step);
    mojo8_put_u8(out, c->length);
    mojo8_put_u8(out, c->linear);
    mojo8_put_bool(out, c->linear_reload_flag);
}

static void mojo8_write_noise(uint8_t** out, const mojo8_noise_channel_t* c) {
    const mojo8_noise_params_t* p = &c->params;
    mojo8_put_bool(out, p->enabled);
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u8(out, (uint8_t)p->mode);
    mojo8_put_u8(out, (uint8_t)p->pan);
    mojo8_write_envelope_params(out, &p->envelope);
    mojo8_put_bool(out, p->length_enabled);
    mojo8_put_u8(out, p->length_counter);
    mojo8_put_bool(out, p->reload_length);

    mojo8_write_envelope_state(out, &c->envelope);
    mojo8_put_u32(out, c->timer);
    mojo8_put_u16(out, c->lfsr);
    mojo8_put_u8(out, c->length);
}

static void mojo8_write_dmc(uint8_t** out, const mojo8_dmc_channel_t* c) {
    const mojo8_dmc_play_t* p = &c->play;
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u64(out, p->sample_offset);
    mojo8_put_u64(out, p->sample_length);
    mojo8_put_bool(out, p->loop);
    mojo8_put_bool(out, p->irq_enabled);
    mojo8_put_u8(out, (uint8_t)p->pan);

    mojo8_put_u8(out, (uint8_t)c->pan);
    mojo8_put_u32(out, c->timer);
    mojo8_put_u64(out, c->position);
    mojo8_put_u8(out, c->bit);
    mojo8_put_u8(out, c->shift);
    mojo8_put_u8(out, c->level);
    mojo8_put_bool(out, c->active);
    mojo8_put_bool(out, c->finish_pending);
}

/* `muted` is a host setting, so it is left out on purpose. */
static void mojo8_write_audio(uint8_t** out, const mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    const mojo8_audio_state_t* a = &ctx->audio;

    mojo8_put_u32(out, a->cycle_accum);
    mojo8_put_u32(out, a->frame_accum);
    mojo8_put_u8(out, a->frame_step);
    for (size_t i = 0U; i < MOJO8_AUDIO_MAX_BUSES; ++i) {
        mojo8_put_u64(out, (uint64_t)a->filter[i].hp_in);
        mojo8_put_u64(out, (uint64_t)a->filter[i].hp_out);
        mojo8_put_u64(out, (uint64_t)a->filter[i].lp_in);
        mojo8_put_u64(out, (uint64_t)a->filter[i].lp_out);
    }

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_write_pulse(out, &a->pulse[i]);
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_write_triangle(out, &a->triangle[i]);
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_write_noise(out, &a->noise[i]);
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        mojo8_write_dmc(out, &a->dmc[i]);
    }
    mojo8_put_bytes(out, a->dmc_memory, a->layout.dmc_memory_size);
}

mojo8_status_t mojo8_state_save(
    const mojo8_context_t* ctx,
    void* out_data,
    size_t out_size,
    size_t* out_written
) {
    if (ctx == NULL || out_data == NULL || ctx->video.rendering || ctx->audio.rendering) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const size_t total_size = mojo8_state_size(ctx);
    if (out_size < total_size) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    uint8_t* const data = (uint8_t*)out_data;
    uint8_t* out = data;
    mojo8_put_bytes(&out, mojo8_state_magic, MOJO8_STATE_MAGIC_SIZE);
    mojo8_put_u32(&out, MOJO8_STATE_VERSION);
    mojo8_put_u64(&out, total_size);
    mojo8_put_u32(&out, 0U); /* The CRC, filled in below. */

    mojo8_write_config(&out, &ctx->config);
    mojo8_put_u64(&out, ctx->frame_count);
    mojo8_write_video(&out, ctx);
    mojo8_write_audio(&out, ctx);

    out = data + MOJO8_STATE_CRC_OFFSET;
    mojo8_put_u32(&out, mojo8_state_crc(data, total_size));

    if (out_written != NULL) {
        *out_written = total_size;
    }
    return MOJO8_OK;
}

/* ---- Reader ---- */

/*
 * A cursor over data whose length was checked beforehand. `ok` turns false at the first invalid
 * value and stays false; reading simply continues, so callers check it once at the end.
 */
typedef struct mojo8_reader {
    const uint8_t* in;
    bool ok;
} mojo8_reader_t;

static void mojo8_require(mojo8_reader_t* r, bool condition) {
    r->ok = r->ok && condition;
}

static uint8_t mojo8_get_u8(mojo8_reader_t* r) {
    return *r->in++;
}

static bool mojo8_get_bool(mojo8_reader_t* r) {
    const uint8_t value = mojo8_get_u8(r);
    mojo8_require(r, value <= 1U);
    return value != 0U;
}

/*
 * Reads an enum whose values are 0..`last`. An invalid value never reaches the enum type, because
 * converting one is undefined behavior in C++.
 */
static uint8_t mojo8_get_enum(mojo8_reader_t* r, uint8_t last) {
    const uint8_t value = mojo8_get_u8(r);
    mojo8_require(r, value <= last);
    return value <= last ? value : (uint8_t)0U;
}

static uint16_t mojo8_get_u16(mojo8_reader_t* r) {
    const uint32_t low = mojo8_get_u8(r);
    const uint32_t high = mojo8_get_u8(r);
    return (uint16_t)(low | (high << 8U));
}

static uint32_t mojo8_get_u32(mojo8_reader_t* r) {
    const uint32_t low = mojo8_get_u16(r);
    const uint32_t high = mojo8_get_u16(r);
    return low | (high << 16U);
}

static uint64_t mojo8_get_u64(mojo8_reader_t* r) {
    const uint64_t low = mojo8_get_u32(r);
    const uint64_t high = mojo8_get_u32(r);
    return low | (high << 32U);
}

/* Two's complement decoding without implementation-defined conversions. */
static int32_t mojo8_get_i32(mojo8_reader_t* r) {
    const uint32_t value = mojo8_get_u32(r);
    return value <= INT32_MAX ? (int32_t)value : -(int32_t)(UINT32_MAX - value) - 1;
}

static int64_t mojo8_get_i64(mojo8_reader_t* r) {
    const uint64_t value = mojo8_get_u64(r);
    return value <= INT64_MAX ? (int64_t)value : -(int64_t)(UINT64_MAX - value) - 1;
}

/* Rejects values that a 32-bit size_t cannot hold. */
static size_t mojo8_get_size(mojo8_reader_t* r) {
    const uint64_t value = mojo8_get_u64(r);
    const size_t size = (size_t)value;
    mojo8_require(r, (uint64_t)size == value);
    return size;
}

/*
 * The mojo8_read_*() functions decode and validate one part of the payload. They store it in the
 * context only if `apply` is true, so the same code serves the dry run and the actual load.
 */

/* Reads `count` bytes that must all be below `limit`. The dry run has checked applied ones. */
static void mojo8_read_bytes(
    mojo8_reader_t* r,
    uint8_t* dest,
    size_t count,
    uint16_t limit,
    bool apply
) {
    if (count == 0U) {
        return;
    }
    if (apply) {
        memcpy(dest, r->in, count);
    } else {
        mojo8_require(r, mojo8_all_below(r->in, count, limit));
    }
    r->in += count;
}

static void mojo8_read_video(mojo8_reader_t* r, mojo8_context_t* ctx, bool apply) {
    const mojo8_video_config_t* cfg = &ctx->config.video;

    /* Starting from a copy keeps the layout, the buffers, and the `rendering` flag. */
    mojo8_video_state_t v = ctx->video;
    v.bg_scroll_x = mojo8_get_u32(r);
    v.bg_scroll_y = mojo8_get_u32(r);
    v.sprite_offset_x = mojo8_get_i32(r);
    v.sprite_offset_y = mojo8_get_i32(r);
    v.mirroring = (mojo8_mirroring_t)mojo8_get_enum(r, MOJO8_MIRROR_FOUR_SCREEN);
    v.sprite_mode = (mojo8_sprite_mode_t)mojo8_get_enum(r, MOJO8_SPRITE_MODE_8X16);
    v.backdrop_color = mojo8_get_u8(r);
    v.bg_pattern_table = mojo8_get_u8(r);
    v.obj_pattern_table = mojo8_get_u8(r);
    v.mask.show_bg = mojo8_get_bool(r);
    v.mask.show_sprites = mojo8_get_bool(r);
    v.mask.clip_bg_left = mojo8_get_bool(r);
    v.mask.clip_sprites_left = mojo8_get_bool(r);
    v.status.sprite_0_hit = mojo8_get_bool(r);
    v.status.sprite_overflow = mojo8_get_bool(r);

    if (cfg->width == 0U) {
        /* Audio-only: no setter can change a register, so all still have their reset values. */
        mojo8_require(r, v.bg_scroll_x == 0U && v.bg_scroll_y == 0U);
        mojo8_require(r, v.sprite_offset_x == 0 && v.sprite_offset_y == 0);
        mojo8_require(r, v.mirroring == MOJO8_MIRROR_SINGLE);
        mojo8_require(r, v.sprite_mode == MOJO8_SPRITE_MODE_8X8);
        mojo8_require(r, v.backdrop_color == 0U);
        mojo8_require(r, v.bg_pattern_table == 0U && v.obj_pattern_table == 0U);
        mojo8_require(r, !v.mask.show_bg && !v.mask.show_sprites);
        mojo8_require(r, !v.mask.clip_bg_left && !v.mask.clip_sprites_left);
        mojo8_require(r, !v.status.sprite_0_hit && !v.status.sprite_overflow);
    } else {
        mojo8_require(r, mojo8_mirroring_check(cfg, v.mirroring) == MOJO8_OK);
        mojo8_require(
            r, v.sprite_mode == MOJO8_SPRITE_MODE_8X8 || v.sprite_mode == MOJO8_SPRITE_MODE_8X16
        );
        mojo8_require(r, v.backdrop_color < cfg->palette_size);
        mojo8_require(r, v.bg_pattern_table < cfg->pattern_table_count);
        mojo8_require(r, v.obj_pattern_table < cfg->pattern_table_count);
    }
    if (apply) {
        ctx->video = v;
    }

    mojo8_read_bytes(r, v.patterns, v.layout.patterns_size, cfg->colors_per_palette, apply);
    const size_t tile_count = v.layout.nametable_tiles * cfg->nametable_count;
    for (size_t i = 0U; i < tile_count; ++i) {
        const uint16_t tile = mojo8_get_u16(r);
        mojo8_require(r, tile < cfg->tiles_per_pattern_table);
        if (apply) {
            v.tiles[i] = tile;
        }
    }
    mojo8_read_bytes(r, v.blocks, v.layout.blocks_size, cfg->bg_palette_count, apply);
    mojo8_read_bytes(r, v.bg_palettes, v.layout.bg_palettes_size, cfg->palette_size, apply);
    mojo8_read_bytes(r, v.obj_palettes, v.layout.obj_palettes_size, cfg->palette_size, apply);
    for (size_t i = 0U; i < cfg->max_sprites; ++i) {
        mojo8_sprite_t sprite;
        sprite.x = mojo8_get_u16(r);
        sprite.y = mojo8_get_u16(r);
        sprite.tile_index = mojo8_get_u16(r);
        sprite.palette = mojo8_get_u8(r);
        sprite.flags = mojo8_get_u8(r);
        mojo8_require(r, mojo8_sprite_check(cfg, &sprite) == MOJO8_OK);
        if (apply) {
            v.sprites[i] = sprite;
        }
    }
}

static void mojo8_read_envelope_params(mojo8_reader_t* r, mojo8_audio_envelope_t* envelope) {
    envelope->constant_volume = mojo8_get_bool(r);
    envelope->loop = mojo8_get_bool(r);
    envelope->volume_or_period = mojo8_get_u8(r);
    envelope->restart = mojo8_get_bool(r);
}

static void mojo8_read_envelope_state(mojo8_reader_t* r, mojo8_envelope_state_t* envelope) {
    envelope->start = mojo8_get_bool(r);
    envelope->divider = mojo8_get_u8(r);
    envelope->decay = mojo8_get_u8(r);
    mojo8_require(r, envelope->divider <= MOJO8_MAX_VOLUME && envelope->decay <= MOJO8_MAX_VOLUME);
}

/*
 * Between render calls, a running timer has always counted at least one cycle down from the period
 * it was loaded with, so it stays below the largest period of its channel type. It can exceed the
 * current period, which may have changed since.
 */

static void mojo8_read_pulse(mojo8_reader_t* r, mojo8_pulse_channel_t* c) {
    mojo8_pulse_params_t* p = &c->params;
    p->enabled = mojo8_get_bool(r);
    p->timer_period = mojo8_get_u16(r);
    p->duty = (mojo8_pulse_duty_t)mojo8_get_enum(r, MOJO8_DUTY_75);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    mojo8_read_envelope_params(r, &p->envelope);
    p->sweep.enabled = mojo8_get_bool(r);
    p->sweep.period = mojo8_get_u8(r);
    p->sweep.negate = mojo8_get_bool(r);
    p->sweep.shift = mojo8_get_u8(r);
    p->sweep.ones_complement = mojo8_get_bool(r);
    p->sweep.reload = mojo8_get_bool(r);
    p->length_enabled = mojo8_get_bool(r);
    p->length_counter = mojo8_get_u8(r);
    p->reload_length = mojo8_get_bool(r);
    p->reset_phase = mojo8_get_bool(r);
    mojo8_require(r, mojo8_pulse_params_check(p) == MOJO8_OK);

    mojo8_read_envelope_state(r, &c->envelope);
    c->timer = mojo8_get_u32(r);
    c->step = mojo8_get_u8(r);
    c->length = mojo8_get_u8(r);
    c->sweep_divider = mojo8_get_u8(r);
    c->sweep_reload = mojo8_get_bool(r);
    mojo8_require(r, c->timer < 2U * (MOJO8_AUDIO_MAX_TIMER_11BIT + 1U));
    mojo8_require(r, c->step < 8U);
    mojo8_require(r, p->enabled || c->length == 0U);
    mojo8_require(r, c->sweep_divider <= 7U);
}

static void mojo8_read_triangle(mojo8_reader_t* r, mojo8_triangle_channel_t* c) {
    mojo8_triangle_params_t* p = &c->params;
    p->enabled = mojo8_get_bool(r);
    p->timer_period = mojo8_get_u16(r);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    p->linear_enabled = mojo8_get_bool(r);
    p->control_flag = mojo8_get_bool(r);
    p->linear_reload = mojo8_get_u8(r);
    p->reload_linear = mojo8_get_bool(r);
    p->length_enabled = mojo8_get_bool(r);
    p->length_counter = mojo8_get_u8(r);
    p->reload_length = mojo8_get_bool(r);
    mojo8_require(r, mojo8_triangle_params_check(p) == MOJO8_OK);

    c->timer = mojo8_get_u32(r);
    c->step = mojo8_get_u8(r);
    c->length = mojo8_get_u8(r);
    c->linear = mojo8_get_u8(r);
    c->linear_reload_flag = mojo8_get_bool(r);
    mojo8_require(r, c->timer < MOJO8_AUDIO_MAX_TIMER_11BIT + 1U);
    mojo8_require(r, c->step < 32U);
    mojo8_require(r, p->enabled || c->length == 0U);
    mojo8_require(r, c->linear <= MOJO8_MAX_LINEAR_RELOAD);
}

static void mojo8_read_noise(mojo8_reader_t* r, mojo8_noise_channel_t* c) {
    mojo8_noise_params_t* p = &c->params;
    p->enabled = mojo8_get_bool(r);
    p->timer_period = mojo8_get_u16(r);
    p->mode = (mojo8_noise_mode_t)mojo8_get_enum(r, MOJO8_NOISE_SHORT);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    mojo8_read_envelope_params(r, &p->envelope);
    p->length_enabled = mojo8_get_bool(r);
    p->length_counter = mojo8_get_u8(r);
    p->reload_length = mojo8_get_bool(r);

    mojo8_read_envelope_state(r, &c->envelope);
    c->timer = mojo8_get_u32(r);
    c->lfsr = mojo8_get_u16(r);
    c->length = mojo8_get_u8(r);
    mojo8_require(r, c->timer < UINT16_MAX);
    mojo8_require(r, c->lfsr != 0U && c->lfsr <= 0x7FFFU);
    mojo8_require(r, p->enabled || c->length == 0U);

    if (p->timer_period == 0U) {
        /* Not written since the last reset, so every field still has its reset value. */
        mojo8_require(r, !p->enabled && p->mode == MOJO8_NOISE_LONG && p->pan == MOJO8_PAN_CENTER);
        mojo8_require(r, !p->envelope.constant_volume && !p->envelope.loop);
        mojo8_require(r, p->envelope.volume_or_period == 0U && !p->envelope.restart);
        mojo8_require(r, !p->length_enabled && p->length_counter == 0U && !p->reload_length);
        mojo8_require(r, !c->envelope.start && c->envelope.divider == 0U);
        mojo8_require(r, c->envelope.decay == 0U && c->timer == 0U && c->lfsr == 1U);
    } else {
        mojo8_require(r, mojo8_noise_params_check(p) == MOJO8_OK);
    }
}

static void mojo8_read_dmc(mojo8_reader_t* r, mojo8_dmc_channel_t* c, size_t memory_size) {
    mojo8_dmc_play_t* p = &c->play;
    p->timer_period = mojo8_get_u16(r);
    p->sample_offset = mojo8_get_size(r);
    p->sample_length = mojo8_get_size(r);
    p->loop = mojo8_get_bool(r);
    p->irq_enabled = mojo8_get_bool(r);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);

    c->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    c->timer = mojo8_get_u32(r);
    c->position = mojo8_get_size(r);
    c->bit = mojo8_get_u8(r);
    c->shift = mojo8_get_u8(r);
    c->level = mojo8_get_u8(r);
    c->active = mojo8_get_bool(r);
    c->finish_pending = mojo8_get_bool(r);
    mojo8_require(r, mojo8_pan_is_valid(c->pan));
    mojo8_require(r, c->bit < 8U);
    mojo8_require(r, c->level <= MOJO8_AUDIO_MAX_DMC_LEVEL);
    mojo8_require(r, !c->finish_pending); /* Rendering never returns with a pending callback. */

    if (p->timer_period == 0U) {
        /* No sample was started since the last reset. */
        mojo8_require(r, p->sample_offset == 0U && p->sample_length == 0U);
        mojo8_require(r, !p->loop && !p->irq_enabled && p->pan == MOJO8_PAN_CENTER);
        mojo8_require(r, c->timer == 0U && c->position == 0U && c->bit == 0U && c->shift == 0U);
        mojo8_require(r, !c->active);
    } else {
        /* Starting a sample is the only way to change the period, and it resets the timer. */
        mojo8_require(r, mojo8_dmc_play_check(p, memory_size) == MOJO8_OK);
        mojo8_require(r, c->timer < p->timer_period);
        mojo8_require(r, c->position < p->sample_length);
    }
}

/*
 * Accepts exactly those histories that satisfy a closed invariant: it holds after a reset, and
 * mojo8_filter_run() preserves it for every mixer output. A loaded state therefore stays loadable
 * however long it runs, and the 64-bit filter arithmetic cannot overflow. docs/state-spec.md
 * derives the bounds. They need no rounding tolerance because the filter rounds toward zero.
 *
 * The ranges are checked first so that the products below fit in 64 bits.
 */
static bool mojo8_filter_state_is_valid(
    const mojo8_audio_state_t* a,
    const mojo8_filter_state_t* f,
    bool in_use
) {
    if (!in_use) {
        return f->hp_in == 0 && f->hp_out == 0 && f->lp_in == 0 && f->lp_out == 0;
    }

    const int64_t one = INT64_C(1) << MOJO8_COEFF_SHIFT;
    const int64_t peak = (int64_t)MOJO8_MAX_OUTPUT * MOJO8_FILTER_SCALE;
    if (f->hp_in < 0 || f->hp_in > peak || f->hp_in % MOJO8_FILTER_SCALE != 0 ||
        f->hp_out < -peak || f->hp_out > peak || f->lp_in != f->hp_out ||
        f->lp_out < -2 * peak || f->lp_out > 2 * peak) {
        return false;
    }

    /* What remains of each output without the contribution of the latest input. */
    const int64_t hp_rest = one * f->hp_out - a->high_pass.gain * f->hp_in;
    const int64_t lp_rest = one * f->lp_out - a->low_pass.gain * f->lp_in;
    const int64_t lp_gain = a->low_pass.gain;
    const int64_t lp_limit = (lp_gain > one - lp_gain ? lp_gain : one - lp_gain) * peak;
    return hp_rest >= -a->high_pass.gain * peak && hp_rest <= 0 && lp_rest >= -lp_limit &&
           lp_rest <= lp_limit;
}

static void mojo8_read_audio(mojo8_reader_t* r, mojo8_context_t* ctx, bool apply) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;

    /* Starting from a copy keeps everything that is not serialized, such as `muted`. */
    mojo8_audio_state_t a = ctx->audio;
    a.cycle_accum = mojo8_get_u32(r);
    a.frame_accum = mojo8_get_u32(r);
    a.frame_step = mojo8_get_u8(r);
    mojo8_require(r, a.cycle_accum < cfg->sample_rate);
    if (cfg->frame_seq_mode == MOJO8_AUDIO_FRAME_SEQ_OFF) {
        mojo8_require(r, a.frame_accum == 0U && a.frame_step == 0U);
    } else {
        const uint8_t steps = cfg->frame_seq_mode == MOJO8_AUDIO_FRAME_SEQ_5_STEP ? 5U : 4U;
        mojo8_require(r, a.frame_accum < cfg->clock_hz && a.frame_step < steps);
    }
    for (size_t i = 0U; i < MOJO8_AUDIO_MAX_BUSES; ++i) {
        a.filter[i].hp_in = mojo8_get_i64(r);
        a.filter[i].hp_out = mojo8_get_i64(r);
        a.filter[i].lp_in = mojo8_get_i64(r);
        a.filter[i].lp_out = mojo8_get_i64(r);
        const bool in_use = cfg->enable_filter && i < cfg->output_channels;
        mojo8_require(r, mojo8_filter_state_is_valid(&a, &a.filter[i], in_use));
    }
    if (apply) {
        ctx->audio = a;
    }

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_pulse_channel_t channel;
        mojo8_read_pulse(r, &channel);
        if (apply) {
            a.pulse[i] = channel;
        }
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_triangle_channel_t channel;
        mojo8_read_triangle(r, &channel);
        if (apply) {
            a.triangle[i] = channel;
        }
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_noise_channel_t channel;
        mojo8_read_noise(r, &channel);
        if (apply) {
            a.noise[i] = channel;
        }
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        mojo8_dmc_channel_t channel;
        mojo8_read_dmc(r, &channel, a.layout.dmc_memory_size);
        if (apply) {
            a.dmc[i] = channel;
        }
    }
    mojo8_read_bytes(r, a.dmc_memory, a.layout.dmc_memory_size, UINT8_MAX + 1U, apply);
}

/* Returns whether the payload is valid. Writes to `ctx` only if `apply` is true. */
static bool mojo8_read_payload(const uint8_t* payload, mojo8_context_t* ctx, bool apply) {
    mojo8_reader_t r;
    r.in = payload;
    r.ok = true;
    const uint64_t frame_count = mojo8_get_u64(&r);
    if (apply) {
        ctx->frame_count = frame_count;
    }
    mojo8_read_video(&r, ctx, apply);
    mojo8_read_audio(&r, ctx, apply);
    return r.ok;
}

mojo8_status_t mojo8_state_load(
    mojo8_context_t* ctx,
    const void* data,
    size_t size
) {
    if (ctx == NULL || data == NULL || ctx->video.rendering || ctx->audio.rendering) {
        return MOJO8_ERR_INVALID_ARG;
    }

    /* A wrong magic is reported even if the rest of the header is missing. */
    const uint8_t* const bytes = (const uint8_t*)data;
    if (size < MOJO8_STATE_MAGIC_SIZE) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }
    if (memcmp(bytes, mojo8_state_magic, MOJO8_STATE_MAGIC_SIZE) != 0) {
        return MOJO8_ERR_INVALID_STATE;
    }
    if (size < MOJO8_STATE_HEADER_SIZE) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    mojo8_reader_t header;
    header.in = bytes + MOJO8_STATE_MAGIC_SIZE;
    header.ok = true;
    const uint32_t version = mojo8_get_u32(&header);
    const uint64_t total_size = mojo8_get_u64(&header);
    const uint32_t crc = mojo8_get_u32(&header);
    if (version != MOJO8_STATE_VERSION) {
        return MOJO8_ERR_UNSUPPORTED_VERSION;
    }
    if (total_size < MOJO8_STATE_HEADER_SIZE) {
        return MOJO8_ERR_INVALID_STATE;
    }
    if (size < total_size) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }
    if (crc != mojo8_state_crc(bytes, (size_t)total_size)) {
        return MOJO8_ERR_INVALID_STATE;
    }

    /* Checking the size first guarantees that the config and the payload are fully present. */
    if (total_size != mojo8_state_size(ctx)) {
        return MOJO8_ERR_CONFIG_MISMATCH;
    }
    uint8_t config[MOJO8_STATE_CONFIG_SIZE];
    uint8_t* config_end = config;
    mojo8_write_config(&config_end, &ctx->config);
    if (memcmp(bytes + MOJO8_STATE_HEADER_SIZE, config, sizeof(config)) != 0) {
        return MOJO8_ERR_CONFIG_MISMATCH;
    }

    const uint8_t* payload = bytes + MOJO8_STATE_HEADER_SIZE + MOJO8_STATE_CONFIG_SIZE;
    /*
     * For atomicity, validation must depend only on the unchanged input, the config and constants
     * derived from it. The apply pass must have no new failure conditions once writes begin.
     */
    if (!mojo8_read_payload(payload, ctx, false)) {
        return MOJO8_ERR_INVALID_STATE;
    }
    (void)mojo8_read_payload(payload, ctx, true);
    return MOJO8_OK;
}

/* Keep the internal macros out of the including file. */
#undef MOJO8_INTERNAL
#undef MOJO8_MAX_SCREEN_DIMENSION
#undef MOJO8_AUDIO_MAX_BUSES
#undef MOJO8_MAX_VOLUME
#undef MOJO8_MAX_LINEAR_RELOAD
#undef MOJO8_MAX_OUTPUT
#undef MOJO8_COEFF_SHIFT
#undef MOJO8_FILTER_SCALE
#undef MOJO8_VERSION_STR_IMPL
#undef MOJO8_VERSION_STR
#undef MOJO8_SPRITE_FLAGS_ALL
#undef MOJO8_PULSE_MIN_AUDIBLE_PERIOD
#undef MOJO8_TRIANGLE_MIN_RUNNING_PERIOD
#undef MOJO8_TRIANGLE_RESET_STEP
#undef MOJO8_FRAME_SEQ_HZ
#undef MOJO8_CURVE_SHIFT
#undef MOJO8_PI_Q28
#undef MOJO8_HIGH_PASS_HZ
#undef MOJO8_LOW_PASS_HZ
#undef MOJO8_STATE_VERSION
#undef MOJO8_STATE_MAGIC_SIZE
#undef MOJO8_STATE_CRC_OFFSET
#undef MOJO8_STATE_HEADER_SIZE
#undef MOJO8_STATE_CONFIG_SIZE
#undef MOJO8_STATE_CONTEXT_SIZE
#undef MOJO8_STATE_VIDEO_REGISTERS_SIZE
#undef MOJO8_STATE_SPRITE_SIZE
#undef MOJO8_STATE_AUDIO_GLOBALS_SIZE
#undef MOJO8_STATE_PULSE_SIZE
#undef MOJO8_STATE_TRIANGLE_SIZE
#undef MOJO8_STATE_NOISE_SIZE
#undef MOJO8_STATE_DMC_SIZE
#undef MOJO8_STATE_FIXED_SIZE

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_IMPLEMENTATION_INCLUDED */
#endif /* MOJO8_IMPLEMENTATION */
