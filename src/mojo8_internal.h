#ifndef MOJO8_INTERNAL_H
#define MOJO8_INTERNAL_H

#include "mojo8/mojo8.h"

/* Marks functions shared between the source files. The single-header build makes them static. */
#ifndef MOJO8_INTERNAL
#  define MOJO8_INTERNAL
#endif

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

#endif /* MOJO8_INTERNAL_H */
