#ifdef MOJO8_USE_SINGLE_HEADER
#  include "mojo8.h"
#else
#  include "mojo8/mojo8.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                               \
    do {                                                                          \
        if (!(expr)) {                                                            \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #expr);     \
            exit(EXIT_FAILURE);                                                   \
        }                                                                         \
    } while (0)

static mojo8_config_t make_config(uint16_t width, uint16_t height, uint16_t colors) {
    return (mojo8_config_t){
        .video = {
            .width = width, .height = height,
            .tile_width = 8U, .tile_height = 8U,
            .attribute_cell_width = 16U, .attribute_cell_height = 16U,
            .palette_size = colors, .colors_per_palette = (colors < 4U) ? 1U : 4U,
            .bg_palette_count = 4U, .obj_palette_count = 4U,
            .pattern_table_count = 2U, .tiles_per_pattern_table = 256U,
            .nametable_count = 2U,
            .max_sprites = 64U, .max_sprites_per_scanline = 8U,
        },
        .audio = {
            .sample_rate = 44100U, .clock_hz = 1789773U, .output_channels = 2U,
            .pulse_channels = 2U, .triangle_channels = 1U, .noise_channels = 1U,
            .dmc_channels = 1U, .dmc_memory_bytes = 4096U,
            .mixer = MOJO8_AUDIO_MIXER_NES_NONLINEAR,
            .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_4_STEP, .enable_filter = true,
        },
    };
}

typedef struct {
    size_t allocations;
    size_t frees;
    size_t active_allocs;
    size_t fail_at;
} allocation_log_t;

static void* test_alloc(size_t size, void* user_data) {
    allocation_log_t* log = user_data;
    CHECK(size != 0U);
    if (log->allocations++ == log->fail_at) {
        return NULL;
    }
    void* ptr = malloc(size);
    CHECK(ptr != NULL);
    ++log->active_allocs;
    return ptr;
}

static void test_free(void* ptr, void* user_data) {
    allocation_log_t* log = user_data;
    CHECK(ptr != NULL && log->active_allocs != 0U);
    --log->active_allocs;
    ++log->frees;
    free(ptr);
}

static void test_validation(void) {
    mojo8_config_t cfg = make_config(256U, 240U, 64U);
    CHECK(mojo8_config_validate(NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_config_validate(&cfg) == MOJO8_OK);
    cfg.allocator.alloc = test_alloc;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_ERR_INVALID_ARG);
    cfg.allocator.alloc = NULL;
    cfg.allocator.free = test_free;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_ERR_INVALID_ARG);
    cfg.allocator.free = NULL;

    /* Change one field at a time so unrelated failures cannot mask a missing check. */
#define CHECK_INVALID(field, value)                                             \
    do {                                                                        \
        mojo8_config_t invalid = cfg;                                           \
        invalid.field = (value);                                                \
        CHECK(mojo8_config_validate(&invalid) == MOJO8_ERR_INVALID_CONFIG);      \
    } while (0)

    CHECK_INVALID(video.width, 0U);
    CHECK_INVALID(video.height, 0U);
    CHECK_INVALID(video.width, 1032U);
    CHECK_INVALID(video.height, 1032U);
    CHECK_INVALID(video.width, 255U);
    CHECK_INVALID(video.height, 239U);
    CHECK_INVALID(video.tile_width, 0U);
    CHECK_INVALID(video.tile_height, 0U);
    CHECK_INVALID(video.attribute_cell_width, 0U);
    CHECK_INVALID(video.attribute_cell_height, 0U);
    CHECK_INVALID(video.palette_size, 0U);
    CHECK_INVALID(video.palette_size, MOJO8_MAX_PALETTE_SIZE + 1U);
    CHECK_INVALID(video.colors_per_palette, 0U);
    CHECK_INVALID(video.colors_per_palette, 65U);
    CHECK_INVALID(video.bg_palette_count, 0U);
    CHECK_INVALID(video.obj_palette_count, 0U);
    CHECK_INVALID(video.pattern_table_count, 0U);
    CHECK_INVALID(video.tiles_per_pattern_table, 0U);
    CHECK_INVALID(video.nametable_count, 0U);
    CHECK_INVALID(video.nametable_count, 5U);
    CHECK_INVALID(video.max_sprites_per_scanline, 0U);
    CHECK_INVALID(audio.sample_rate, 7999U);
    CHECK_INVALID(audio.sample_rate, 192001U);
    CHECK_INVALID(audio.output_channels, 0U);
    CHECK_INVALID(audio.output_channels, 3U);
    CHECK_INVALID(audio.clock_hz, 0U);
    CHECK_INVALID(audio.clock_hz, 44099U);
    CHECK_INVALID(audio.clock_hz, 50000001U);
    CHECK_INVALID(audio.mixer, (mojo8_audio_mixer_t)2);
    CHECK_INVALID(audio.frame_seq_mode, (mojo8_audio_frame_seq_mode_t)3);
    CHECK_INVALID(audio.dmc_memory_bytes, SIZE_MAX);
#undef CHECK_INVALID

    cfg = make_config(1024U, 1024U, 256U);
    cfg.audio.sample_rate = 8000U;
    cfg.audio.pulse_channels = 0U;
    cfg.audio.clock_hz = cfg.audio.sample_rate;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_OK);
    cfg.audio.sample_rate = 192000U;
    cfg.audio.clock_hz = 50000000U;
    cfg.audio.pulse_channels = UINT8_MAX;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_OK);

    /* The largest possible pattern allocation overflows 32-bit size_t only.
     * Validate without trying to allocate a terabyte on 64-bit hosts. */
    cfg = make_config(255U, 255U, 64U);
    cfg.video.tile_width = UINT8_MAX;
    cfg.video.tile_height = UINT8_MAX;
    cfg.video.tiles_per_pattern_table = UINT16_MAX;
    cfg.video.pattern_table_count = UINT8_MAX;
    const uint64_t bytes = (uint64_t)UINT8_MAX * UINT8_MAX * UINT16_MAX * UINT8_MAX;
    CHECK(mojo8_config_validate(&cfg) ==
          (bytes > SIZE_MAX ? MOJO8_ERR_INVALID_CONFIG : MOJO8_OK));
}

static mojo8_context_t* create_context(const mojo8_config_t* cfg) {
    mojo8_context_t* ctx = NULL;
    CHECK(mojo8_create(cfg, &ctx) == MOJO8_OK);
    CHECK(ctx != NULL);
    return ctx;
}

static void test_lifecycle(void) {
    allocation_log_t log = {.fail_at = SIZE_MAX};
    mojo8_config_t cfg = make_config(256U, 240U, 64U);
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &log};
    mojo8_context_t* ctx = NULL;
    CHECK(mojo8_create(NULL, &ctx) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_create(&cfg, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_reset(NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_step_frame(NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_get_config(NULL) == NULL);
    CHECK(mojo8_get_frame_count(NULL) == 0U);
    mojo8_destroy(NULL);

    cfg.video.width = 0U;
    CHECK(mojo8_create(&cfg, &ctx) == MOJO8_ERR_INVALID_CONFIG);
    CHECK(ctx == NULL && log.allocations == 0U);
    cfg.video.width = 256U;
    ctx = create_context(&cfg);
    const size_t steps = log.allocations;
    /* Context, six VRAM buffers, four channel arrays and DMC sample RAM. */
    CHECK(steps == 1U + 6U + 4U + 1U && log.active_allocs == steps && log.frees == 0U);

    /* Compare fields individually because structure padding is unspecified. */
    const mojo8_config_t* saved = mojo8_get_config(ctx);
    CHECK(saved != NULL && saved != &cfg);
#define CHECK_FIELD(field) CHECK(saved->field == cfg.field)
    CHECK_FIELD(video.width);
    CHECK_FIELD(video.height);
    CHECK_FIELD(video.tile_width);
    CHECK_FIELD(video.tile_height);
    CHECK_FIELD(video.attribute_cell_width);
    CHECK_FIELD(video.attribute_cell_height);
    CHECK_FIELD(video.palette_size);
    CHECK_FIELD(video.bg_palette_count);
    CHECK_FIELD(video.obj_palette_count);
    CHECK_FIELD(video.colors_per_palette);
    CHECK_FIELD(video.pattern_table_count);
    CHECK_FIELD(video.tiles_per_pattern_table);
    CHECK_FIELD(video.nametable_count);
    CHECK_FIELD(video.on_scanline);
    CHECK_FIELD(video.on_sprite0_hit);
    CHECK_FIELD(video.callback_user_data);
    CHECK_FIELD(video.max_sprites);
    CHECK_FIELD(video.max_sprites_per_scanline);
    CHECK_FIELD(audio.sample_rate);
    CHECK_FIELD(audio.clock_hz);
    CHECK_FIELD(audio.output_channels);
    CHECK_FIELD(audio.pulse_channels);
    CHECK_FIELD(audio.triangle_channels);
    CHECK_FIELD(audio.noise_channels);
    CHECK_FIELD(audio.dmc_channels);
    CHECK_FIELD(audio.dmc_memory_bytes);
    CHECK_FIELD(audio.mixer);
    CHECK_FIELD(audio.frame_seq_mode);
    CHECK_FIELD(audio.enable_filter);
    CHECK_FIELD(audio.on_dmc_finish);
    CHECK_FIELD(audio.callback_user_data);
    CHECK_FIELD(allocator.alloc);
    CHECK_FIELD(allocator.free);
    CHECK_FIELD(allocator.user_data);
#undef CHECK_FIELD

    CHECK(mojo8_get_frame_count(ctx) == 0U);
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 1U);
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 2U);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 0U);
    uint8_t frame[256 * 240];
    CHECK(mojo8_video_render(ctx, frame, 256U) == MOJO8_OK);
    int16_t pcm[512];
    CHECK(mojo8_audio_render(ctx, pcm, 256U) == MOJO8_OK);
    CHECK(log.allocations == steps && log.frees == 0U);
    mojo8_destroy(ctx);
    CHECK(log.frees == steps && log.active_allocs == 0U);

    for (size_t i = 0U; i < steps; ++i) {
        log = (allocation_log_t){.fail_at = i};
        ctx = NULL;
        CHECK(mojo8_create(&cfg, &ctx) == MOJO8_ERR_OUT_OF_MEMORY);
        CHECK(ctx == NULL && log.allocations == i + 1U);
        CHECK(log.frees == i && log.active_allocs == 0U);
    }
}

static void solid_tile(mojo8_context_t* ctx, uint8_t table, uint16_t tile, uint8_t value) {
    uint8_t pixels[64];
    memset(pixels, value, sizeof(pixels));
    CHECK(mojo8_video_set_pattern_tile(ctx, table, tile, pixels, sizeof(pixels)) == MOJO8_OK);
}

static void put_sprite(mojo8_context_t* ctx, uint16_t index, uint16_t x, uint16_t y,
                       uint16_t tile, uint8_t flags) {
    const mojo8_sprite_t sprite = {.x = x, .y = y, .tile_index = tile, .flags = flags};
    CHECK(mojo8_video_set_sprite(ctx, index, &sprite) == MOJO8_OK);
}

static void load_scene(mojo8_context_t* ctx) {
    const mojo8_video_config_t* v = &mojo8_get_config(ctx)->video;
    const uint8_t bg[16] = {0U, 1U};
    const uint8_t obj[16] = {0U, 2U};
    CHECK(v->colors_per_palette <= sizeof(bg));
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, bg, v->colors_per_palette) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, obj, v->colors_per_palette) == MOJO8_OK);
    CHECK(mojo8_video_set_backdrop_color(ctx, (uint8_t)(v->palette_size - 1U)) == MOJO8_OK);
    solid_tile(ctx, 0U, 0U, 1U);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 1U, 0U, 1U) == MOJO8_OK);
    put_sprite(ctx, 0U, 0U, 0U, 0U, 0U);
}

static void test_video(mojo8_config_t cfg) {
    const uint16_t width = cfg.video.width;
    const uint16_t height = cfg.video.height;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_OK);
    mojo8_context_t* a = create_context(&cfg);
    mojo8_context_t* b = create_context(&cfg);
    uint16_t w = 0U;
    uint16_t h = 0U;
    CHECK(mojo8_video_get_size(NULL, &w, &h) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_size(a, NULL, &h) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_size(a, &w, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_size(a, &w, &h) == MOJO8_OK);
    CHECK(w == width && h == height);

    const size_t stride = (size_t)width + 7U;
    const size_t padded_size = stride * height;
    const size_t packed_size = (size_t)width * height;
    uint8_t* padded = malloc(padded_size);
    uint8_t* packed = malloc(packed_size);
    CHECK(padded != NULL && packed != NULL);
    CHECK(mojo8_video_render(NULL, padded, stride) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_render(a, NULL, stride) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_render(a, padded, width - 1U) == MOJO8_ERR_BUFFER_TOO_SMALL);

    for (unsigned frame = 0U; frame < 5U; ++frame) {
        if (frame == 1U && cfg.video.palette_size > 1U) {
            load_scene(a);
            load_scene(b);
        }
        CHECK(mojo8_video_set_bg_scroll(a, frame, 0U) == MOJO8_OK);
        CHECK(mojo8_video_set_bg_scroll(b, frame, 0U) == MOJO8_OK);
        memset(padded, 0xAA, padded_size);
        memset(packed, 0x55, packed_size);
        CHECK(mojo8_video_render(a, padded, stride) == MOJO8_OK);
        CHECK(mojo8_video_render(b, packed, width) == MOJO8_OK);
        CHECK(mojo8_get_frame_count(a) == frame && mojo8_get_frame_count(b) == frame);
        if (frame == 0U || cfg.video.palette_size == 1U) {
            for (size_t i = 0U; i < packed_size; ++i) {
                CHECK(packed[i] == 0U);
            }
        } else {
            CHECK(packed[0] == 2U && packed[8] == cfg.video.palette_size - 1U);
            CHECK(packed[16U - frame] == 1U);
            CHECK(packed[15U - frame] == cfg.video.palette_size - 1U);
        }
        for (size_t y = 0U; y < height; ++y) {
            const uint8_t* row = padded + y * stride;
            CHECK(memcmp(row, packed + y * width, width) == 0);
            for (size_t x = width; x < stride; ++x) {
                CHECK(row[x] == 0xAAU);
            }
        }
        CHECK(mojo8_step_frame(a) == MOJO8_OK);
        CHECK(mojo8_step_frame(b) == MOJO8_OK);
    }
    free(packed);
    free(padded);
    mojo8_destroy(a);
    mojo8_destroy(b);
}

static void test_video_configs(void) {
    test_video(make_config(256U, 240U, 64U));
    test_video(make_config(64U, 64U, 1U));
    test_video(make_config(256U, 192U, 256U));

    mojo8_config_t cfg = make_config(160U, 144U, 4U);
    cfg.video.attribute_cell_width = 8U;
    cfg.video.attribute_cell_height = 8U;
    cfg.video.bg_palette_count = 1U;
    cfg.video.obj_palette_count = 2U;
    cfg.video.pattern_table_count = 1U;
    cfg.video.nametable_count = 1U;
    cfg.video.max_sprites = 40U;
    cfg.video.max_sprites_per_scanline = 10U;
    cfg.audio.triangle_channels = 0U;
    cfg.audio.dmc_channels = 0U;
    cfg.audio.dmc_memory_bytes = 0U;
    cfg.audio.clock_hz = 4194304U;
    cfg.audio.mixer = MOJO8_AUDIO_MIXER_LINEAR;
    test_video(cfg);

    cfg.video.width = 256U;
    cfg.video.height = 192U;
    cfg.video.palette_size = 64U;
    cfg.video.colors_per_palette = 16U;
    cfg.video.obj_palette_count = 1U;
    cfg.video.tiles_per_pattern_table = 512U;
    cfg.video.max_sprites = 64U;
    cfg.video.max_sprites_per_scanline = 8U;
    cfg.audio.clock_hz = 3579545U;
    cfg.audio.frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_OFF;
    cfg.audio.pulse_channels = 3U;
    test_video(cfg);
}

static void test_minimal(void) {
    mojo8_config_t cfg = make_config(1U, 1U, 1U);
    cfg.video = (mojo8_video_config_t){
        .width = 1U, .height = 1U, .tile_width = 1U, .tile_height = 1U,
        .attribute_cell_width = 1U, .attribute_cell_height = 1U,
        .palette_size = 1U, .colors_per_palette = 1U, .bg_palette_count = 1U,
        .pattern_table_count = 1U, .tiles_per_pattern_table = 1U, .nametable_count = 1U,
    };
    cfg.audio = (mojo8_audio_config_t){
        .sample_rate = 8000U, .clock_hz = 8000U, .output_channels = 1U,
        .mixer = MOJO8_AUDIO_MIXER_LINEAR,
    };
    allocation_log_t log = {.fail_at = SIZE_MAX};
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &log};
    mojo8_context_t* ctx = create_context(&cfg);
    CHECK(log.allocations == 5U);
    int16_t sample = 1;
    CHECK(mojo8_audio_render(ctx, &sample, 1U) == MOJO8_OK && sample == 0);
    uint8_t pixel = 0U;
    const mojo8_sprite_t sprite = {0};
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 0U, &pixel, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, &pixel, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, &pixel, 1U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_sprite(ctx, 0U, &sprite) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_clear_sprites(ctx) == MOJO8_OK);
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_HORIZONTAL) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_VERTICAL) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_FOUR_SCREEN) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_scroll(ctx, UINT32_MAX, UINT32_MAX) == MOJO8_OK);
    pixel = 1U;
    CHECK(mojo8_video_render(ctx, &pixel, 1U) == MOJO8_OK && pixel == 0U);
    mojo8_destroy(ctx);
    CHECK(log.active_allocs == 0U && log.allocations == log.frees);
}

/* Small scene with distinct output ranges for backdrop, BG and OBJ pixels.
 * Palette entry zero is deliberately different from the backdrop. */
enum { WIDTH = 24, HEIGHT = 16, BACKDROP = 7, BG = 11, OBJ = 21 };
static const uint8_t bg_colors[] = {8U, BG, 12U, 13U};
static const uint8_t obj_colors[] = {9U, OBJ, 22U, 23U};

static mojo8_config_t scene_config(void) {
    mojo8_config_t cfg = make_config(WIDTH, HEIGHT, 32U);
    cfg.video.tiles_per_pattern_table = 5U;
    cfg.video.attribute_cell_width = 10U;
    cfg.video.attribute_cell_height = 9U;
    cfg.video.max_sprites = 4U;
    cfg.video.max_sprites_per_scanline = 3U;
    return cfg;
}

static mojo8_context_t* create_scene(const mojo8_config_t* cfg) {
    mojo8_context_t* ctx = create_context(cfg);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, bg_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, obj_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_backdrop_color(ctx, BACKDROP) == MOJO8_OK);
    solid_tile(ctx, 0U, 1U, 1U);
    solid_tile(ctx, 0U, 2U, 2U);
    solid_tile(ctx, 0U, 3U, 3U);
    return ctx;
}

static void check_status(mojo8_context_t* ctx, bool hit, bool overflow) {
    mojo8_video_status_t status;
    CHECK(mojo8_video_get_status(ctx, &status) == MOJO8_OK);
    CHECK(status.sprite_0_hit == hit && status.sprite_overflow == overflow);
}

static void test_vram(void) {
    const mojo8_config_t cfg = scene_config();
    mojo8_context_t* ctx = create_scene(&cfg);
    uint16_t tc, tr, bc, br;
    CHECK(mojo8_video_get_nametable_size(NULL, &tc, &tr, &bc, &br) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_nametable_size(ctx, &tc, &tr, &bc, &br) == MOJO8_OK);
    CHECK(tc == 3U && tr == 2U && bc == 3U && br == 2U);
    tc = tr = bc = br = 0U;
    CHECK(mojo8_video_get_nametable_size(ctx, &tc, NULL, NULL, &br) == MOJO8_OK);
    CHECK(tc == 3U && br == 2U);
    CHECK(mojo8_video_get_nametable_size(ctx, NULL, &tr, &bc, NULL) == MOJO8_OK);
    CHECK(tr == 2U && bc == 3U);
    CHECK(mojo8_video_get_nametable_size(ctx, NULL, NULL, NULL, NULL) == MOJO8_OK);

    const uint16_t tiles[] = {1U, 2U, 3U, 3U, 1U, 0U};
    const uint8_t blocks[] = {0U, 1U, 0U, 1U, 0U, 0U};
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, tiles, 6U) == MOJO8_OK);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 0U, blocks, 6U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_palette(ctx, 1U, obj_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 2U, 1U, 2U) == MOJO8_OK);
    CHECK(mojo8_video_set_nametable_block(ctx, 0U, 2U, 1U, 1U) == MOJO8_OK);
    uint8_t before[WIDTH * HEIGHT], after[WIDTH * HEIGHT];
    CHECK(mojo8_video_render(ctx, before, WIDTH) == MOJO8_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            const uint8_t* palette = (y < 9U) == (x >= 10U && x < 20U) ? obj_colors : bg_colors;
            const uint16_t tile = y >= 8U && x >= 16U ? 2U : tiles[y / 8U * 3U + x / 8U];
            CHECK(before[y * WIDTH + x] == palette[tile]);
        }
    }

    /* Fail at the final element, after valid entries which would change the frame. */
    uint8_t pixels[64] = {0};
    pixels[63] = 4U;
    const uint8_t bad_colors[] = {1U, 2U, 3U, 32U};
    const uint16_t bad_tiles[] = {0U, 0U, 0U, 0U, 0U, 5U};
    const uint8_t bad_blocks[] = {1U, 0U, 1U, 0U, 0U, 4U};
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 1U, NULL, 64U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 1U, pixels, 63U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 1U, pixels, 64U) == MOJO8_ERR_OUT_OF_RANGE);
    pixels[63] = 0U;
    CHECK(mojo8_video_set_pattern_tile(ctx, 2U, 1U, pixels, 64U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 5U, pixels, 64U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, NULL, 4U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, bad_colors, 3U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, bad_colors, 4U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_bg_palette(ctx, 4U, bg_colors, 4U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_tile(ctx, 2U, 0U, 0U, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, tc, 0U, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, tr, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, 0U, 5U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_block(ctx, 2U, 0U, 0U, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_block(ctx, 0U, bc, 0U, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_block(ctx, 0U, 0U, br, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_nametable_block(ctx, 0U, 0U, 0U, 4U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, NULL, 6U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, bad_tiles, 5U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_nametable_tiles(ctx, 2U, tiles, 6U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, bad_tiles, 6U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 0U, NULL, 6U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 0U, bad_blocks, 5U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 2U, blocks, 6U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 0U, bad_blocks, 6U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_render(ctx, after, WIDTH) == MOJO8_OK);
    CHECK(memcmp(before, after, sizeof(before)) == 0);

    CHECK(mojo8_video_set_bg_pattern_table(ctx, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_pattern_table(ctx, 2U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_backdrop_color(ctx, 32U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, NULL, 4U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, bad_colors, 3U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_obj_palette(ctx, 4U, obj_colors, 4U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, bad_colors, 4U) == MOJO8_ERR_OUT_OF_RANGE);
    put_sprite(ctx, 0U, 0U, 0U, 1U, 0U);
    put_sprite(ctx, 1U, 8U, 0U, 0U, 0U);
    CHECK(mojo8_video_render(ctx, after, WIDTH) == MOJO8_OK);
    CHECK(after[0] == OBJ && after[8] == BACKDROP && after[16] == BACKDROP);
    mojo8_destroy(ctx);
}

/* The nametable displays every tile. Check both tables to catch stray writes. */
static void check_pattern_tables(mojo8_context_t* bulk, mojo8_context_t* single) {
    uint8_t actual[WIDTH * HEIGHT], expected[WIDTH * HEIGHT];
    for (uint8_t table = 0U; table < 2U; ++table) {
        CHECK(mojo8_video_set_bg_pattern_table(bulk, table) == MOJO8_OK);
        CHECK(mojo8_video_set_bg_pattern_table(single, table) == MOJO8_OK);
        CHECK(mojo8_video_render(bulk, actual, WIDTH) == MOJO8_OK);
        CHECK(mojo8_video_render(single, expected, WIDTH) == MOJO8_OK);
        CHECK(memcmp(actual, expected, sizeof(actual)) == 0);
    }
}

static void test_pattern_tiles(void) {
    mojo8_config_t cfg = scene_config();
    cfg.video.tile_width = 6U; /* Non-square tiles, four per row. */
    enum { tile_pixels = 6 * 8, tiles = 5 };
    const uint16_t map[] = {0U, 1U, 2U, 3U, 4U, 3U, 2U, 1U};
    mojo8_context_t* bulk = create_context(&cfg);
    mojo8_context_t* single = create_context(&cfg);
    CHECK(mojo8_video_set_bg_palette(bulk, 0U, bg_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_palette(single, 0U, bg_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_write_nametable_tiles(bulk, 0U, map, 8U) == MOJO8_OK);
    CHECK(mojo8_video_write_nametable_tiles(single, 0U, map, 8U) == MOJO8_OK);

    /* Replace a whole table, its last tile, then a slice between untouched neighbors. */
    const struct { uint16_t start, count; } writes[] = {{0U, tiles}, {4U, 1U}, {1U, 3U}};
    uint8_t pixels[tiles * tile_pixels];
    for (size_t w = 0; w < sizeof(writes) / sizeof(writes[0]); ++w) {
        for (size_t i = 0; i < sizeof(pixels); ++i) {
            pixels[i] = (uint8_t)((i + i / tile_pixels + i / 7U + w) % 4U);
        }
        const uint16_t start = writes[w].start, count = writes[w].count;
        CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, start, pixels, count) == MOJO8_OK);
        for (uint16_t i = 0; i < count; ++i) {
            CHECK(mojo8_video_set_pattern_tile(single, 1U, (uint16_t)(start + i),
                                               pixels + i * tile_pixels, tile_pixels) == MOJO8_OK);
        }
        check_pattern_tables(bulk, single);
    }

    CHECK(mojo8_video_write_pattern_tiles(NULL, 0U, 0U, NULL, 0U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, 2U, NULL, 0U) == MOJO8_OK);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, 2U, pixels, 0U) == MOJO8_OK);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, tiles, NULL, 0U) == MOJO8_OK);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, 6U, NULL, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 2U, 0U, NULL, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 2U, 0U, pixels, 1U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 0U, tiles, pixels, 1U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 0U, 6U, pixels, 1U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 0U, 4U, pixels, 2U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, 1U, pixels, SIZE_MAX) ==
          MOJO8_ERR_OUT_OF_RANGE);
    check_pattern_tables(bulk, single);

    memset(pixels, 3, sizeof(pixels));
    pixels[sizeof(pixels) - 1U] = cfg.video.colors_per_palette;
    CHECK(mojo8_video_write_pattern_tiles(bulk, 1U, 0U, pixels, tiles) == MOJO8_ERR_OUT_OF_RANGE);
    check_pattern_tables(bulk, single);
    mojo8_destroy(single);
    mojo8_destroy(bulk);
}

static void check_pattern_readback(const mojo8_context_t* ctx, const uint8_t* expected) {
    const mojo8_video_config_t* cfg = &mojo8_get_config(ctx)->video;
    uint8_t pixels[64];
    for (uint8_t table = 0; table < cfg->pattern_table_count; ++table) {
        for (uint16_t tile = 0; tile < cfg->tiles_per_pattern_table; ++tile) {
            memset(pixels, 0xFF, sizeof(pixels));
            CHECK(mojo8_video_get_pattern_tile(ctx, table, tile, pixels, sizeof(pixels)) == MOJO8_OK);
            CHECK(memcmp(pixels, expected, sizeof(pixels)) == 0);
            expected += sizeof(pixels);
        }
    }
}

static void test_pattern_tile_inspection(void) {
    const mojo8_config_t cfg = scene_config();
    mojo8_context_t* ctx = create_context(&cfg);
    uint8_t expected[2 * 5 * 64] = {0};
    uint8_t pixels[3 * 64];
    /* Different slices in each table, including the last tile of table 1. */
    for (uint8_t table = 0; table < 2U; ++table) {
        const uint16_t start = (uint16_t)(table + 1U);
        for (size_t i = 0; i < sizeof(pixels); ++i) {
            pixels[i] = (uint8_t)((i + i / 7U + i / 64U + table) % 4U);
        }
        CHECK(mojo8_video_write_pattern_tiles(ctx, table, start, pixels, 3U) == MOJO8_OK);
        memcpy(expected + (table * 5U + start) * 64U, pixels, sizeof(pixels));
        check_pattern_readback(ctx, expected);
    }

    /* Only the last pixel is invalid. Even the first two tiles must remain intact. */
    memset(pixels, 3, sizeof(pixels));
    pixels[sizeof(pixels) - 1U] = cfg.video.colors_per_palette;
    CHECK(mojo8_video_write_pattern_tiles(ctx, 1U, 2U, pixels, 3U) == MOJO8_ERR_OUT_OF_RANGE);
    check_pattern_readback(ctx, expected);
    mojo8_destroy(ctx);
}

static void upload_on_scanline(mojo8_context_t* ctx, uint16_t y, void* user_data) {
    (void)user_data;
    if (y == 5U) {
        uint8_t pixels[2 * 64];
        memset(pixels, 2, 64U);
        memset(pixels + 64, 3, 64U);
        CHECK(mojo8_video_write_pattern_tiles(ctx, 0U, 1U, pixels, 2U) == MOJO8_OK);
    }
}

static void test_pattern_scanline(void) {
    mojo8_config_t cfg = scene_config();
    cfg.video.on_scanline = upload_on_scanline;
    mojo8_context_t* ctx = create_scene(&cfg);
    const uint16_t map[] = {1U, 2U, 1U, 1U, 2U, 1U};
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, map, 6U) == MOJO8_OK);
    uint8_t frame[WIDTH * HEIGHT];
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            const unsigned color = map[x / 8U] + (y < 5U ? 0U : 1U);
            CHECK(frame[y * WIDTH + x] == bg_colors[color]);
        }
    }
    mojo8_destroy(ctx);
}

static void test_mirroring(void) {
    mojo8_config_t cfg = scene_config();
    cfg.video.nametable_count = 3U;
    mojo8_context_t* ctx = create_context(&cfg);
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_FOUR_SCREEN) == MOJO8_ERR_OUT_OF_RANGE);
    mojo8_destroy(ctx);

    /* Both dimensions are non-powers of two so premature uint32_t wrap is visible. */
    cfg.video.nametable_count = 4U;
    cfg.video.height = 24U;
    ctx = create_scene(&cfg);
    uint8_t frame[24 * 24];
    for (uint8_t nt = 0U; nt < 4U; ++nt) {
        uint16_t tiles[9];
        for (size_t i = 0U; i < 9U; ++i) {
            tiles[i] = nt;
        }
        CHECK(mojo8_video_write_nametable_tiles(ctx, nt, tiles, 9U) == MOJO8_OK);
    }
    static const struct {
        mojo8_mirroring_t mode;
        uint8_t quadrant[4];
    } cases[] = {
        {MOJO8_MIRROR_HORIZONTAL, {BACKDROP, BACKDROP, BG, BG}},
        {MOJO8_MIRROR_VERTICAL, {BACKDROP, BG, BACKDROP, BG}},
        {MOJO8_MIRROR_SINGLE, {BACKDROP, BACKDROP, BACKDROP, BACKDROP}},
        {MOJO8_MIRROR_FOUR_SCREEN, {BACKDROP, BG, 12U, 13U}},
    };
    for (size_t m = 0; m < sizeof(cases) / sizeof(cases[0]); ++m) {
        CHECK(mojo8_video_set_mirroring(ctx, cases[m].mode) == MOJO8_OK);
        CHECK(mojo8_video_set_mirroring(ctx, (mojo8_mirroring_t)4) == MOJO8_ERR_INVALID_ARG);
        for (uint32_t q = 0U; q < 4U; ++q) {
            CHECK(mojo8_video_set_bg_scroll(ctx, q % 2U * 24U, q / 2U * 24U) == MOJO8_OK);
            CHECK(mojo8_video_render(ctx, frame, 24U) == MOJO8_OK);
            for (size_t i = 0U; i < sizeof(frame); ++i) {
                CHECK(frame[i] == cases[m].quadrant[q]);
            }
        }
    }

    /* UINT32_MAX % 48 = 15. Starting at (15, 13) crosses into the
     * right half at x = 9 and the lower half at y = 11. */
    CHECK(mojo8_video_set_bg_scroll(ctx, UINT32_MAX, UINT32_MAX - 2U) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, 24U) == MOJO8_OK);
    for (size_t y = 0; y < 24U; ++y) {
        for (size_t x = 0; x < 24U; ++x) {
            const uint8_t expected = y < 11U ? (x < 9U ? BACKDROP : BG) : (x < 9U ? 12U : 13U);
            CHECK(frame[y * 24U + x] == expected);
        }
    }
    mojo8_destroy(ctx);
}

static void test_sprite_flips(void) {
    const mojo8_config_t cfg = scene_config();
    mojo8_context_t* ctx = create_scene(&cfg);
    uint8_t frame[WIDTH * HEIGHT];
    const uint8_t pixels[64] = {[0] = 1U, [7] = 2U, [56] = 3U};
    CHECK(mojo8_video_set_pattern_tile(ctx, 1U, 1U, pixels, 64U) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_pattern_table(ctx, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_pattern_table(ctx, 2U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_set_sprite_mode(ctx, (mojo8_sprite_mode_t)2) == MOJO8_ERR_INVALID_ARG);
    static const struct {
        uint8_t flags;
        uint8_t corners[4];
    } cases[] = {
        {0U, {OBJ, 22U, 23U, BACKDROP}},
        {MOJO8_SPRITE_FLAG_FLIP_H, {22U, OBJ, BACKDROP, 23U}},
        {MOJO8_SPRITE_FLAG_FLIP_V, {23U, BACKDROP, OBJ, 22U}},
        {MOJO8_SPRITE_FLAG_FLIP_H | MOJO8_SPRITE_FLAG_FLIP_V, {BACKDROP, 23U, 22U, OBJ}},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        put_sprite(ctx, 0U, 0U, 0U, 1U, cases[i].flags);
        CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
        CHECK(frame[0] == cases[i].corners[0] && frame[7] == cases[i].corners[1]);
        CHECK(frame[7 * WIDTH] == cases[i].corners[2]);
        CHECK(frame[7 * WIDTH + 7] == cases[i].corners[3]);
    }
    mojo8_sprite_t invalid = {.flags = 8U};
    CHECK(mojo8_video_set_sprite(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_sprite(ctx, 0U, &invalid) == MOJO8_ERR_INVALID_ARG);
    invalid = (mojo8_sprite_t){.palette = 4U};
    CHECK(mojo8_video_set_sprite(ctx, 0U, &invalid) == MOJO8_ERR_OUT_OF_RANGE);
    invalid = (mojo8_sprite_t){.tile_index = 5U};
    CHECK(mojo8_video_set_sprite(ctx, 0U, &invalid) == MOJO8_ERR_OUT_OF_RANGE);
    invalid = (mojo8_sprite_t){0};
    CHECK(mojo8_video_set_sprite(ctx, 4U, &invalid) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[7 * WIDTH + 7] == OBJ);
    mojo8_destroy(ctx);
}

static void test_tall_sprites(void) {
    mojo8_config_t cfg = scene_config();
    uint8_t frame[WIDTH * HEIGHT];
    mojo8_context_t* ctx = create_scene(&cfg);
    CHECK(mojo8_video_set_sprite_mode(ctx, MOJO8_SPRITE_MODE_8X16) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_pattern_table(ctx, 1U) == MOJO8_OK);
    const uint8_t top[64] = {[0] = 1U, [56] = 2U};
    const uint8_t bottom[64] = {[0] = 3U, [56] = 1U};
    CHECK(mojo8_video_set_pattern_tile(ctx, 1U, 2U, top, 64U) == MOJO8_OK);
    CHECK(mojo8_video_set_pattern_tile(ctx, 1U, 3U, bottom, 64U) == MOJO8_OK);
    put_sprite(ctx, 0U, 0U, 0U, 2U, 0U);
    put_sprite(ctx, 1U, 8U, 0U, 3U, 0U);
    put_sprite(ctx, 2U, 16U, 0U, 3U, MOJO8_SPRITE_FLAG_FLIP_V);
    const uint8_t expected[16] = {
        OBJ, BACKDROP, BACKDROP, BACKDROP, BACKDROP, BACKDROP, BACKDROP, 22U,
        23U, BACKDROP, BACKDROP, BACKDROP, BACKDROP, BACKDROP, BACKDROP, OBJ,
    };
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        CHECK(frame[y * WIDTH] == (y < 8U ? 22U : 23U));
        CHECK(frame[y * WIDTH + 8U] == expected[y]);
        CHECK(frame[y * WIDTH + 16U] == expected[15U - y]);
    }
    mojo8_destroy(ctx);

    /* One table: an odd index still selects table 0. Tile 4 has no partner. */
    cfg.video.pattern_table_count = 1U;
    ctx = create_scene(&cfg);
    solid_tile(ctx, 0U, 4U, 1U);
    CHECK(mojo8_video_set_sprite_mode(ctx, MOJO8_SPRITE_MODE_8X16) == MOJO8_OK);
    put_sprite(ctx, 0U, 0U, 0U, 3U, 0U);
    put_sprite(ctx, 1U, 8U, 0U, 4U, 0U);
    put_sprite(ctx, 2U, 16U, 0U, 4U, MOJO8_SPRITE_FLAG_FLIP_V);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        CHECK(frame[y * WIDTH] == (y < 8U ? 22U : 23U));
        CHECK(frame[y * WIDTH + 8U] == (y < 8U ? OBJ : BACKDROP));
        CHECK(frame[y * WIDTH + 16U] == (y < 8U ? BACKDROP : OBJ));
    }
    mojo8_destroy(ctx);
}

static void test_sprite_offsets(void) {
    const mojo8_config_t cfg = scene_config();
    mojo8_context_t* ctx = create_scene(&cfg);
    uint8_t frame[WIDTH * HEIGHT];
    put_sprite(ctx, 0U, 5U, 11U, 1U, 0U);
    CHECK(mojo8_video_set_sprite_offset(ctx, 0, 1) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[11 * WIDTH + 5] == BACKDROP && frame[12 * WIDTH + 5] == OBJ);
    CHECK(frame[15 * WIDTH + 12] == OBJ);
    CHECK(mojo8_video_set_sprite_offset(ctx, -8, -16) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    for (size_t y = 0; y < HEIGHT; ++y) {
        for (size_t x = 0; x < WIDTH; ++x) {
            CHECK(frame[y * WIDTH + x] == (x < 5U && y < 3U ? OBJ : BACKDROP));
        }
    }
    /* Keep Y visible for the X extremes so the renderer actually computes screen_x. */
    const int32_t offsets[][2] = {{INT32_MIN, 0}, {INT32_MAX, 0}, {0, INT32_MIN}, {0, INT32_MAX}};
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        CHECK(mojo8_video_set_sprite_offset(ctx, offsets[i][0], offsets[i][1]) == MOJO8_OK);
        CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
        for (size_t p = 0; p < sizeof(frame); ++p) {
            CHECK(frame[p] == BACKDROP);
        }
    }
    mojo8_destroy(ctx);
}

static void test_sprite_priority(void) {
    const mojo8_config_t cfg = scene_config();
    mojo8_context_t* ctx = create_scene(&cfg);
    uint8_t frame[WIDTH * HEIGHT];
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, 0U, 1U) == MOJO8_OK);
    put_sprite(ctx, 0U, 4U, 0U, 1U, 0U);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[3] == BG && frame[4] == OBJ && frame[8] == OBJ);
    check_status(ctx, true, false);

    /* SMB3 masking: OAM[0] wins sprite arbitration before it loses to BG.
     * Only the hole in OAM[0] allows the front sprite through. */
    uint8_t pixels[64];
    memset(pixels, 1, sizeof(pixels));
    pixels[1] = 0U;
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 4U, pixels, 64U) == MOJO8_OK);
    put_sprite(ctx, 0U, 4U, 0U, 4U, MOJO8_SPRITE_FLAG_BEHIND_BG);
    put_sprite(ctx, 1U, 4U, 0U, 2U, 0U);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[4] == BG && frame[5] == 22U && frame[6] == BG);
    CHECK(frame[8] == OBJ && frame[11] == OBJ && frame[12] == BACKDROP);
    check_status(ctx, true, false);

    /* An opaque pattern pixel mapped to master index zero still blocks OBJ. */
    const uint8_t black[4] = {1U, 0U, 0U, 0U};
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, black, 4U) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[4] == 0U && frame[5] == 22U);
    check_status(ctx, true, false);
    mojo8_destroy(ctx);
}

static void test_overflow(void) {
    const mojo8_config_t cfg = scene_config();
    mojo8_context_t* ctx = create_scene(&cfg);
    uint8_t frame[WIDTH * HEIGHT];
    put_sprite(ctx, 0U, 0U, 0U, 0U, 0U);         /* Transparent. */
    put_sprite(ctx, 1U, UINT16_MAX, 0U, 1U, 0U); /* Off screen. */
    put_sprite(ctx, 2U, 8U, 0U, 2U, 0U);         /* Last available slot. */
    put_sprite(ctx, 3U, 16U, 1U, 3U, 0U);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[WIDTH] == BACKDROP && frame[WIDTH + 8] == 22U);
    CHECK(frame[WIDTH + 16] == BACKDROP && frame[7 * WIDTH + 16] == BACKDROP);
    CHECK(frame[8 * WIDTH + 16] == 23U); /* No longer over the limit. */
    check_status(ctx, false, true);

    const mojo8_video_mask_t hidden = {0};
    CHECK(mojo8_video_set_mask(ctx, &hidden) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[WIDTH + 8] == BACKDROP);
    check_status(ctx, false, true);
    put_sprite(ctx, 3U, 16U, 8U, 3U, 0U);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    check_status(ctx, false, false);
    mojo8_destroy(ctx);
}

static void check_default_mask(mojo8_context_t* ctx) {
    mojo8_video_mask_t mask;
    CHECK(mojo8_video_get_mask(ctx, &mask) == MOJO8_OK);
    CHECK(mask.show_bg && mask.show_sprites && !mask.clip_bg_left && !mask.clip_sprites_left);
}

static void test_reset(void) {
    const mojo8_config_t cfg = scene_config();
    mojo8_context_t* ctx = create_scene(&cfg);
    uint8_t frame[WIDTH * HEIGHT];
    check_default_mask(ctx);
    check_status(ctx, false, false);
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_pattern_table(ctx, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_pattern_table(ctx, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_mode(ctx, MOJO8_SPRITE_MODE_8X16) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_offset(ctx, 1, 1) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_scroll(ctx, 8U, 8U) == MOJO8_OK);
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_VERTICAL) == MOJO8_OK);
    solid_tile(ctx, 1U, 0U, 1U);
    solid_tile(ctx, 0U, 0U, 1U);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, 0U, 2U) == MOJO8_OK);
    CHECK(mojo8_video_set_nametable_block(ctx, 0U, 0U, 0U, 1U) == MOJO8_OK);
    for (uint16_t i = 0U; i < cfg.video.max_sprites; ++i) {
        put_sprite(ctx, i, 0U, 0U, 1U, 0U);
    }
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    check_status(ctx, true, true);
    const mojo8_video_mask_t mask = {false, false, true, true};
    CHECK(mojo8_video_set_mask(ctx, &mask) == MOJO8_OK);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 0U);
    check_default_mask(ctx);
    check_status(ctx, false, false);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    for (size_t i = 0; i < sizeof(frame); ++i) {
        CHECK(frame[i] == 0U);
    }
    check_status(ctx, false, false);

    /* Repopulate one layer at a time to distinguish cleared patterns from
     * cleared palettes, then probe the reset scroll and mirroring registers. */
    CHECK(mojo8_video_set_backdrop_color(ctx, BACKDROP) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[0] == BACKDROP && frame[WIDTH + 12] == BACKDROP);
    solid_tile(ctx, 0U, 2U, 2U);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 1U, 0U, 2U) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[0] == BACKDROP && frame[8] == 0U);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, bg_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[8] == 12U && frame[10] == 12U && frame[8 * WIDTH + 8] == BACKDROP);
    CHECK(mojo8_video_set_bg_scroll(ctx, WIDTH, 0U) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK && frame[8] == 12U);
    CHECK(mojo8_video_set_bg_scroll(ctx, 0U, HEIGHT) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK && frame[8] == BACKDROP);

    put_sprite(ctx, 0U, 0U, 0U, 2U, 0U);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK && frame[0] == 0U);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, obj_colors, 4U) == MOJO8_OK);
    solid_tile(ctx, 0U, 3U, 3U);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    CHECK(frame[0] == 22U && frame[8 * WIDTH] == BACKDROP);

    /* Only a sprite at UINT16_MAX can reach line 0 with this offset.
     * Four entries must match for the three-sprite limit to overflow. */
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    const int32_t offset = -(int32_t)MOJO8_SPRITE_HIDDEN_Y - 7;
    CHECK(mojo8_video_set_sprite_offset(ctx, 0, offset) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    check_status(ctx, false, true);
    CHECK(mojo8_video_set_sprite_offset(ctx, 0, offset - 1) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, WIDTH) == MOJO8_OK);
    check_status(ctx, false, false);
    mojo8_destroy(ctx);
}

typedef struct {
    uint8_t frame[WIDTH * HEIGHT];
    uint16_t lines;
    unsigned hits;
    uint16_t hit_x;
    uint16_t hit_y;
} callback_log_t;

static void check_reset_rejected(mojo8_context_t* ctx, bool flags_latched) {
    CHECK(mojo8_reset(ctx) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_get_frame_count(ctx) == 1U);
    CHECK(mojo8_audio_is_muted(ctx));
    check_status(ctx, flags_latched, flags_latched);
}

static void reset_on_scanline(mojo8_context_t* ctx, uint16_t y, void* user_data) {
    callback_log_t* log = user_data;
    CHECK(y == log->lines);
    ++log->lines;
    /* The sprite hit and overflow both latch while rendering line 1. */
    check_reset_rejected(ctx, y > 1U);
}

static void reset_on_hit(mojo8_context_t* ctx, uint16_t x, uint16_t y, void* user_data) {
    callback_log_t* log = user_data;
    ++log->hits;
    CHECK(x == 4U && y == 1U);
    check_reset_rejected(ctx, true);
}

static void test_reset_during_render(void) {
    callback_log_t log = {0};
    mojo8_config_t cfg = scene_config();
    cfg.video.on_scanline = reset_on_scanline;
    cfg.video.on_sprite0_hit = reset_on_hit;
    cfg.video.callback_user_data = &log;
    mojo8_context_t* ctx = create_scene(&cfg);
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_audio_set_muted(ctx, true) == MOJO8_OK);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 1U, 0U, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_scroll(ctx, 8U, 0U) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_offset(ctx, 4, 1) == MOJO8_OK);
    for (uint16_t i = 0U; i < cfg.video.max_sprites; ++i) {
        put_sprite(ctx, i, 0U, 0U, 2U, 0U);
    }

    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.lines == HEIGHT && log.hits == 1U);
    check_status(ctx, true, true);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 0U && !mojo8_audio_is_muted(ctx));
    check_status(ctx, false, false);

    /* Overlap continues for seven rows. Both planes and their registers
     * must survive every rejected reset, including the one after line 1. */
    for (size_t y = 0U; y < HEIGHT; ++y) {
        for (size_t x = 0U; x < WIDTH; ++x) {
            const bool sprite = x >= 4U && x < 12U && y >= 1U && y < 9U;
            const bool bg = x < 8U && y < 8U;
            CHECK(log.frame[y * WIDTH + x] == (sprite ? 22U : bg ? BG : BACKDROP));
        }
    }

    mojo8_destroy(ctx);
}

static void on_scanline(mojo8_context_t* ctx, uint16_t y, void* user_data) {
    callback_log_t* log = user_data;
    CHECK(y == log->lines && y < HEIGHT);
    ++log->lines;
    if (y == 0U) {
        check_status(ctx, false, false);
        CHECK(mojo8_video_render(ctx, log->frame, WIDTH) == MOJO8_ERR_INVALID_ARG);
    } else if (y == 2U) {
        CHECK(mojo8_video_set_bg_scroll(ctx, 8U, 8U) == MOJO8_OK);
    } else if (y == 3U) {
        CHECK(mojo8_video_set_backdrop_color(ctx, 31U) == MOJO8_OK);
    } else if (y == 4U) {
        const mojo8_video_mask_t mask = {.show_sprites = true};
        CHECK(mojo8_video_set_mask(ctx, &mask) == MOJO8_OK);
    }
}

static void test_scanlines(void) {
    callback_log_t log = {0};
    mojo8_config_t cfg = scene_config();
    cfg.video.on_scanline = on_scanline;
    cfg.video.callback_user_data = &log;
    mojo8_context_t* ctx = create_scene(&cfg);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, 0U, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 1U, 1U, 2U) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.lines == HEIGHT);
    for (size_t y = 0; y < HEIGHT; ++y) {
        CHECK(log.frame[y * WIDTH] == (y < 2U ? BG : y < 4U ? 12U : 31U));
        CHECK(log.frame[y * WIDTH + 8U] == (y < 3U ? BACKDROP : 31U));
    }
    mojo8_video_mask_t mask;
    CHECK(mojo8_video_get_mask(ctx, &mask) == MOJO8_OK);
    CHECK(!mask.show_bg && mask.show_sprites);
    mojo8_destroy(ctx);
}

static void on_hit(mojo8_context_t* ctx, uint16_t x, uint16_t y, void* user_data) {
    callback_log_t* log = user_data;
    ++log->hits;
    log->hit_x = x;
    log->hit_y = y;
    check_status(ctx, true, false);
}

static void on_hit_change_palette(mojo8_context_t* ctx, uint16_t x, uint16_t y, void* user_data) {
    callback_log_t* log = user_data;
    on_hit(ctx, x, y, user_data);
    CHECK(y == 3U && log->frame[3 * WIDTH + WIDTH - 1] == BG);
    CHECK(log->frame[4 * WIDTH] == 0xAAU);
    CHECK(mojo8_video_render(ctx, log->frame, WIDTH) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, obj_colors, 4U) == MOJO8_OK);
}

static void test_sprite0_hit(void) {
    callback_log_t log = {0};
    mojo8_config_t cfg = scene_config();
    cfg.video.on_sprite0_hit = on_hit_change_palette;
    cfg.video.callback_user_data = &log;
    mojo8_context_t* ctx = create_scene(&cfg);
    solid_tile(ctx, 0U, 0U, 1U);
    uint8_t pixels[64];
    memset(pixels, 2, sizeof(pixels));
    memset(pixels, 0, 2U * 8U + 3U);
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 4U, pixels, 64U) == MOJO8_OK);
    const uint8_t flags[] = {0U, MOJO8_SPRITE_FLAG_BEHIND_BG};
    for (size_t i = 0U; i < sizeof(flags); ++i) {
        CHECK(mojo8_video_set_bg_palette(ctx, 0U, bg_colors, 4U) == MOJO8_OK);
        put_sprite(ctx, 0U, 7U, 1U, 4U, flags[i]);
        memset(log.frame, 0xAA, sizeof(log.frame));
        CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
        CHECK(log.hits == i + 1U && log.hit_x == 10U && log.hit_y == 3U);
        CHECK(log.frame[3 * WIDTH + 9] == BG);
        CHECK(log.frame[3 * WIDTH + 10] == (flags[i] == 0U ? 22U : BG));
        CHECK(log.frame[3 * WIDTH + 23] == BG && log.frame[4 * WIDTH + 23] == OBJ);
        CHECK(log.frame[sizeof(log.frame) - 1U] == OBJ);
        check_status(ctx, true, false);
    }
    mojo8_destroy(ctx);
}

static void test_mask_and_hit_exclusions(void) {
    callback_log_t log = {0};
    mojo8_config_t cfg = scene_config();
    cfg.video.on_sprite0_hit = on_hit;
    cfg.video.callback_user_data = &log;
    mojo8_context_t* ctx = create_scene(&cfg);
    solid_tile(ctx, 0U, 0U, 1U);
    put_sprite(ctx, 0U, 0U, 0U, 1U, 0U);
    put_sprite(ctx, 1U, 8U, 0U, 2U, 0U);
    check_default_mask(ctx);
    CHECK(mojo8_video_set_mask(ctx, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_mask(ctx, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_status(ctx, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.hits == 1U && log.hit_x == 0U && log.hit_y == 0U);
    static const struct {
        mojo8_video_mask_t mask;
        uint8_t left, right, bg_only;
    } cases[] = {
        {{false, true, false, false}, OBJ, 22U, BACKDROP},
        {{true, false, false, false}, BG, BG, BG},
        {{true, true, true, false}, OBJ, 22U, BG},
        {{true, true, false, true}, BG, 22U, BG},
        {{true, true, true, true}, BACKDROP, 22U, BG},
    };
    for (size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        CHECK(mojo8_video_set_mask(ctx, &cases[i].mask) == MOJO8_OK);
        CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
        CHECK(log.frame[0] == cases[i].left && log.frame[7] == cases[i].left);
        CHECK(log.frame[8] == cases[i].right && log.frame[16] == cases[i].bg_only);
        CHECK(log.hits == 1U);
        check_status(ctx, false, false);
    }
    /* Both clip flags remain set. The first unmasked and penultimate
     * columns can hit. The last column still draws, but cannot hit. */
    put_sprite(ctx, 0U, 7U, 0U, 1U, 0U);
    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.hits == 2U && log.hit_x == 8U);
    put_sprite(ctx, 0U, WIDTH - 2U, 0U, 1U, 0U);
    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.hits == 3U && log.hit_x == WIDTH - 2U);
    put_sprite(ctx, 0U, WIDTH - 1U, 0U, 1U, 0U);
    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.hits == 3U && log.frame[WIDTH - 1] == OBJ);
    check_status(ctx, false, false);

    put_sprite(ctx, 0U, 8U, 0U, 1U, 0U);
    solid_tile(ctx, 0U, 0U, 0U);
    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.hits == 3U && log.frame[8] == OBJ);
    check_status(ctx, false, false);
    mojo8_destroy(ctx);
}

/* A non-square tile, non-aligned attribute cells and tile indices above 255
 * expose assumptions that are invisible in an 8x8 scene. */
static void test_fine_scroll(void) {
    mojo8_config_t cfg = make_config(9U, 4U, 256U);
    cfg.video.tile_width = 3U;
    cfg.video.tile_height = 2U;
    cfg.video.attribute_cell_width = 5U;
    cfg.video.attribute_cell_height = 5U;
    cfg.video.tiles_per_pattern_table = 512U;
    cfg.video.nametable_count = 1U;
    mojo8_context_t* ctx = create_context(&cfg);
    uint16_t tc, tr, bc, br;
    CHECK(mojo8_video_get_nametable_size(ctx, &tc, &tr, &bc, &br) == MOJO8_OK);
    CHECK(tc == 3U && tr == 2U && bc == 2U && br == 1U);
    const uint8_t pixels[] = {1U, 2U, 3U, 3U, 2U, 1U};
    const uint16_t tiles[] = {511U, 511U, 511U, 511U, 511U, 511U};
    const uint8_t blocks[] = {0U, 1U};
    const uint8_t bright[] = {0U, 253U, 254U, 255U};
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 511U, pixels, 6U) == MOJO8_OK);
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, tiles, 6U) == MOJO8_OK);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 0U, blocks, 2U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, bg_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_palette(ctx, 1U, bright, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_scroll(ctx, 10U, 5U) == MOJO8_OK);
    const uint8_t expected[2][9] = {
        {12U, 11U, 13U, 12U, 253U, 255U, 254U, 253U, 13U},
        {12U, 13U, 11U, 12U, 255U, 253U, 254U, 255U, 11U},
    };
    uint8_t frame[9 * 4];
    CHECK(mojo8_video_render(ctx, frame, 9U) == MOJO8_OK);
    for (size_t y = 0U; y < 4U; ++y) {
        CHECK(memcmp(frame + 9U * y, expected[y % 2U], 9U) == 0);
    }
    const mojo8_sprite_t sprite = {.x = 2U, .tile_index = 511U, .palette = 3U};
    const mojo8_video_mask_t mask = {true, true, false, true};
    CHECK(mojo8_video_set_obj_palette(ctx, 3U, obj_colors, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_mask(ctx, &mask) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite(ctx, 0U, &sprite) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, 9U) == MOJO8_OK);
    CHECK(frame[2] == 13U && frame[3] == 22U && frame[4] == 23U);
    CHECK(mojo8_video_clear_sprites(ctx) == MOJO8_OK);
    CHECK(mojo8_video_render(ctx, frame, 9U) == MOJO8_OK);
    CHECK(memcmp(frame, expected, sizeof(expected)) == 0);
    check_status(ctx, false, false);
    mojo8_destroy(ctx);
}

/* Raw, mono output with one sample per APU cycle and 160 cycles per sequencer
 * step. This makes edges and DAC levels observable through the public API. */
enum { SEQ_TICK = 160 };

static mojo8_config_t raw_config(uint8_t pulses, uint8_t triangles, uint8_t noises, uint8_t dmcs) {
    mojo8_config_t cfg = make_config(8U, 8U, 4U);
    cfg.audio = (mojo8_audio_config_t){
        .sample_rate = 38400U, .clock_hz = 38400U, .output_channels = 1U,
        .pulse_channels = pulses, .triangle_channels = triangles, .noise_channels = noises,
        .dmc_channels = dmcs, .dmc_memory_bytes = dmcs == 0U ? 0U : 2U,
        .mixer = MOJO8_AUDIO_MIXER_LINEAR, .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_4_STEP,
    };
    return cfg;
}

static int16_t scaled(uint32_t level, uint32_t maximum) {
    return (int16_t)((32767U * level + maximum / 2U) / maximum);
}

#define check_constant(ctx, frames, expected) check_constant_at(ctx, frames, expected, __LINE__)

static void check_constant_at(mojo8_context_t* ctx, size_t frames, int16_t expected, int line) {
    int16_t pcm[256];
    CHECK(mojo8_get_config(ctx)->audio.output_channels == 1U);
    size_t offset = 0U;
    while (frames > 0U) {
        const size_t count = frames > 256U ? 256U : frames;
        CHECK(mojo8_audio_render(ctx, pcm, count) == MOJO8_OK);
        for (size_t i = 0U; i < count; ++i) {
            if (pcm[i] != expected) {
                fprintf(stderr, "FAIL: %s:%d: sample %zu was %d, expected %d\n",
                        __FILE__, line, offset + i, (int)pcm[i], (int)expected);
                exit(EXIT_FAILURE);
            }
        }
        frames -= count;
        offset += count;
    }
}

static mojo8_pulse_params_t pulse(uint16_t period, mojo8_pulse_duty_t duty) {
    return (mojo8_pulse_params_t){
        .enabled = true, .timer_period = period, .duty = duty,
        .envelope = {.constant_volume = true, .volume_or_period = 15U},
    };
}

static void test_periods(void) {
    const uint32_t clock_hz = 1789773U;
    CHECK(mojo8_audio_mhz_to_pulse_period(clock_hz, 440000U) == 253U);
    CHECK(mojo8_audio_mhz_to_triangle_period(clock_hz, 440000U) == 126U);
    CHECK(mojo8_audio_hz_to_noise_period(clock_hz, 18000U) == 99U);
    CHECK(mojo8_audio_hz_to_dmc_period(clock_hz, 33144U) == 54U);
    /* Halfway cases round up, including before subtracting the tone offset. */
    CHECK(mojo8_audio_mhz_to_pulse_period(168U, 1000U) == 10U);
    CHECK(mojo8_audio_mhz_to_triangle_period(336U, 1000U) == 10U);
    CHECK(mojo8_audio_hz_to_noise_period(21U, 2U) == 11U);
    CHECK(mojo8_audio_hz_to_dmc_period(21U, 2U) == 11U);
    CHECK(mojo8_audio_mhz_to_pulse_period(UINT32_MAX, UINT32_MAX) == 62U);
    CHECK(mojo8_audio_mhz_to_triangle_period(UINT32_MAX, UINT32_MAX) == 30U);
    for (uint32_t rate = 0U; rate <= 1U; ++rate) {
        CHECK(mojo8_audio_mhz_to_pulse_period(clock_hz, rate) == 2047U);
        CHECK(mojo8_audio_mhz_to_triangle_period(clock_hz, rate) == 2047U);
        CHECK(mojo8_audio_hz_to_noise_period(clock_hz, rate) == UINT16_MAX);
        CHECK(mojo8_audio_hz_to_dmc_period(clock_hz, rate) == UINT16_MAX);
    }
    const uint32_t clocks[] = {0U, clock_hz};
    for (size_t i = 0U; i < 2U; ++i) {
        CHECK(mojo8_audio_mhz_to_pulse_period(clocks[i], UINT32_MAX) == 0U);
        CHECK(mojo8_audio_mhz_to_triangle_period(clocks[i], UINT32_MAX) == 0U);
        CHECK(mojo8_audio_hz_to_noise_period(clocks[i], UINT32_MAX) == 1U);
        CHECK(mojo8_audio_hz_to_dmc_period(clocks[i], UINT32_MAX) == 1U);
    }
}

static void test_channel_validation(void) {
    const mojo8_config_t cfg = raw_config(1U, 1U, 1U, 1U);
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_pulse_params_t p = pulse(2047U, MOJO8_DUTY_75);
    CHECK(mojo8_audio_set_pulse(NULL, 0U, &p) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_set_pulse(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_set_pulse(ctx, 1U, &p) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    p.enabled = false;
    p.duty = (mojo8_pulse_duty_t)4;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_ERR_INVALID_ARG);
    p.duty = MOJO8_DUTY_50;
    p.pan = (mojo8_audio_pan_t)4;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_ERR_INVALID_ARG);
    p.pan = MOJO8_PAN_CENTER;
    p.timer_period = 2048U;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_ERR_OUT_OF_RANGE);
    p.timer_period = 2047U;
    p.envelope.volume_or_period = 16U;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_ERR_OUT_OF_RANGE);
    p.envelope.volume_or_period = 15U;
    p.sweep.period = 8U;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_ERR_OUT_OF_RANGE);
    p.sweep.period = 7U;
    p.sweep.shift = 8U;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_ERR_OUT_OF_RANGE);
    check_constant(ctx, 1U, scaled(1U, 4U)); /* Failed writes did not disable the pulse. */

    mojo8_triangle_params_t t = {.enabled = true, .timer_period = 2047U};
    CHECK(mojo8_audio_set_triangle(NULL, 0U, &t) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_set_triangle(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_set_triangle(ctx, 1U, &t) == MOJO8_ERR_OUT_OF_RANGE);
    t.pan = (mojo8_audio_pan_t)4;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_ERR_INVALID_ARG);
    t.pan = MOJO8_PAN_RIGHT;
    t.timer_period = 2048U;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_ERR_OUT_OF_RANGE);
    t.timer_period = 2047U;
    t.linear_reload = 128U;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_ERR_OUT_OF_RANGE);

    mojo8_noise_params_t n = {.timer_period = 1U};
    CHECK(mojo8_audio_set_noise(NULL, 0U, &n) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_set_noise(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_set_noise(ctx, 1U, &n) == MOJO8_ERR_OUT_OF_RANGE);
    n.mode = (mojo8_noise_mode_t)2;
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_ERR_INVALID_ARG);
    n.mode = MOJO8_NOISE_SHORT;
    n.pan = (mojo8_audio_pan_t)4;
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_ERR_INVALID_ARG);
    n.pan = MOJO8_PAN_LEFT;
    n.timer_period = 0U;
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_ERR_OUT_OF_RANGE);
    n.timer_period = 1U;
    n.envelope.volume_or_period = 16U;
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_ERR_OUT_OF_RANGE);
    mojo8_destroy(ctx);
}

static void test_pulse(void) {
    const mojo8_config_t cfg = raw_config(1U, 0U, 0U, 0U);
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_pulse_status_t s;
    /* Bits in chronological order, least significant first. Each lasts 20 cycles. */
    const unsigned masks[] = {0x02U, 0x06U, 0x1EU, 0xF9U};
    for (unsigned duty = 0U; duty < 4U; ++duty) {
        const mojo8_pulse_params_t p = pulse(9U, (mojo8_pulse_duty_t)duty);
        CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
        for (unsigned step = 0U; step < 8U; ++step) {
            CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
            CHECK(s.enabled && s.audible && !s.period_muted && s.duty == p.duty);
            CHECK(s.timer_period == 9U && s.volume == 15U && s.envelope_decay == 0U);
            CHECK(s.current_level == ((masks[duty] & (1U << step)) ? 15U : 0U));
            check_constant(ctx, 20U, (masks[duty] & (1U << step)) ? INT16_MAX : 0);
        }
    }
    mojo8_pulse_params_t p = pulse(7U, MOJO8_DUTY_75);
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.period_muted && !s.audible && s.volume == 15U && s.current_level == 0U);
    check_constant(ctx, 128U, 0);
    p = pulse(9U, MOJO8_DUTY_50);
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    check_constant(ctx, 20U, 0);
    check_constant(ctx, 7U, INT16_MAX);
    p.reset_phase = true;
    p.timer_period = 8U;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(!s.period_muted && s.audible && s.current_level == 0U);
    check_constant(ctx, 13U, 0); /* Remaining timer survives a phase reset and pitch change. */
    check_constant(ctx, 72U, INT16_MAX);
    check_constant(ctx, 1U, 0);

    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    p = pulse(1024U, MOJO8_DUTY_75);
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    check_constant(ctx, 1U, INT16_MAX);
    p.sweep.enabled = true; /* shift 0 gives target 2048. */
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.period_muted && !s.audible && s.current_level == 0U);
    check_constant(ctx, 1U, 0);
    p.timer_period = 2047U;
    p.sweep.shift = 1U;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.period_muted && !s.audible && s.current_level == 0U);
    check_constant(ctx, 1U, 0);
    p.sweep.enabled = false;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(!s.period_muted && s.audible && s.current_level == 15U);
    check_constant(ctx, 1U, INT16_MAX);
    /* The hardware envelope continues to clock underneath constant volume. */
    p.envelope.volume_or_period = 1U;
    p.envelope.restart = true;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    check_constant(ctx, 3U * SEQ_TICK, scaled(1U, 15U));
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.envelope_decay == 14U && s.volume == 1U && s.current_level == 1U);
    p.enabled = false;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(!s.enabled && !s.audible && !s.period_muted && s.volume == 1U && s.current_level == 0U);
    mojo8_destroy(ctx);
}

static void test_sweep(bool negate, bool ones_complement, size_t step_cycles) {
    const mojo8_config_t cfg = raw_config(1U, 0U, 0U, 0U);
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_pulse_params_t p = pulse(19U, MOJO8_DUTY_12_5);
    p.sweep = (mojo8_audio_sweep_t){
        .enabled = true, .shift = 1U, .period = 7U, .reload = true,
        .negate = negate, .ones_complement = ones_complement,
    };
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    /* First half frame coincides with the end of one complete waveform. */
    check_constant(ctx, 40U, 0);
    check_constant(ctx, 40U, INT16_MAX);
    check_constant(ctx, 240U, 0);
    mojo8_pulse_status_t s;
    CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(2U * (s.timer_period + 1U) == step_cycles);
    for (unsigned i = 0U; i < 3U; ++i) {
        check_constant(ctx, step_cycles, 0);
        check_constant(ctx, step_cycles, INT16_MAX);
        check_constant(ctx, step_cycles * 6U, 0);
    }
    mojo8_destroy(ctx);
}

static void test_sequencer(mojo8_audio_frame_seq_mode_t mode) {
    mojo8_config_t cfg = raw_config(1U, 0U, 0U, 0U);
    cfg.audio.frame_seq_mode = mode;
    mojo8_context_t* ctx = create_context(&cfg);
    /* Hold the duty high for 4096 cycles. Each entry is one 1/240 s interval,
     * with a restart requested in interval 22, before the last clock. */
    static const uint8_t levels[][24] = {
        [MOJO8_AUDIO_FRAME_SEQ_OFF] = {0},
        [MOJO8_AUDIO_FRAME_SEQ_4_STEP] = {
            0, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 15,
        },
        [MOJO8_AUDIO_FRAME_SEQ_5_STEP] = {
            0, 15, 14, 13, 13, 12, 11, 10, 9, 9, 8, 7, 6, 5, 5, 4, 3, 2, 1, 1, 0, 15, 14, 15,
        },
    };
    mojo8_pulse_params_t p = pulse(2047U, MOJO8_DUTY_75);
    p.envelope = (mojo8_audio_envelope_t){.restart = true, .loop = true};
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    for (unsigned tick = 0U; tick < 24U; ++tick) {
        if (tick == 22U) {
            p.envelope.loop = false;
            CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
        }
        mojo8_pulse_status_t s;
        CHECK(mojo8_audio_get_pulse_status(ctx, 0U, &s) == MOJO8_OK);
        CHECK(s.envelope_decay == levels[mode][tick] && s.volume == s.envelope_decay);
        CHECK(s.audible == (s.volume != 0U) && s.current_level == s.volume);
        check_constant(ctx, SEQ_TICK, scaled(levels[mode][tick], 15U));
    }

    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    p = pulse(2047U, MOJO8_DUTY_75);
    p.length_enabled = true;
    p.length_counter = 2U;
    p.reload_length = true;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    const size_t ticks = mode == MOJO8_AUDIO_FRAME_SEQ_4_STEP ? 4U : 5U;
    check_constant(ctx, ticks * SEQ_TICK, INT16_MAX);
    check_constant(ctx, SEQ_TICK, mode == MOJO8_AUDIO_FRAME_SEQ_OFF ? INT16_MAX : 0);
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    check_constant(ctx, 1U, INT16_MAX);
    p.enabled = false;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    p.enabled = true;
    p.reload_length = false;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    check_constant(ctx, SEQ_TICK, 0);
    mojo8_destroy(ctx);
}

static void test_sequencer_off(void) {
    mojo8_config_t cfg = raw_config(1U, 1U, 0U, 0U);
    cfg.audio.frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_OFF;
    mojo8_context_t* ctx = create_context(&cfg);
    const mojo8_triangle_params_t t = {
        .enabled = true, .timer_period = 2U, .linear_enabled = true,
        .linear_reload = 127U, .reload_linear = true,
    };
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    mojo8_pulse_params_t p = pulse(9U, MOJO8_DUTY_12_5);
    p.sweep = (mojo8_audio_sweep_t){.enabled = true, .shift = 1U};
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    for (unsigned i = 0U; i < 10U; ++i) {
        check_constant(ctx, 20U, 0);
        check_constant(ctx, 20U, scaled(1U, 2U));
        check_constant(ctx, 120U, 0);
    }
    mojo8_destroy(ctx);
}

static void check_triangle(mojo8_context_t* ctx, size_t cycles) {
    int16_t pcm[640];
    CHECK(cycles <= 640U);
    CHECK(mojo8_audio_render(ctx, pcm, cycles) == MOJO8_OK);
    for (size_t i = 0U; i < cycles; ++i) {
        const uint32_t step = (uint32_t)(i / 3U) % 32U;
        CHECK(pcm[i] == scaled(step < 16U ? step : 31U - step, 15U));
    }
}

static void test_triangle(void) {
    const mojo8_config_t cfg = raw_config(0U, 1U, 0U, 0U);
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_triangle_status_t s;
    mojo8_triangle_params_t t = {.enabled = true, .timer_period = 2U};
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    CHECK(mojo8_audio_get_triangle_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.running && s.current_level == 0U);
    check_triangle(ctx, 96U + 22U);
    CHECK(mojo8_audio_get_triangle_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.running && s.current_level == 7U);
    t.timer_period = 1U;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    check_constant(ctx, 100U, scaled(7U, 15U));
    CHECK(mojo8_audio_get_triangle_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.enabled && !s.running && s.timer_period == 1U && s.current_level == 7U);
    t.enabled = false;
    t.timer_period = 2U;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    check_constant(ctx, 100U, scaled(7U, 15U));
    CHECK(mojo8_audio_get_triangle_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(!s.enabled && !s.running && s.timer_period == 2U && s.current_level == 7U);
    t.enabled = true;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    check_constant(ctx, 2U, scaled(7U, 15U));
    check_constant(ctx, 3U, scaled(8U, 15U));
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    check_constant(ctx, SEQ_TICK, 0);

    t.linear_enabled = true;
    t.linear_reload = 1U;
    t.reload_linear = true;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    check_constant(ctx, SEQ_TICK, 0);
    CHECK(mojo8_audio_get_triangle_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.running && s.linear_remaining == 1U);
    check_triangle(ctx, SEQ_TICK);
    check_constant(ctx, 2U * SEQ_TICK, scaled(10U, 15U)); /* Step 53, then linear expires. */
    CHECK(mojo8_audio_get_triangle_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.enabled && !s.running && s.linear_remaining == 0U && s.current_level == 10U);

    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    t.linear_enabled = false;
    t.reload_linear = false;
    t.length_enabled = true;
    t.reload_length = true;
    t.length_counter = 1U;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    check_triangle(ctx, 2U * SEQ_TICK);
    check_constant(ctx, SEQ_TICK, scaled(10U, 15U)); /* Step 106, then length expires. */
    CHECK(mojo8_audio_get_triangle_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.enabled && !s.running && s.length_remaining == 0U && s.current_level == 10U);

    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    t.control_flag = true; /* Hold length at 1 and keep reloading linear. */
    t.linear_enabled = true;
    t.reload_linear = true;
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    check_constant(ctx, SEQ_TICK, 0);
    check_triangle(ctx, 4U * SEQ_TICK);
    mojo8_destroy(ctx);
}

static void test_noise_sequence(mojo8_noise_mode_t mode, size_t period, size_t tap) {
    const mojo8_config_t cfg = raw_config(0U, 0U, 1U, 0U);
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_noise_params_t n = {
        .enabled = true, .timer_period = 1U, .mode = mode,
        .envelope = {.constant_volume = true, .volume_or_period = 15U},
    };
    check_constant(ctx, 37U, 0); /* No shift before the first write. */
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_OK);
    int16_t pcm[32767 + 93];
    CHECK(mojo8_audio_render(ctx, pcm, period + 93U) == MOJO8_OK);
    /* The first 15 bits are the seed, then bit i+15 is bit i XOR bit i+tap.
     * Recover bits from the PCM (a set bit silences the DAC). */
    CHECK(pcm[0] == 0);
    for (size_t i = 1U; i < period + 93U; ++i) {
        const bool bit = i >= 15U && ((pcm[i - 15U] == 0) != (pcm[i - 15U + tap] == 0));
        CHECK(pcm[i] == (bit ? 0 : INT16_MAX));
        if (i < period && bit) {
            CHECK(memcmp(pcm, pcm + i, 15U * sizeof(*pcm)) != 0);
        }
    }
    CHECK(memcmp(pcm, pcm + period, 93U * sizeof(*pcm)) == 0);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    n.timer_period = 37U;
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_OK);
    mojo8_noise_status_t s;
    CHECK(mojo8_audio_get_noise_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.mode == mode && s.timer_period == 37U && s.volume == 15U);
    CHECK(s.audible && s.current_level == 0U); /* LFSR seed is 1. */
    check_constant(ctx, 37U, 0);
    CHECK(mojo8_audio_get_noise_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.audible && s.current_level == 15U);
    check_constant(ctx, 14U * 37U, INT16_MAX);
    CHECK(mojo8_audio_get_noise_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.audible && s.current_level == 0U);
    check_constant(ctx, 37U, 0);
    mojo8_destroy(ctx);
}

static void test_noise_envelope(void) {
    const mojo8_config_t cfg = raw_config(0U, 0U, 1U, 0U);
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_noise_params_t n = {
        .enabled = true, .timer_period = SEQ_TICK,
        .envelope = {.restart = true, .volume_or_period = 1U},
        .length_enabled = true, .length_counter = 2U, .reload_length = true,
    };
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_OK);
    mojo8_noise_status_t s;
    CHECK(mojo8_audio_get_noise_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.enabled && !s.audible && s.volume == 0U && s.length_remaining == 2U);
    check_constant(ctx, SEQ_TICK, 0);
    check_constant(ctx, 2U * SEQ_TICK, INT16_MAX);
    CHECK(mojo8_audio_get_noise_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(s.audible && s.envelope_decay == 14U && s.volume == 14U && s.current_level == 14U);
    check_constant(ctx, SEQ_TICK, scaled(14U, 15U));
    check_constant(ctx, 2U * SEQ_TICK, 0);
    mojo8_destroy(ctx);
}

static void test_dmc(void) {
    const mojo8_config_t cfg = raw_config(0U, 0U, 0U, 1U);
    mojo8_context_t* ctx = create_context(&cfg);
    const uint8_t data[] = {0xFFU, 0x13U};
    CHECK(mojo8_audio_dmc_write_memory(NULL, 0U, data, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_dmc_write_memory(ctx, 2U, NULL, 0U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, data, 2U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_write_memory(ctx, 1U, data, 2U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_dmc_write_memory(ctx, SIZE_MAX, data, 2U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_dmc_write_memory(ctx, 1U, data, SIZE_MAX) == MOJO8_ERR_OUT_OF_RANGE);

    CHECK(!mojo8_audio_dmc_is_active(NULL, 0U));
    CHECK(!mojo8_audio_dmc_is_active(ctx, 1U));
    CHECK(mojo8_audio_dmc_stop(NULL, 0U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_dmc_stop(ctx, 1U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_dmc_set_level(NULL, 0U, 0U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_dmc_set_level(ctx, 1U, 0U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_dmc_set_pan(NULL, 0U, MOJO8_PAN_LEFT) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_dmc_set_pan(ctx, 1U, MOJO8_PAN_LEFT) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_dmc_set_pan(ctx, 0U, (mojo8_audio_pan_t)4) == MOJO8_ERR_INVALID_ARG);
    for (uint8_t level = 0U; level <= 127U; ++level) {
        CHECK(mojo8_audio_dmc_set_level(ctx, 0U, level) == MOJO8_OK);
        check_constant(ctx, 1U, scaled(level, 127U));
    }
    CHECK(mojo8_audio_dmc_set_level(ctx, 0U, 128U) == MOJO8_ERR_OUT_OF_RANGE);
    check_constant(ctx, 1U, INT16_MAX);

    mojo8_dmc_play_t play = {.timer_period = 3U, .sample_offset = 1U, .sample_length = 1U};
    CHECK(mojo8_audio_dmc_start(NULL, 0U, &play) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_dmc_start(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_dmc_set_level(ctx, 0U, 64U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
    play.pan = (mojo8_audio_pan_t)4;
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_ERR_INVALID_ARG);
    play.pan = MOJO8_PAN_CENTER;
    play.timer_period = 0U;
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_ERR_OUT_OF_RANGE);
    play.timer_period = 1U;
    play.sample_length = 0U;
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_ERR_OUT_OF_RANGE);
    play.sample_length = 2U;
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_ERR_OUT_OF_RANGE);
    play.sample_length = SIZE_MAX;
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_ERR_OUT_OF_RANGE);
    play.sample_offset = SIZE_MAX;
    play.sample_length = 1U;
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_ERR_OUT_OF_RANGE);

    /* The failed writes and starts leave byte 0x13 and its three-cycle divider intact. */
    const uint8_t levels[] = {64U, 66U, 68U, 66U, 64U, 66U, 64U, 62U};
    for (size_t i = 0U; i < 8U; ++i) {
        CHECK(mojo8_audio_dmc_is_active(ctx, 0U));
        check_constant(ctx, 3U, scaled(levels[i], 127U));
    }
    CHECK(!mojo8_audio_dmc_is_active(ctx, 0U));
    check_constant(ctx, 8U, scaled(60U, 127U));

    /* Byte zero is already latched when RAM changes, byte one is fetched later. */
    play.sample_offset = 0U;
    play.sample_length = 2U;
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
    check_constant(ctx, 1U, scaled(60U, 127U));
    const uint8_t zeros[] = {0U, 0U};
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, zeros, 2U) == MOJO8_OK);
    for (unsigned i = 1U; i <= 16U; ++i) {
        check_constant(ctx, 1U, scaled(60U + 2U * (i <= 8U ? i : 16U - i), 127U));
    }

    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, data, 1U) == MOJO8_OK);
    play.sample_length = 1U;
    for (uint8_t parity = 0U; parity <= 1U; ++parity) {
        play.sample_offset = 0U;
        CHECK(mojo8_audio_dmc_set_level(ctx, 0U, (uint8_t)(122U + parity)) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
        check_constant(ctx, 1U, scaled(122U + parity, 127U));
        check_constant(ctx, 1U, scaled(124U + parity, 127U));
        check_constant(ctx, 8U, scaled(126U + parity, 127U));
        play.sample_offset = 1U;
        CHECK(mojo8_audio_dmc_set_level(ctx, 0U, (uint8_t)(4U + parity)) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
        check_constant(ctx, 1U, scaled(4U + parity, 127U));
        check_constant(ctx, 1U, scaled(2U + parity, 127U));
        check_constant(ctx, 8U, scaled(parity, 127U));
    }
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    play.sample_offset = 0U; /* Reset erased 0xFF. */
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
    check_constant(ctx, 9U, 0);
    mojo8_destroy(ctx);
}

typedef struct {
    mojo8_context_t* owner;
    unsigned calls;
    uint8_t order[4];
    bool chain;
    bool cancel_next;
} finish_log_t;

static void dmc_finish(mojo8_context_t* ctx, uint8_t ch, void* user_data) {
    finish_log_t* log = user_data;
    mojo8_dmc_status_t s;
    CHECK(mojo8_audio_get_dmc_status(ctx, ch, &s) == MOJO8_OK);
    CHECK(!s.active && s.bytes_remaining == 0U && s.irq_enabled && !s.loop);
    CHECK(log != NULL && log->owner == ctx && log->calls < 4U);
    CHECK(!mojo8_audio_dmc_is_active(ctx, ch));
    log->order[log->calls++] = ch;
    int16_t nested[2] = {123, 456};
    CHECK(mojo8_audio_render(ctx, nested, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(nested[0] == 123 && nested[1] == 456);
    CHECK(mojo8_reset(ctx) == MOJO8_ERR_INVALID_ARG);
    if (log->chain && log->calls == 1U) {
        const mojo8_dmc_play_t next = {
            .timer_period = 1U, .sample_length = 1U, .sample_offset = 1U, .irq_enabled = true,
        };
        CHECK(mojo8_audio_dmc_start(ctx, ch, &next) == MOJO8_OK);
        CHECK(mojo8_audio_get_dmc_status(ctx, ch, &s) == MOJO8_OK);
        CHECK(s.active && s.bytes_remaining == 1U && s.sample_offset == 1U);
    }
    if (log->cancel_next && ch == 0U) {
        CHECK(mojo8_audio_dmc_stop(ctx, 1U) == MOJO8_OK);
    }
}

static void test_dmc_finish(void) {
    mojo8_config_t cfg = raw_config(0U, 0U, 0U, 2U);
    finish_log_t log = {.chain = true};
    cfg.audio.on_dmc_finish = dmc_finish;
    cfg.audio.callback_user_data = &log;
    mojo8_context_t* ctx = create_context(&cfg);
    log.owner = ctx;
    const uint8_t data[] = {0xFFU, 0x00U};
    mojo8_dmc_play_t play = {.timer_period = 1U, .sample_length = 1U, .irq_enabled = true};
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, data, 2U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_OK);
    for (unsigned i = 0U; i < 16U; ++i) {
        CHECK(log.calls == i / 8U && mojo8_audio_dmc_is_active(ctx, 1U));
        check_constant(ctx, 1U, scaled(2U * (i < 8U ? i : 16U - i), 254U));
    }
    CHECK(log.calls == 2U && log.order[0] == 1U && log.order[1] == 1U);
    CHECK(!mojo8_audio_dmc_is_active(ctx, 1U));
    CHECK(mojo8_get_frame_count(ctx) == 1U);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);

    log = (finish_log_t){.owner = ctx};
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, data, 2U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_OK);
    check_constant(ctx, 1U, 0);
    CHECK(mojo8_audio_dmc_stop(ctx, 1U) == MOJO8_OK);
    check_constant(ctx, 16U, scaled(2U, 254U));
    CHECK(log.calls == 0U);
    CHECK(mojo8_audio_dmc_set_level(ctx, 1U, 0U) == MOJO8_OK);
    play.loop = true;
    CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_OK);
    for (unsigned i = 0U; i < 63U; ++i) {
        check_constant(ctx, 1U, scaled(2U * i, 254U));
    }
    check_constant(ctx, 1024U, scaled(126U, 254U));
    CHECK(mojo8_audio_dmc_is_active(ctx, 1U));
    CHECK(mojo8_audio_dmc_stop(ctx, 1U) == MOJO8_OK);
    CHECK(!mojo8_audio_dmc_is_active(ctx, 1U));
    check_constant(ctx, 16U, scaled(126U, 254U));
    play.loop = false;
    play.irq_enabled = false;
    CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_OK);
    check_constant(ctx, 8U, scaled(126U, 254U));
    CHECK(!mojo8_audio_dmc_is_active(ctx, 1U) && log.calls == 0U);

    play.irq_enabled = true;
    for (unsigned pass = 0U; pass < 2U; ++pass) {
        log.cancel_next = pass == 1U;
        CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
        int16_t pcm[8];
        CHECK(mojo8_audio_render(ctx, pcm, 8U) == MOJO8_OK);
        CHECK(log.calls == 2U + pass);
    }
    CHECK(log.order[0] == 0U && log.order[1] == 1U && log.order[2] == 0U);
    mojo8_destroy(ctx);

    /* Both callbacks occur in one PCM frame. The DAC ramp 0,2,...,16,...,2 averages 8. */
    cfg.audio.clock_hz *= 16U;
    ctx = create_context(&cfg);
    log = (finish_log_t){.owner = ctx, .chain = true};
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, data, 2U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_OK);
    check_constant(ctx, 1U, scaled(8U, 254U));
    CHECK(log.calls == 2U && !mojo8_audio_dmc_is_active(ctx, 1U));
    check_constant(ctx, 1U, 0);
    mojo8_destroy(ctx);
}

static void change_mute_on_finish(mojo8_context_t* ctx, uint8_t ch, void* user_data) {
    const bool muted = *(const bool*)user_data;
    CHECK(ch == 0U && !mojo8_audio_dmc_is_active(ctx, ch));
    CHECK(mojo8_audio_is_muted(ctx) != muted);
    CHECK(mojo8_audio_set_muted(ctx, muted) == MOJO8_OK);
}

static void test_dmc_mute(bool mute_on_finish, uint32_t cycles_per_frame) {
    mojo8_config_t cfg = raw_config(0U, 0U, 0U, 1U);
    cfg.audio.sample_rate = 9600U;
    cfg.audio.clock_hz = cfg.audio.sample_rate * cycles_per_frame;
    cfg.audio.on_dmc_finish = change_mute_on_finish;
    cfg.audio.callback_user_data = &mute_on_finish;
    const mojo8_dmc_play_t play = {.timer_period = 1U, .sample_length = 1U, .irq_enabled = true};

    /* A zero byte drops the DAC from 64 to 48 on cycle 8. That cycle ends frame 8
     * at 9600 Hz, or falls inside frame 3 at 28800 Hz (levels 52, 50, 48). */
    enum { frames = 10 };
    const uint8_t single[frames] = {64, 62, 60, 58, 56, 54, 52, 50, 48, 48};
    const uint8_t triple[frames] = {62, 56, 50, 48, 48, 48, 48, 48, 48, 48};
    const uint8_t* levels = cycles_per_frame == 1U ? single : triple;
    const size_t callback_frame = cycles_per_frame == 1U ? 8U : 3U;
    int16_t whole[frames], split[frames];
    for (unsigned pass = 0U; pass < 2U; ++pass) {
        mojo8_context_t* ctx = create_context(&cfg);
        CHECK(mojo8_audio_set_muted(ctx, !mute_on_finish) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_set_level(ctx, 0U, 64U) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
        if (pass == 0U) {
            CHECK(mojo8_audio_render(ctx, whole, frames) == MOJO8_OK);
        } else {
            for (size_t i = 0U; i < frames; ++i) {
                CHECK(mojo8_audio_render(ctx, &split[i], 1U) == MOJO8_OK);
            }
        }
        CHECK(mojo8_audio_is_muted(ctx) == mute_on_finish);
        mojo8_destroy(ctx);
    }
    CHECK(memcmp(whole, split, sizeof(whole)) == 0);
    for (size_t i = 0U; i < frames; ++i) {
        const bool muted = i < callback_frame ? !mute_on_finish : mute_on_finish;
        CHECK(whole[i] == (muted ? 0 : scaled(levels[i], 127U)));
    }
}

static void test_fractional_clock(void) {
    /* 12 kHz / 8 kHz alternates one and two cycles per frame. Each adjacent
     * pair in the ramp is averaged before rounding to the output scale. */
    mojo8_config_t cfg = raw_config(0U, 0U, 0U, 1U);
    cfg.audio.sample_rate = 8000U;
    cfg.audio.clock_hz = 12000U;
    mojo8_context_t* ctx = create_context(&cfg);
    const uint8_t byte = 0xFFU;
    const mojo8_dmc_play_t play = {.timer_period = 1U, .sample_length = 1U};
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, &byte, 1U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
    const uint8_t levels[] = {0U, 3U, 6U, 9U, 12U, 15U, 16U};
    for (size_t i = 0U; i < sizeof(levels) / sizeof(levels[0]); ++i) {
        check_constant(ctx, 1U, scaled(levels[i], 127U));
    }
    mojo8_destroy(ctx);
}

static void test_panning(uint8_t channels) {
    mojo8_config_t cfg = raw_config(0U, 0U, 0U, 1U);
    cfg.audio.output_channels = channels;
    cfg.audio.dmc_memory_bytes = 0U;
    mojo8_context_t* ctx = create_context(&cfg);
    const mojo8_dmc_play_t play = {.timer_period = 1U, .sample_length = 1U};
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_dmc_set_level(ctx, 0U, 127U) == MOJO8_OK);
    const mojo8_audio_pan_t pans[] = {
        MOJO8_PAN_CENTER, MOJO8_PAN_LEFT, MOJO8_PAN_RIGHT, MOJO8_PAN_OFF,
    };
    for (size_t i = 0U; i < 4U; ++i) {
        int16_t pcm[2] = {-1, -1};
        CHECK(mojo8_audio_dmc_set_pan(ctx, 0U, pans[i]) == MOJO8_OK);
        CHECK(mojo8_audio_render(ctx, pcm, 1U) == MOJO8_OK);
        if (channels == 1U) {
            CHECK(pcm[0] == (pans[i] == MOJO8_PAN_OFF ? 0 : INT16_MAX));
            CHECK(pcm[1] == -1);
        } else {
            CHECK(pcm[0] == (i == 0U || i == 1U ? INT16_MAX : 0));
            CHECK(pcm[1] == (i == 0U || i == 2U ? INT16_MAX : 0));
        }
    }
    mojo8_destroy(ctx);
}

static void test_mixers(void) {
    mojo8_config_t cfg = raw_config(5U, 0U, 0U, 0U);
    const mojo8_pulse_params_t p = pulse(2047U, MOJO8_DUTY_75);
    /* Section 8.1 at pulse sums 15, 30, 45, 60 and 75. */
    const int16_t compressed[] = {4895, 8470, 11195, 13342, 15077};
    for (unsigned pass = 0U; pass < 2U; ++pass) {
        cfg.audio.mixer = pass == 0U ? MOJO8_AUDIO_MIXER_LINEAR : MOJO8_AUDIO_MIXER_NES_NONLINEAR;
        mojo8_context_t* ctx = create_context(&cfg);
        /* Start all dividers together. Silent channels also advance their phase. */
        mojo8_pulse_params_t silent = p;
        silent.pan = MOJO8_PAN_OFF;
        for (uint8_t i = 0U; i < 5U; ++i) {
            CHECK(mojo8_audio_set_pulse(ctx, i, &silent) == MOJO8_OK);
        }
        for (uint8_t i = 0U; i < 5U; ++i) {
            CHECK(mojo8_audio_set_pulse(ctx, i, &p) == MOJO8_OK);
            check_constant(ctx, 1U, pass == 0U ? scaled(i + 1U, 5U) : compressed[i]);
        }
        mojo8_destroy(ctx);
    }

    cfg = raw_config(2U, 1U, 1U, 1U);
    cfg.audio.mixer = MOJO8_AUDIO_MIXER_NES_NONLINEAR;
    mojo8_context_t* ctx = create_context(&cfg);
    /* Compare the same 0 -> 15 transitions above each DMC baseline. */
    int16_t triangle[2], noise[2];
    for (unsigned pass = 0U; pass < 2U; ++pass) {
        CHECK(mojo8_reset(ctx) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_set_level(ctx, 0U, pass == 0U ? 0U : 127U) == MOJO8_OK);
        const int16_t base = pass == 0U ? 0 : 18817;
        check_constant(ctx, 1U, base);
        mojo8_triangle_params_t t = {.enabled = true, .timer_period = 2U};
        CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
        int16_t pcm[46];
        CHECK(mojo8_audio_render(ctx, pcm, 46U) == MOJO8_OK);
        CHECK(pcm[0] == base && pcm[45] == (pass == 0U ? 8074 : 22325));
        triangle[pass] = (int16_t)(pcm[45] - base);
        t.pan = MOJO8_PAN_OFF;
        CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
        const mojo8_noise_params_t n = {
            .enabled = true, .timer_period = 1U,
            .envelope = {.constant_volume = true, .volume_or_period = 15U},
        };
        CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_OK);
        CHECK(mojo8_audio_render(ctx, pcm, 2U) == MOJO8_OK);
        CHECK(pcm[0] == base && pcm[1] == (pass == 0U ? 5716 : 21258));
        noise[pass] = (int16_t)(pcm[1] - base);
    }
    CHECK(triangle[1] < triangle[0] && noise[1] < noise[0]);
    mojo8_destroy(ctx);
}

static void test_peak_mix(uint32_t rate, mojo8_audio_mixer_t mixer) {
    mojo8_config_t cfg = raw_config(UINT8_MAX, UINT8_MAX, UINT8_MAX, UINT8_MAX);
    cfg.audio.clock_hz = 50000000U;
    cfg.audio.sample_rate = rate;
    cfg.audio.mixer = mixer;
    mojo8_context_t* ctx = create_context(&cfg);
    const uint32_t cycles = cfg.audio.clock_hz / rate;
    /* After one frame the triangle has advanced 15 steps. Hold that peak
     * while all pulses and noise sources reach their high steps together. */
    mojo8_triangle_params_t t = {.enabled = true, .timer_period = (uint16_t)(cycles / 16U)};
    const mojo8_pulse_params_t p = pulse(2047U, MOJO8_DUTY_75);
    const mojo8_noise_params_t n = {
        .enabled = true, .timer_period = (uint16_t)cycles,
        .envelope = {.constant_volume = true, .volume_or_period = 15U},
    };
    const mojo8_dmc_play_t play = {.timer_period = UINT16_MAX, .sample_length = 1U};
    for (uint8_t i = 0U; i < UINT8_MAX; ++i) {
        CHECK(mojo8_audio_set_pulse(ctx, i, &p) == MOJO8_OK);
        CHECK(mojo8_audio_set_triangle(ctx, i, &t) == MOJO8_OK);
        CHECK(mojo8_audio_set_noise(ctx, i, &n) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_set_level(ctx, i, 127U) == MOJO8_OK);
        CHECK(mojo8_audio_dmc_start(ctx, i, &play) == MOJO8_OK);
    }
    int16_t pcm[3];
    CHECK(mojo8_audio_render(ctx, pcm, 1U) == MOJO8_OK && pcm[0] > 0);
    t.enabled = false;
    for (uint8_t i = 0U; i < UINT8_MAX; ++i) {
        CHECK(mojo8_audio_set_triangle(ctx, i, &t) == MOJO8_OK);
    }
    CHECK(mojo8_audio_render(ctx, pcm, 3U) == MOJO8_OK);
    CHECK(pcm[0] > 0 && pcm[1] > 0 && pcm[2] == INT16_MAX);
    mojo8_destroy(ctx);
}

static void test_filter(uint32_t rate) {
    mojo8_config_t cfg = raw_config(1U, 0U, 0U, 1U);
    cfg.audio.clock_hz = 1789773U;
    cfg.audio.sample_rate = rate;
    cfg.audio.enable_filter = true;
    mojo8_context_t* ctx = create_context(&cfg);
    CHECK(mojo8_audio_dmc_set_level(ctx, 0U, 127U) == MOJO8_OK);
    int16_t pcm[8192];
    CHECK(mojo8_audio_render(ctx, pcm, 8192U) == MOJO8_OK);
    CHECK(pcm[0] > 0);
    for (size_t i = 8000U; i < 8192U; ++i) {
        CHECK(pcm[i] == 0);
    }
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    const mojo8_pulse_params_t p = pulse(253U, MOJO8_DUTY_50);
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_render(ctx, pcm, 8192U) == MOJO8_OK);
    int32_t low = 0, high = 0;
    for (size_t i = 4096U; i < 8192U; ++i) {
        if (pcm[i] < low) {
            low = pcm[i];
        }
        if (pcm[i] > high) {
            high = pcm[i];
        }
    }
    CHECK(high > 5000 && low < -5000);
    CHECK(high + low < high / 10 && high + low > low / 10);
    mojo8_destroy(ctx);
}

static void start_audio(mojo8_context_t* ctx) {
    mojo8_pulse_params_t p = pulse(253U, MOJO8_DUTY_25);
    p.pan = MOJO8_PAN_LEFT;
    p.envelope = (mojo8_audio_envelope_t){.restart = true};
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    p = pulse(507U, MOJO8_DUTY_50);
    p.pan = MOJO8_PAN_RIGHT;
    CHECK(mojo8_audio_set_pulse(ctx, 1U, &p) == MOJO8_OK);
    const mojo8_triangle_params_t t = {.enabled = true, .timer_period = 126U};
    const mojo8_noise_params_t n = {
        .enabled = true, .timer_period = 101U,
        .envelope = {.constant_volume = true, .volume_or_period = 5U},
    };
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_OK);
    const uint8_t data[] = {0xF3U, 0x9AU};
    const mojo8_dmc_play_t play = {
        .timer_period = 800U, .sample_length = 2U, .irq_enabled = true,
    };
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, data, 2U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
}

static void test_audio(uint8_t channels) {
    mojo8_config_t cfg = make_config(160U, 144U, 4U);
    cfg.audio.output_channels = channels;
    finish_log_t first = {0}, second = {0};
    cfg.audio.on_dmc_finish = dmc_finish;
    cfg.audio.callback_user_data = &first;
    mojo8_context_t* a = create_context(&cfg);
    cfg.audio.callback_user_data = &second;
    mojo8_context_t* b = create_context(&cfg);
    first.owner = a;
    second.owner = b;
    enum { frames = 256 };
    int16_t pcm[frames * 2];
    int16_t reference[frames * 2];
    const size_t samples = (size_t)frames * channels;
    const size_t bytes = samples * sizeof(pcm[0]);

    CHECK(mojo8_audio_render(NULL, pcm, frames) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_render(a, NULL, frames) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_render(a, NULL, 0U) == MOJO8_OK);
    CHECK(mojo8_audio_set_muted(NULL, true) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_is_muted(NULL));
    CHECK(!mojo8_audio_is_muted(a));
    start_audio(a);
    start_audio(b);

    /* Splitting a render must preserve phase and interleaved sample order. */
    memset(pcm, 0xAA, sizeof(pcm));
    memset(reference, 0x55, sizeof(reference));
    CHECK(mojo8_audio_render(a, pcm, frames) == MOJO8_OK);
    const size_t chunks[] = {1U, 7U, 13U, 64U, 171U};
    size_t offset = 0U;
    for (size_t i = 0U; i < sizeof(chunks) / sizeof(chunks[0]); ++i) {
        CHECK(mojo8_audio_render(b, NULL, 0U) == MOJO8_OK);
        CHECK(mojo8_step_frame(b) == MOJO8_OK);
        CHECK(mojo8_audio_render(b, reference + offset * channels, chunks[i]) == MOJO8_OK);
        offset += chunks[i];
    }
    CHECK(offset == frames && first.calls == 0U && second.calls == 0U);
    CHECK(memcmp(pcm, reference, bytes) == 0);
    for (size_t channel = 0U; channel < channels; ++channel) {
        bool positive = false;
        bool negative = false;
        for (size_t i = channel; i < samples; i += channels) {
            positive |= pcm[i] > 0;
            negative |= pcm[i] < 0;
        }
        CHECK(positive && negative);
    }

    CHECK(mojo8_audio_set_muted(a, true) == MOJO8_OK);
    CHECK(mojo8_audio_is_muted(a));
    CHECK(mojo8_audio_render(a, NULL, 0U) == MOJO8_OK);
    CHECK(mojo8_audio_render(a, pcm, frames) == MOJO8_OK);
    for (size_t i = 0U; i < samples; ++i) {
        CHECK(pcm[i] == 0);
    }
    CHECK(mojo8_audio_render(b, reference, frames) == MOJO8_OK);
    CHECK(first.calls == 1U && second.calls == 1U && mojo8_audio_is_muted(a));
    CHECK(!mojo8_audio_dmc_is_active(a, 0U));
    CHECK(mojo8_audio_set_muted(a, false) == MOJO8_OK);
    CHECK(mojo8_audio_render(a, pcm, frames) == MOJO8_OK);
    CHECK(mojo8_audio_render(b, reference, frames) == MOJO8_OK);
    CHECK(memcmp(pcm, reference, bytes) == 0);
    CHECK(mojo8_audio_set_muted(a, true) == MOJO8_OK);
    CHECK(mojo8_reset(a) == MOJO8_OK);
    CHECK(!mojo8_audio_is_muted(a));
    memset(pcm, 0xAA, bytes);
    CHECK(mojo8_audio_render(a, pcm, frames) == MOJO8_OK);
    for (size_t i = 0U; i < samples; ++i) {
        CHECK(pcm[i] == 0);
    }
    mojo8_destroy(a);
    mojo8_destroy(b);
}

/* ---- Read-only inspection ---- */

/* Check the entire object representation on failure, including any padding.
 * Never interpret the sentinel as a bool or an enum. */
#define CHECK_UNTOUCHED(out, call, error)                                         \
    do {                                                                          \
        unsigned char sentinel[sizeof(out)];                                      \
        memset(sentinel, 0xA5, sizeof(sentinel));                                 \
        memset(&(out), 0xA5, sizeof(out));                                        \
        CHECK((call) == (error));                                                 \
        CHECK(memcmp(&(out), sentinel, sizeof(out)) == 0);                        \
    } while (0)

static mojo8_config_t inspection_config(void) {
    mojo8_config_t cfg = raw_config(2U, 2U, 2U, 2U);
    cfg.audio.dmc_memory_bytes = 4U;
    cfg.video = make_config(32U, 24U, 32U).video;
    cfg.video.attribute_cell_width = 12U; /* 4x3 tiles, 3x2 blocks with partial edges. */
    cfg.video.tiles_per_pattern_table = 257U;
    cfg.video.obj_palette_count = 2U;
    cfg.video.max_sprites = 2U;
    cfg.video.max_sprites_per_scanline = 2U;
    return cfg;
}

static void test_inspection_errors(void) {
    mojo8_config_t cfg = inspection_config();
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_video_registers_t regs;
    mojo8_sprite_t sprite;
    uint8_t pixels[65], colors[5], blocks[7], block;
    uint16_t tiles[13], tile;

#define INVALID(out, call) CHECK_UNTOUCHED(out, call, MOJO8_ERR_INVALID_ARG)
#define RANGE(out, call) CHECK_UNTOUCHED(out, call, MOJO8_ERR_OUT_OF_RANGE)
    INVALID(regs, mojo8_video_get_registers(NULL, &regs));
    CHECK(mojo8_video_get_registers(ctx, NULL) == MOJO8_ERR_INVALID_ARG);
    INVALID(pixels, mojo8_video_get_pattern_tile(NULL, 0U, 0U, pixels, 64U));
    CHECK(mojo8_video_get_pattern_tile(ctx, 0U, 0U, NULL, 64U) == MOJO8_ERR_INVALID_ARG);
    INVALID(pixels, mojo8_video_get_pattern_tile(ctx, 0U, 0U, pixels, 63U));
    INVALID(pixels, mojo8_video_get_pattern_tile(ctx, 0U, 0U, pixels, 65U));
    RANGE(pixels, mojo8_video_get_pattern_tile(ctx, 2U, 0U, pixels, 64U));
    RANGE(pixels, mojo8_video_get_pattern_tile(ctx, 0U, 257U, pixels, 64U));

    INVALID(colors, mojo8_video_get_bg_palette(NULL, 0U, colors, 4U));
    CHECK(mojo8_video_get_bg_palette(ctx, 0U, NULL, 4U) == MOJO8_ERR_INVALID_ARG);
    INVALID(colors, mojo8_video_get_bg_palette(ctx, 0U, colors, 3U));
    INVALID(colors, mojo8_video_get_bg_palette(ctx, 0U, colors, 5U));
    RANGE(colors, mojo8_video_get_bg_palette(ctx, 4U, colors, 4U));
    INVALID(colors, mojo8_video_get_obj_palette(NULL, 0U, colors, 4U));
    CHECK(mojo8_video_get_obj_palette(ctx, 0U, NULL, 4U) == MOJO8_ERR_INVALID_ARG);
    INVALID(colors, mojo8_video_get_obj_palette(ctx, 0U, colors, 3U));
    INVALID(colors, mojo8_video_get_obj_palette(ctx, 0U, colors, 5U));
    RANGE(colors, mojo8_video_get_obj_palette(ctx, 2U, colors, 4U));

    INVALID(tile, mojo8_video_get_nametable_tile(NULL, 0U, 0U, 0U, &tile));
    CHECK(mojo8_video_get_nametable_tile(ctx, 0U, 0U, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    RANGE(tile, mojo8_video_get_nametable_tile(ctx, 2U, 0U, 0U, &tile));
    RANGE(tile, mojo8_video_get_nametable_tile(ctx, 0U, 4U, 0U, &tile));
    RANGE(tile, mojo8_video_get_nametable_tile(ctx, 0U, 0U, 3U, &tile));
    INVALID(block, mojo8_video_get_nametable_block(NULL, 0U, 0U, 0U, &block));
    CHECK(mojo8_video_get_nametable_block(ctx, 0U, 0U, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    RANGE(block, mojo8_video_get_nametable_block(ctx, 2U, 0U, 0U, &block));
    RANGE(block, mojo8_video_get_nametable_block(ctx, 0U, 3U, 0U, &block));
    RANGE(block, mojo8_video_get_nametable_block(ctx, 0U, 0U, 2U, &block));

    INVALID(tiles, mojo8_video_read_nametable_tiles(NULL, 0U, tiles, 12U));
    CHECK(mojo8_video_read_nametable_tiles(ctx, 0U, NULL, 12U) == MOJO8_ERR_INVALID_ARG);
    INVALID(tiles, mojo8_video_read_nametable_tiles(ctx, 0U, tiles, 11U));
    INVALID(tiles, mojo8_video_read_nametable_tiles(ctx, 0U, tiles, 13U));
    RANGE(tiles, mojo8_video_read_nametable_tiles(ctx, 2U, tiles, 12U));
    INVALID(blocks, mojo8_video_read_nametable_blocks(NULL, 0U, blocks, 6U));
    CHECK(mojo8_video_read_nametable_blocks(ctx, 0U, NULL, 6U) == MOJO8_ERR_INVALID_ARG);
    INVALID(blocks, mojo8_video_read_nametable_blocks(ctx, 0U, blocks, 5U));
    INVALID(blocks, mojo8_video_read_nametable_blocks(ctx, 0U, blocks, 7U));
    RANGE(blocks, mojo8_video_read_nametable_blocks(ctx, 2U, blocks, 6U));
    INVALID(sprite, mojo8_video_get_sprite(NULL, 0U, &sprite));
    CHECK(mojo8_video_get_sprite(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    RANGE(sprite, mojo8_video_get_sprite(ctx, 2U, &sprite));

#define CHECK_CHANNEL_ERRORS(getter, type, count)                                \
    do {                                                                          \
        type status;                                                              \
        INVALID(status, getter(NULL, 0U, &status));                               \
        CHECK(getter(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);                    \
        RANGE(status, getter(ctx, count, &status));                               \
    } while (0)
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_pulse_status, mojo8_pulse_status_t, 2U);
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_triangle_status, mojo8_triangle_status_t, 2U);
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_noise_status, mojo8_noise_status_t, 2U);
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_dmc_status, mojo8_dmc_status_t, 2U);
    mojo8_destroy(ctx);

    /* These arrays have no backing storage. BG palettes remain accessible. */
    cfg = raw_config(0U, 0U, 0U, 0U);
    cfg.video.nametable_count = 1U;
    cfg.video.max_sprites = 0U;
    cfg.video.max_sprites_per_scanline = 0U;
    cfg.video.obj_palette_count = 0U;
    ctx = create_context(&cfg);
    CHECK(mojo8_video_get_registers(ctx, &regs) == MOJO8_OK);
    CHECK(regs.mirroring == MOJO8_MIRROR_SINGLE);
    CHECK(mojo8_video_get_bg_palette(ctx, 0U, colors, 4U) == MOJO8_OK);
    RANGE(colors, mojo8_video_get_obj_palette(ctx, 0U, colors, 4U));
    RANGE(sprite, mojo8_video_get_sprite(ctx, 0U, &sprite));
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_pulse_status, mojo8_pulse_status_t, 0U);
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_triangle_status, mojo8_triangle_status_t, 0U);
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_noise_status, mojo8_noise_status_t, 0U);
    CHECK_CHANNEL_ERRORS(mojo8_audio_get_dmc_status, mojo8_dmc_status_t, 0U);
    mojo8_destroy(ctx);

    /* OBJ palette storage can also exist independently of OAM. */
    cfg.video.obj_palette_count = 1U;
    cfg.video.nametable_count = 4U;
    ctx = create_context(&cfg);
    CHECK(mojo8_video_get_registers(ctx, &regs) == MOJO8_OK);
    CHECK(regs.mirroring == MOJO8_MIRROR_HORIZONTAL);
    CHECK(mojo8_video_get_obj_palette(ctx, 0U, colors, 4U) == MOJO8_OK);
    RANGE(sprite, mojo8_video_get_sprite(ctx, 0U, &sprite));
    mojo8_destroy(ctx);
#undef CHECK_CHANNEL_ERRORS
#undef RANGE
#undef INVALID
}

static void check_disabled_reads(const mojo8_context_t* ctx, mojo8_status_t error) {
    mojo8_sprite_t sprite;
    uint16_t tile;
    uint8_t block;
    CHECK_UNTOUCHED(sprite, mojo8_video_get_sprite(ctx, 0U, &sprite), error);
    CHECK_UNTOUCHED(tile, mojo8_video_get_nametable_tile(ctx, 0U, 0U, 0U, &tile), error);
    CHECK_UNTOUCHED(block, mojo8_video_get_nametable_block(ctx, 0U, 0U, 0U, &block), error);

    /* A zero count matches the empty layout, a nonzero count does not. */
    for (uint8_t count = 0; count <= 1U; ++count) {
        uint8_t pixels[1], colors[1], blocks[1];
        uint16_t tiles[1];
        CHECK_UNTOUCHED(pixels, mojo8_video_get_pattern_tile(ctx, 0U, 0U, pixels, count), error);
        CHECK_UNTOUCHED(colors, mojo8_video_get_bg_palette(ctx, 0U, colors, count), error);
        CHECK_UNTOUCHED(colors, mojo8_video_get_obj_palette(ctx, 0U, colors, count), error);
        CHECK_UNTOUCHED(tiles, mojo8_video_read_nametable_tiles(ctx, 0U, tiles, count), error);
        CHECK_UNTOUCHED(blocks, mojo8_video_read_nametable_blocks(ctx, 0U, blocks, count), error);
    }
}

static void test_audio_only_video_inspection(void) {
    mojo8_config_t cfg = inspection_config();
    cfg.video = (mojo8_video_config_t){0};
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_video_registers_t regs;
    CHECK_UNTOUCHED(regs, mojo8_video_get_registers(NULL, &regs), MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_registers(ctx, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_registers(ctx, &regs) == MOJO8_OK);
    CHECK(regs.bg_scroll_x == 0U && regs.bg_scroll_y == 0U);
    CHECK(regs.sprite_offset_x == 0 && regs.sprite_offset_y == 0);
    CHECK(regs.mirroring == MOJO8_MIRROR_SINGLE && regs.sprite_mode == MOJO8_SPRITE_MODE_8X8);
    CHECK(regs.backdrop_color == 0U && regs.bg_pattern_table == 0U && regs.obj_pattern_table == 0U);

    check_disabled_reads(NULL, MOJO8_ERR_INVALID_ARG);
    check_disabled_reads(ctx, MOJO8_ERR_INVALID_CONFIG);
    CHECK(mojo8_video_get_sprite(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_nametable_tile(ctx, 0U, 0U, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_nametable_block(ctx, 0U, 0U, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    for (uint8_t count = 0; count <= 1U; ++count) {
        CHECK(mojo8_video_get_pattern_tile(ctx, 0U, 0U, NULL, count) == MOJO8_ERR_INVALID_ARG);
        CHECK(mojo8_video_get_bg_palette(ctx, 0U, NULL, count) == MOJO8_ERR_INVALID_ARG);
        CHECK(mojo8_video_get_obj_palette(ctx, 0U, NULL, count) == MOJO8_ERR_INVALID_ARG);
        CHECK(mojo8_video_read_nametable_tiles(ctx, 0U, NULL, count) == MOJO8_ERR_INVALID_ARG);
        CHECK(mojo8_video_read_nametable_blocks(ctx, 0U, NULL, count) == MOJO8_ERR_INVALID_ARG);
    }
    mojo8_destroy(ctx);
#undef CHECK_UNTOUCHED
}

typedef struct {
    uint8_t pixels[64];
    uint8_t bg[4];
    uint8_t obj[4];
    uint16_t tiles[12];
    uint8_t blocks[6];
    mojo8_sprite_t sprite;
} inspection_vram_t;

static const inspection_vram_t empty_vram = {.sprite = {.y = MOJO8_SPRITE_HIDDEN_Y}};
static const inspection_vram_t written_vram[2] = {
    {
        .pixels = {[0] = 1U, [8] = 3U, [63] = 2U},
        .bg = {8U, 11U, 12U, 13U}, .obj = {9U, 21U, 22U, 23U},
        .tiles = {0U, 3U, 2U, 4U, 1U, 0U, 6U, 5U, 2U, 7U, 8U, 256U},
        .blocks = {0U, 1U, 2U, 3U, 0U, 1U},
        .sprite = {11U, 22U, 256U, 1U, MOJO8_SPRITE_FLAG_FLIP_V},
    },
    {
        .pixels = {[1] = 2U, [27] = 1U, [63] = 3U},
        .bg = {7U, 6U, 5U, 4U}, .obj = {30U, 31U, 29U, 28U},
        .tiles = {256U, 9U, 8U, 7U, 6U, 5U, 4U, 3U, 2U, 1U, 0U, 255U},
        .blocks = {3U, 2U, 1U, 0U, 3U, 2U},
        .sprite = {65534U, 42U, 5U, 0U, MOJO8_SPRITE_FLAG_FLIP_H | MOJO8_SPRITE_FLAG_BEHIND_BG},
    },
};

static void write_inspection_video(mojo8_context_t* ctx) {
    CHECK(mojo8_video_set_bg_scroll(ctx, UINT32_MAX, 65537U) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_offset(ctx, INT32_MIN, INT32_MAX) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_mode(ctx, MOJO8_SPRITE_MODE_8X16) == MOJO8_OK);
    CHECK(mojo8_video_set_backdrop_color(ctx, 31U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_pattern_table(ctx, 1U) == MOJO8_OK);
    mojo8_video_registers_t regs;
    CHECK(mojo8_video_get_registers(ctx, &regs) == MOJO8_OK);
    CHECK(regs.bg_pattern_table == 1U && regs.obj_pattern_table == 0U);
    CHECK(mojo8_video_set_bg_pattern_table(ctx, 0U) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_pattern_table(ctx, 1U) == MOJO8_OK);
    /* Physical nametable 1 must remain readable even when it isn't mapped. */
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_SINGLE) == MOJO8_OK);
    for (uint8_t i = 0U; i < 2U; ++i) {
        const inspection_vram_t* v = &written_vram[i];
        CHECK(mojo8_video_set_pattern_tile(ctx, i, 256U, v->pixels, 64U) == MOJO8_OK);
        CHECK(mojo8_video_set_bg_palette(ctx, i, v->bg, 4U) == MOJO8_OK);
        CHECK(mojo8_video_set_obj_palette(ctx, i, v->obj, 4U) == MOJO8_OK);
        CHECK(mojo8_video_write_nametable_tiles(ctx, i, v->tiles, 12U) == MOJO8_OK);
        CHECK(mojo8_video_write_nametable_blocks(ctx, i, v->blocks, 6U) == MOJO8_OK);
        CHECK(mojo8_video_set_sprite(ctx, i, &v->sprite) == MOJO8_OK);
    }
}

static void check_inspection_video(const mojo8_context_t* ctx, bool reset, bool cleared) {
    mojo8_video_registers_t r;
    CHECK(mojo8_video_get_registers(ctx, &r) == MOJO8_OK);
    CHECK(r.bg_scroll_x == (reset ? 0U : UINT32_MAX));
    CHECK(r.bg_scroll_y == (reset ? 0U : 65537U));
    CHECK(r.sprite_offset_x == (reset ? 0 : INT32_MIN));
    CHECK(r.sprite_offset_y == (reset ? 0 : INT32_MAX));
    CHECK(r.mirroring == (reset ? MOJO8_MIRROR_HORIZONTAL : MOJO8_MIRROR_SINGLE));
    CHECK(r.sprite_mode == (reset ? MOJO8_SPRITE_MODE_8X8 : MOJO8_SPRITE_MODE_8X16));
    CHECK(r.backdrop_color == (reset ? 0U : 31U));
    CHECK(r.bg_pattern_table == 0U && r.obj_pattern_table == (reset ? 0U : 1U));
    for (uint8_t i = 0U; i < 2U; ++i) {
        const inspection_vram_t* v = reset ? &empty_vram : &written_vram[i];
        inspection_vram_t out;
        memset(&out, 0xA5, sizeof(out));
        CHECK(mojo8_video_get_pattern_tile(ctx, i, 256U, out.pixels, 64U) == MOJO8_OK);
        CHECK(memcmp(out.pixels, v->pixels, sizeof(out.pixels)) == 0);
        CHECK(mojo8_video_get_bg_palette(ctx, i, out.bg, 4U) == MOJO8_OK);
        CHECK(memcmp(out.bg, v->bg, sizeof(out.bg)) == 0);
        CHECK(mojo8_video_get_obj_palette(ctx, i, out.obj, 4U) == MOJO8_OK);
        CHECK(memcmp(out.obj, v->obj, sizeof(out.obj)) == 0);
        CHECK(mojo8_video_read_nametable_tiles(ctx, i, out.tiles, 12U) == MOJO8_OK);
        CHECK(memcmp(out.tiles, v->tiles, sizeof(out.tiles)) == 0);
        CHECK(mojo8_video_read_nametable_blocks(ctx, i, out.blocks, 6U) == MOJO8_OK);
        CHECK(memcmp(out.blocks, v->blocks, sizeof(out.blocks)) == 0);
        for (uint16_t y = 0U; y < 3U; ++y) {
            for (uint16_t x = 0U; x < 4U; ++x) {
                uint16_t tile = UINT16_MAX;
                CHECK(mojo8_video_get_nametable_tile(ctx, i, x, y, &tile) == MOJO8_OK);
                CHECK(tile == v->tiles[y * 4U + x]);
            }
        }
        for (uint16_t y = 0U; y < 2U; ++y) {
            for (uint16_t x = 0U; x < 3U; ++x) {
                uint8_t block = UINT8_MAX;
                CHECK(mojo8_video_get_nametable_block(ctx, i, x, y, &block) == MOJO8_OK);
                CHECK(block == v->blocks[y * 3U + x]);
            }
        }
        CHECK(mojo8_video_get_sprite(ctx, i, &out.sprite) == MOJO8_OK);
        const mojo8_sprite_t* s = cleared ? &empty_vram.sprite : &v->sprite;
        CHECK(out.sprite.x == s->x && out.sprite.y == s->y);
        CHECK(out.sprite.tile_index == s->tile_index && out.sprite.palette == s->palette);
        CHECK(out.sprite.flags == s->flags);
    }
}

static void check_live_video(mojo8_context_t* ctx, uint8_t backdrop, uint16_t index) {
    mojo8_video_registers_t r;
    uint16_t tile;
    CHECK(mojo8_video_get_registers(ctx, &r) == MOJO8_OK && r.backdrop_color == backdrop);
    CHECK(mojo8_video_get_nametable_tile(ctx, 0U, 0U, 0U, &tile) == MOJO8_OK && tile == index);
}

static void inspect_scanline(mojo8_context_t* ctx, uint16_t y, void* user_data) {
    callback_log_t* log = user_data;
    CHECK(y == log->lines);
    ++log->lines;
    if (y == 0U) {
        check_live_video(ctx, BACKDROP, 0U);
        CHECK(mojo8_video_set_backdrop_color(ctx, 2U) == MOJO8_OK);
        CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, 0U, 1U) == MOJO8_OK);
        check_live_video(ctx, 2U, 1U);
    } else {
        check_live_video(ctx, 3U, 2U);
    }
}

static void inspect_hit(mojo8_context_t* ctx, uint16_t x, uint16_t y, void* user_data) {
    callback_log_t* log = user_data;
    CHECK(x == 4U && y == 0U);
    ++log->hits;
    check_live_video(ctx, 2U, 1U);
    CHECK(mojo8_video_set_backdrop_color(ctx, 3U) == MOJO8_OK);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, 0U, 2U) == MOJO8_OK);
    check_live_video(ctx, 3U, 2U);
}

static void test_inspection_callbacks(void) {
    callback_log_t log = {0};
    mojo8_config_t cfg = scene_config();
    cfg.video.on_scanline = inspect_scanline;
    cfg.video.on_sprite0_hit = inspect_hit;
    cfg.video.callback_user_data = &log;
    mojo8_context_t* ctx = create_scene(&cfg);
    put_sprite(ctx, 0U, 4U, 0U, 1U, 0U);
    CHECK(mojo8_video_render(ctx, log.frame, WIDTH) == MOJO8_OK);
    CHECK(log.lines == HEIGHT && log.hits == 1U);
    CHECK(log.frame[0] == BG && log.frame[WIDTH] == bg_colors[2]);
    CHECK(log.frame[WIDTH - 1] == 2U && log.frame[2 * WIDTH - 1] == 3U);
    mojo8_destroy(ctx);
}

static void check_reset_audio(const mojo8_context_t* ctx, uint8_t ch) {
    mojo8_pulse_status_t p;
    mojo8_triangle_status_t t;
    mojo8_noise_status_t n;
    mojo8_dmc_status_t d;
    CHECK(mojo8_audio_get_pulse_status(ctx, ch, &p) == MOJO8_OK);
    CHECK(!p.enabled && !p.audible && p.period_muted && p.timer_period == 0U);
    CHECK(p.duty == MOJO8_DUTY_12_5 && p.pan == MOJO8_PAN_CENTER);
    CHECK(p.volume == 0U && p.envelope_decay == 0U && p.length_remaining == 0U);
    CHECK(p.current_level == 0U);
    CHECK(mojo8_audio_get_triangle_status(ctx, ch, &t) == MOJO8_OK);
    CHECK(!t.enabled && !t.running && t.timer_period == 0U && t.pan == MOJO8_PAN_CENTER);
    CHECK(t.length_remaining == 0U && t.linear_remaining == 0U && t.current_level == 0U);
    CHECK(mojo8_audio_get_noise_status(ctx, ch, &n) == MOJO8_OK);
    CHECK(!n.enabled && !n.audible && n.timer_period == 0U && n.mode == MOJO8_NOISE_LONG);
    CHECK(n.pan == MOJO8_PAN_CENTER && n.volume == 0U && n.envelope_decay == 0U);
    CHECK(n.length_remaining == 0U && n.current_level == 0U);
    CHECK(mojo8_audio_get_dmc_status(ctx, ch, &d) == MOJO8_OK);
    CHECK(!d.active && !d.loop && !d.irq_enabled && d.timer_period == 0U);
    CHECK(d.pan == MOJO8_PAN_CENTER && d.level == 0U);
    CHECK(d.sample_offset == 0U && d.sample_length == 0U && d.bytes_remaining == 0U);
}

/* Only write channel 1. Channel 0 of each type must keep its reset values. */
static void write_inspection_audio(mojo8_context_t* ctx) {
    const mojo8_pulse_params_t pulse_params = {
        .enabled = true, .timer_period = 19U, .duty = MOJO8_DUTY_75, .pan = MOJO8_PAN_OFF,
        .envelope = {.restart = true}, .sweep = {.enabled = true, .shift = 1U},
        .length_enabled = true, .length_counter = 2U, .reload_length = true,
    };
    const mojo8_triangle_params_t triangle = {
        .enabled = true, .timer_period = 6U, .pan = MOJO8_PAN_RIGHT,
        .linear_enabled = true, .linear_reload = 4U, .reload_linear = true,
        .length_enabled = true, .length_counter = 2U, .reload_length = true,
    };
    const mojo8_noise_params_t noise = {
        .enabled = true, .timer_period = SEQ_TICK, .mode = MOJO8_NOISE_SHORT,
        .pan = MOJO8_PAN_LEFT, .envelope = {.restart = true, .volume_or_period = 1U},
        .length_enabled = true, .length_counter = 2U, .reload_length = true,
    };
    const mojo8_dmc_play_t play = {
        .timer_period = 32U, .sample_offset = 1U, .sample_length = 3U,
        .irq_enabled = true, .pan = MOJO8_PAN_LEFT,
    };
    const uint8_t data[] = {0xFFU, 0x00U, 0xFFU};
    CHECK(mojo8_audio_set_pulse(ctx, 1U, &pulse_params) == MOJO8_OK);
    CHECK(mojo8_audio_set_triangle(ctx, 1U, &triangle) == MOJO8_OK);
    CHECK(mojo8_audio_set_noise(ctx, 1U, &noise) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_write_memory(ctx, 1U, data, sizeof(data)) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_level(ctx, 1U, 32U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 1U, &play) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_pan(ctx, 1U, MOJO8_PAN_RIGHT) == MOJO8_OK);
    CHECK(mojo8_audio_set_muted(ctx, true) == MOJO8_OK);
    mojo8_pulse_status_t p;
    mojo8_triangle_status_t t;
    mojo8_noise_status_t n;
    mojo8_dmc_status_t d;
    /* Before the first cycle, the envelopes and linear counter await their first tick. */
    CHECK(mojo8_audio_get_pulse_status(ctx, 1U, &p) == MOJO8_OK);
    CHECK(p.enabled && !p.audible && p.timer_period == 19U && p.length_remaining == 2U);
    CHECK(mojo8_audio_get_triangle_status(ctx, 1U, &t) == MOJO8_OK);
    CHECK(t.enabled && !t.running && t.linear_remaining == 0U && t.length_remaining == 2U);
    CHECK(mojo8_audio_get_noise_status(ctx, 1U, &n) == MOJO8_OK);
    CHECK(n.enabled && !n.audible && n.envelope_decay == 0U && n.length_remaining == 2U);
    CHECK(mojo8_audio_get_dmc_status(ctx, 1U, &d) == MOJO8_OK);
    CHECK(d.active && d.level == 32U && d.bytes_remaining == 3U);
    check_constant(ctx, SEQ_TICK, 0);
    CHECK(mojo8_audio_get_pulse_status(ctx, 1U, &p) == MOJO8_OK);
    CHECK(p.audible && p.envelope_decay == 15U && p.length_remaining == 2U);
    CHECK(mojo8_audio_get_triangle_status(ctx, 1U, &t) == MOJO8_OK);
    CHECK(t.running && t.linear_remaining == 4U && t.length_remaining == 2U);
    CHECK(mojo8_audio_get_noise_status(ctx, 1U, &n) == MOJO8_OK);
    CHECK(n.audible && n.envelope_decay == 15U && n.length_remaining == 2U);
    check_constant(ctx, SEQ_TICK + 3U, 0);
}

/* Cycle 323: the first sweep has fired, the triangle has run for 163 cycles,
 * the LFSR has shifted twice and DMC has consumed ten bits (8 up, 2 down). */
static void check_inspection_audio(const mojo8_context_t* ctx) {
    mojo8_pulse_status_t p;
    mojo8_triangle_status_t t;
    mojo8_noise_status_t n;
    mojo8_dmc_status_t d;
    check_reset_audio(ctx, 0U);
    CHECK(mojo8_audio_get_pulse_status(ctx, 1U, &p) == MOJO8_OK);
    CHECK(p.enabled && p.audible && !p.period_muted && p.timer_period == 28U);
    CHECK(p.duty == MOJO8_DUTY_75 && p.pan == MOJO8_PAN_OFF && p.length_remaining == 1U);
    CHECK(p.envelope_decay == 14U && p.volume == 14U && p.current_level == 14U);
    CHECK(mojo8_audio_get_triangle_status(ctx, 1U, &t) == MOJO8_OK);
    CHECK(t.enabled && t.running && t.timer_period == 6U && t.pan == MOJO8_PAN_RIGHT);
    CHECK(t.length_remaining == 1U && t.linear_remaining == 3U && t.current_level == 8U);
    CHECK(mojo8_audio_get_noise_status(ctx, 1U, &n) == MOJO8_OK);
    CHECK(n.enabled && n.audible && n.timer_period == SEQ_TICK && n.mode == MOJO8_NOISE_SHORT);
    CHECK(n.pan == MOJO8_PAN_LEFT && n.envelope_decay == 15U && n.length_remaining == 1U);
    CHECK(n.volume == 15U && n.current_level == 15U);
    CHECK(mojo8_audio_get_dmc_status(ctx, 1U, &d) == MOJO8_OK);
    CHECK(d.active && !d.loop && d.irq_enabled && d.timer_period == 32U);
    CHECK(d.pan == MOJO8_PAN_RIGHT && d.level == 44U);
    CHECK(d.sample_offset == 1U && d.sample_length == 3U && d.bytes_remaining == 2U);
}

static void test_audio_only_status_inspection(void) {
    mojo8_config_t cfg = inspection_config();
    cfg.video = (mojo8_video_config_t){0};
    allocation_log_t log = {.fail_at = SIZE_MAX};
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &log};
    mojo8_context_t* ctx = create_context(&cfg);
    const size_t allocations = log.allocations;
    CHECK(!mojo8_video_is_enabled(ctx));
    write_inspection_audio(ctx);
    check_inspection_audio(ctx);

    const size_t size = mojo8_state_size(ctx);
    uint8_t* saved = malloc(size);
    CHECK(saved != NULL);
    CHECK(mojo8_state_save(ctx, saved, size, NULL) == MOJO8_OK);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    check_reset_audio(ctx, 1U);
    CHECK(mojo8_state_load(ctx, saved, size) == MOJO8_OK);
    check_inspection_audio(ctx); /* Every field must again match cycle 323. */
    CHECK(log.allocations == allocations && log.frees == 0U);
    free(saved);
    mojo8_destroy(ctx);
    CHECK(log.active_allocs == 0U);
}

static void test_inspection_round_trip(void) {
    mojo8_config_t cfg = inspection_config();
    allocation_log_t log = {.fail_at = SIZE_MAX};
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &log};
    mojo8_context_t* ctx = create_context(&cfg);
    const size_t allocations = log.allocations;
    const size_t size = mojo8_state_size(ctx);
    uint8_t* saved = malloc(size);
    uint8_t* after = malloc(size);
    CHECK(saved != NULL && after != NULL);
    write_inspection_video(ctx);
    write_inspection_audio(ctx);
    CHECK(mojo8_audio_is_muted(ctx));
    CHECK(mojo8_state_save(ctx, saved, size, NULL) == MOJO8_OK);
    check_inspection_video(ctx, false, false);
    check_inspection_audio(ctx);
    CHECK(mojo8_state_save(ctx, after, size, NULL) == MOJO8_OK);
    CHECK(memcmp(saved, after, size) == 0); /* No getter changed persistent state. */

    CHECK(mojo8_video_clear_sprites(ctx) == MOJO8_OK);
    check_inspection_video(ctx, false, true);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    check_inspection_video(ctx, true, true);
    check_reset_audio(ctx, 1U);
    CHECK(mojo8_state_load(ctx, saved, size) == MOJO8_OK);
    /* Mute is host state. All channel readings must still be identical. */
    CHECK(!mojo8_audio_is_muted(ctx));
    check_inspection_video(ctx, false, false);
    check_inspection_audio(ctx);
    CHECK(log.allocations == allocations && log.frees == 0U);
    free(after);
    free(saved);

    /* Reach the next half frame. Both length counters now gate nonzero volumes. */
    CHECK(mojo8_audio_set_muted(ctx, true) == MOJO8_OK);
    check_constant(ctx, 2U * SEQ_TICK - 3U, 0);
    mojo8_pulse_status_t p;
    mojo8_noise_status_t n;
    CHECK(mojo8_audio_get_pulse_status(ctx, 1U, &p) == MOJO8_OK);
    CHECK(p.enabled && !p.audible && !p.period_muted && p.length_remaining == 0U);
    CHECK(p.volume == 12U && p.envelope_decay == 12U && p.current_level == 0U);
    CHECK(mojo8_audio_get_noise_status(ctx, 1U, &n) == MOJO8_OK);
    CHECK(n.enabled && !n.audible && n.length_remaining == 0U);
    CHECK(n.volume == 14U && n.envelope_decay == 14U && n.current_level == 0U);
    mojo8_destroy(ctx);
    CHECK(log.active_allocs == 0U);
}

static void test_dmc_status(void) {
    const mojo8_config_t cfg = raw_config(0U, 0U, 0U, 1U);
    mojo8_context_t* ctx = create_context(&cfg);
    const uint8_t data[] = {0xFFU, 0U};
    mojo8_dmc_play_t play = {.timer_period = 2U, .sample_length = 2U, .pan = MOJO8_PAN_RIGHT};
    mojo8_dmc_status_t s;
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, data, sizeof(data)) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_level(ctx, 0U, 42U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_pan(ctx, 0U, MOJO8_PAN_LEFT) == MOJO8_OK);
    CHECK(mojo8_audio_get_dmc_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(!s.active && s.level == 42U && s.pan == MOJO8_PAN_LEFT && s.bytes_remaining == 0U);

    for (unsigned pass = 0U; pass < 2U; ++pass) {
        play.loop = pass != 0U;
        CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
        for (unsigned bit = 0U; bit <= 16U; ++bit) {
            const unsigned level = 42U + 2U * (bit <= 8U ? bit : 16U - bit);
            CHECK(mojo8_audio_get_dmc_status(ctx, 0U, &s) == MOJO8_OK);
            CHECK(s.active == mojo8_audio_dmc_is_active(ctx, 0U));
            CHECK(s.active == (bit < 16U || play.loop) && s.loop == play.loop);
            CHECK(s.sample_length == 2U && s.timer_period == 2U && s.pan == MOJO8_PAN_RIGHT);
            CHECK(s.bytes_remaining == (play.loop && bit == 16U ? 2U : 2U - bit / 8U));
            CHECK(s.level == level);
            if (bit < 16U) {
                check_constant(ctx, 2U, scaled(level, 127U));
            }
        }
    }
    check_constant(ctx, 2U, scaled(42U, 127U));
    CHECK(mojo8_audio_dmc_stop(ctx, 0U) == MOJO8_OK);
    CHECK(mojo8_audio_get_dmc_status(ctx, 0U, &s) == MOJO8_OK);
    CHECK(!s.active && s.bytes_remaining == 0U && s.level == 44U);
    CHECK(s.loop && s.sample_length == 2U && s.timer_period == 2U);
    mojo8_destroy(ctx);
}

/* ---- State format v1 (docs/state-spec.md, section 4) ----
 * Use the public API and independently computed wire offsets for scene_config().
 * The two nametables have 3x2 tiles and 3x2 attribute cells each. */
enum {
    STATE_PATTERNS = 103,
    STATE_TILES = STATE_PATTERNS + 2 * 5 * 64,
    STATE_BLOCKS = STATE_TILES + 2 * 6 * 2,
    STATE_BG = STATE_BLOCKS + 2 * 6,
    STATE_OBJ = STATE_BG + 4 * 4,
    STATE_OAM = STATE_OBJ + 4 * 4,
    STATE_AUDIO = STATE_OAM + 4 * 8,
    STATE_FILTER = STATE_AUDIO + 9,
    STATE_PULSE = STATE_AUDIO + 73,
    STATE_TRIANGLE = STATE_PULSE + 2 * 30,
    STATE_NOISE = STATE_TRIANGLE + 19,
    STATE_DMC = STATE_NOISE + 2 * 22,
    STATE_RAM = STATE_DMC + 39,
    STATE_BYTES = STATE_RAM + 16,
    STATE_SAMPLES = 223
};

static void state_put(uint8_t* dst, size_t bytes, uint64_t value) {
    for (size_t i = 0U; i < bytes; ++i) {
        dst[i] = (uint8_t)value;
        value >>= 8U;
    }
}

static uint64_t state_get(const uint8_t* src, size_t bytes) {
    uint64_t value = 0U;
    while (bytes > 0U) {
        value = (value << 8U) | src[--bytes];
    }
    return value;
}

/* Independent, bit-at-a-time IEEE CRC-32. Skip the checksum itself. */
static uint32_t state_crc(const uint8_t* data, size_t size) {
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0U; i < size; ++i) {
        if (i >= 20U && i < 24U) {
            continue;
        }
        crc ^= data[i];
        for (unsigned bit = 0U; bit < 8U; ++bit) {
            crc = (crc >> 1U) ^ ((crc & 1U) ? UINT32_C(0xEDB88320) : 0U);
        }
    }
    return crc ^ UINT32_MAX;
}

static void state_reseal(uint8_t* data, size_t size) {
    state_put(data + 20, 4U, state_crc(data, size));
}

typedef struct {
    uint8_t pixels[WIDTH * HEIGHT];
    int16_t pcm[2 * STATE_SAMPLES];
    mojo8_video_status_t status;
    uint64_t frame;
    uint32_t events[HEIGHT + 2]; /* Scanlines, sprite 0 hit, DMC finish in callback order. */
    size_t count;
} state_frame_t;

typedef struct {
    state_frame_t* output;
    const uint8_t* probe;
    size_t sample;
} state_host_t;

static void state_event(mojo8_context_t* ctx, state_host_t* host, uint32_t event) {
    state_frame_t* out = host->output;
    CHECK(out != NULL && out->count < HEIGHT + 2U);
    out->events[out->count++] = event;
    if (host->probe != NULL) {
        /* Use a complete, valid snapshot so only the render guard can reject it. */
        uint8_t buffer[STATE_BYTES];
        memset(buffer, 0xA5, sizeof(buffer));
        size_t written = SIZE_MAX;
        CHECK(mojo8_state_save(ctx, buffer, sizeof(buffer), &written) == MOJO8_ERR_INVALID_ARG);
        CHECK(written == SIZE_MAX);
        for (size_t i = 0U; i < sizeof(buffer); ++i) {
            CHECK(buffer[i] == 0xA5U);
        }
        CHECK(mojo8_state_load(ctx, host->probe, STATE_BYTES) == MOJO8_ERR_INVALID_ARG);
    }
}

static void state_scanline(mojo8_context_t* ctx, uint16_t y, void* user_data) {
    state_event(ctx, user_data, y);
    if (y == HEIGHT / 2) {
        const uint32_t scroll = WIDTH + 5U * (uint32_t)mojo8_get_frame_count(ctx);
        CHECK(mojo8_video_set_bg_scroll(ctx, scroll, 3U) == MOJO8_OK);
    }
}

static void state_hit(mojo8_context_t* ctx, uint16_t x, uint16_t y, void* user_data) {
    state_event(ctx, user_data, UINT32_C(0x10000) | ((uint32_t)y << 8U) | x);
}

static void state_finish(mojo8_context_t* ctx, uint8_t ch, void* user_data) {
    state_host_t* host = user_data;
    CHECK(ch == 0U && !mojo8_audio_dmc_is_active(ctx, ch));
    state_event(ctx, host, UINT32_C(0x20000) | (uint32_t)host->sample);
}

static mojo8_config_t state_config(state_host_t* host) {
    mojo8_config_t cfg = scene_config();
    cfg.video.on_scanline = state_scanline;
    cfg.video.on_sprite0_hit = state_hit;
    cfg.video.callback_user_data = host;
    cfg.audio.on_dmc_finish = state_finish;
    cfg.audio.callback_user_data = host;
    cfg.audio.noise_channels = 2U;
    cfg.audio.dmc_memory_bytes = STATE_BYTES - STATE_RAM;
    return cfg;
}

static void state_start(mojo8_context_t* ctx, mojo8_sprite_mode_t mode) {
    const mojo8_video_mask_t mask = {true, true, true, true};
    CHECK(mojo8_video_set_mask(ctx, &mask) == MOJO8_OK);
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_VERTICAL) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_scroll(ctx, UINT32_MAX, 2U) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_offset(ctx, -2, -1) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_mode(ctx, mode) == MOJO8_OK);
    CHECK(mojo8_video_set_obj_pattern_table(ctx, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_palette(ctx, 1U, obj_colors, 4U) == MOJO8_OK);
    const uint16_t tiles[] = {1U, 2U, 3U, 3U, 2U, 1U};
    const uint8_t blocks[] = {1U, 0U, 1U, 0U, 1U, 0U};
    for (uint8_t nt = 0U; nt < 2U; ++nt) {
        CHECK(mojo8_video_write_nametable_tiles(ctx, nt, tiles, 6U) == MOJO8_OK);
    }
    CHECK(mojo8_video_write_nametable_blocks(ctx, 1U, blocks, 6U) == MOJO8_OK);
    solid_tile(ctx, 1U, 2U, 2U);
    solid_tile(ctx, 1U, 3U, 3U);
    for (uint16_t i = 0U; i < 4U; ++i) {
        put_sprite(ctx, i, (uint16_t)(12U + 6U * i), 2U, 3U, MOJO8_SPRITE_FLAG_FLIP_V);
    }

    const mojo8_pulse_params_t p = {
        .enabled = true, .timer_period = 253U, .duty = MOJO8_DUTY_25, .pan = MOJO8_PAN_LEFT,
        .envelope = {.volume_or_period = 1U, .restart = true},
        .sweep = {.enabled = true, .period = 1U, .shift = 3U, .negate = true,
                  .ones_complement = true, .reload = true},
        .length_enabled = true, .length_counter = 8U, .reload_length = true, .reset_phase = true,
    };
    mojo8_pulse_params_t second = pulse(507U, MOJO8_DUTY_50);
    second.pan = MOJO8_PAN_RIGHT;
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    CHECK(mojo8_audio_set_pulse(ctx, 1U, &second) == MOJO8_OK);
    const mojo8_triangle_params_t t = {
        .enabled = true, .timer_period = 126U,
        .linear_enabled = true, .linear_reload = 12U, .reload_linear = true,
        .length_enabled = true, .length_counter = 7U, .reload_length = true,
    };
    CHECK(mojo8_audio_set_triangle(ctx, 0U, &t) == MOJO8_OK);
    mojo8_noise_params_t n = {
        .enabled = true, .timer_period = 101U, .mode = MOJO8_NOISE_LONG,
        .envelope = {.volume_or_period = 2U, .restart = true},
        .length_enabled = true, .length_counter = 5U, .reload_length = true,
    };
    CHECK(mojo8_audio_set_noise(ctx, 0U, &n) == MOJO8_OK);
    n.mode = MOJO8_NOISE_SHORT;
    n.pan = MOJO8_PAN_RIGHT;
    n.timer_period = 79U;
    CHECK(mojo8_audio_set_noise(ctx, 1U, &n) == MOJO8_OK);
    const uint8_t ram[] = {
        0x15, 0x67, 0x55, 0xFF, 0x21, 0x84, 0xBE, 0x39,
        0xA3, 0xA2, 0x7F, 0xE5, 0xDB, 0x42, 0xEE, 0xB3,
    };
    const mojo8_dmc_play_t play = {
        .timer_period = 367U, .sample_offset = 4U, .sample_length = 12U,
        .irq_enabled = true, .pan = MOJO8_PAN_LEFT,
    };
    CHECK(mojo8_audio_dmc_write_memory(ctx, 0U, ram, sizeof(ram)) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_level(ctx, 0U, 63U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_start(ctx, 0U, &play) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_pan(ctx, 0U, MOJO8_PAN_RIGHT) == MOJO8_OK);
}

static void state_render(mojo8_context_t* ctx, state_frame_t* out) {
    const mojo8_config_t* cfg = mojo8_get_config(ctx);
    state_host_t* host = cfg->video.callback_user_data;
    CHECK(cfg->video.on_scanline == state_scanline && cfg->video.on_sprite0_hit == state_hit);
    CHECK(cfg->audio.on_dmc_finish == state_finish && cfg->audio.callback_user_data == host);
    CHECK(mojo8_state_size(ctx) == STATE_BYTES);
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    *out = (state_frame_t){.frame = mojo8_get_frame_count(ctx)};
    host->output = out;
    CHECK(mojo8_video_render(ctx, out->pixels, WIDTH) == MOJO8_OK);
    CHECK(mojo8_video_get_status(ctx, &out->status) == MOJO8_OK);
    /* Record the exact sample containing the finish callback. */
    for (size_t i = 0U; i < STATE_SAMPLES; ++i) {
        host->sample = i;
        CHECK(mojo8_audio_render(ctx, out->pcm + i * cfg->audio.output_channels, 1U) == MOJO8_OK);
    }
    host->output = NULL;
}

static void state_compare_frame(mojo8_context_t* ctx, const state_frame_t* expected) {
    state_frame_t actual;
    state_render(ctx, &actual);
    CHECK(actual.frame == expected->frame);
    CHECK(actual.status.sprite_0_hit == expected->status.sprite_0_hit);
    CHECK(actual.status.sprite_overflow == expected->status.sprite_overflow);
    CHECK(actual.count == expected->count);
    CHECK(memcmp(actual.events, expected->events, actual.count * sizeof(actual.events[0])) == 0);
    CHECK(memcmp(actual.pixels, expected->pixels, sizeof(actual.pixels)) == 0);
    CHECK(memcmp(actual.pcm, expected->pcm, sizeof(actual.pcm)) == 0);
}

static void state_compare_bytes(mojo8_context_t* ctx, const uint8_t* expected) {
    uint8_t actual[STATE_BYTES];
    CHECK(mojo8_state_save(ctx, actual, sizeof(actual), NULL) == MOJO8_OK);
    CHECK(memcmp(actual, expected, sizeof(actual)) == 0);
}

static void test_state_replay(mojo8_sprite_mode_t mode) {
    state_host_t first = {0}, second = {0};
    allocation_log_t a = {.fail_at = SIZE_MAX}, b = {.fail_at = SIZE_MAX};
    mojo8_config_t cfg = state_config(&first);
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &a};
    mojo8_context_t* original = create_scene(&cfg);
    cfg = state_config(&second);
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &b};
    mojo8_context_t* fresh = create_context(&cfg);
    const size_t allocations = a.allocations;
    CHECK(allocations > 0U && b.allocations == allocations);
    CHECK(mojo8_state_size(NULL) == 0U);
    CHECK(mojo8_state_size(original) == STATE_BYTES);

    state_start(original, mode);
    state_frame_t scratch;
    for (unsigned i = 0U; i < 3U; ++i) {
        state_render(original, &scratch);
    }
    check_status(original, true, true);
    CHECK(mojo8_audio_dmc_is_active(original, 0U));

    /* A host can append its own bytes and pass an unaligned sub-buffer. */
    uint8_t storage[1 + STATE_BYTES + 17];
    uint8_t* saved = storage + 1;
    memset(storage, 0xA5, sizeof(storage));
    size_t written = 0U;
    CHECK(mojo8_state_save(original, saved, sizeof(storage) - 1U, &written) == MOJO8_OK);
    CHECK(written == STATE_BYTES && storage[0] == 0xA5U);
    for (size_t i = written + 1U; i < sizeof(storage); ++i) {
        CHECK(storage[i] == 0xA5U);
    }
    CHECK(memcmp(saved, "MOJO8ST", 8U) == 0);
    CHECK(state_get(saved + 8, 4U) == 1U && state_get(saved + 12, 8U) == written);
    CHECK(state_get(saved + 20, 4U) == state_crc(saved, written));
    /* Pin the field order independently of the writer used for config matching. */
    const uint8_t config_v1[] = {
        24, 0, 16, 0, 8, 8, 10, 9, 32, 0, 4, 4, 4, 2, 5, 0, 2, 4, 0, 3,
        0x44, 0xAC, 0, 0, 0x4D, 0x4F, 0x1B, 0, /* 44100 Hz, 1789773 Hz */
        2, 2, 1, 2, 1, 16, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
    };
    CHECK(sizeof(config_v1) == 44U && memcmp(saved + 24, config_v1, sizeof(config_v1)) == 0);
    CHECK(state_get(saved + 68, 8U) == 3U && saved[93] == mode);
    CHECK(state_get(saved + 84, 4U) == UINT32_MAX - 1U);
    CHECK(saved[101] == 1U && saved[102] == 1U);
    CHECK(state_get(saved + STATE_AUDIO, 4U) != 0U);
    CHECK(state_get(saved + STATE_AUDIO + 4, 4U) != 0U && saved[STATE_AUDIO + 8] == 3U);
    CHECK(state_get(saved + STATE_FILTER + 24, 8U) != 0U);
    CHECK(state_get(saved + STATE_FILTER + 56, 8U) != 0U);
    CHECK(state_get(saved + STATE_PULSE + 1, 2U) == 221U); /* Sweep clocked. */
    CHECK(saved[STATE_PULSE + 21] == 14U && saved[STATE_PULSE + 27] == 7U);
    CHECK(saved[STATE_TRIANGLE + 15] != 16U && saved[STATE_TRIANGLE + 17] == 10U);
    CHECK(state_get(saved + STATE_NOISE + 19, 2U) != 1U);
    CHECK(state_get(saved + STATE_NOISE + 22 + 19, 2U) != 1U);
    CHECK(state_get(saved + STATE_DMC + 26, 8U) == 9U);
    CHECK(saved[STATE_DMC + 34] == 1U && saved[STATE_DMC + 35] == (0x42U >> 1U));
    CHECK(saved[STATE_DMC + 37] == 1U && saved[STATE_RAM + 15] == 0xB3U);

    /* A host with no callbacks or custom allocator must see identical wire bytes. */
    cfg.video.on_scanline = NULL;
    cfg.video.on_sprite0_hit = NULL;
    cfg.video.callback_user_data = NULL;
    cfg.audio.on_dmc_finish = NULL;
    cfg.audio.callback_user_data = NULL;
    cfg.allocator = (mojo8_allocator_t){0};
    mojo8_context_t* plain = create_context(&cfg);
    CHECK(mojo8_state_load(plain, saved, written) == MOJO8_OK);
    CHECK(mojo8_get_config(plain)->video.on_scanline == NULL);
    CHECK(mojo8_get_config(plain)->video.on_sprite0_hit == NULL);
    CHECK(mojo8_get_config(plain)->audio.on_dmc_finish == NULL);
    state_compare_bytes(plain, saved);
    mojo8_destroy(plain);

    uint8_t muted_save[STATE_BYTES];
    CHECK(mojo8_audio_set_muted(original, true) == MOJO8_OK);
    CHECK(mojo8_state_save(original, muted_save, sizeof(muted_save), NULL) == MOJO8_OK);
    CHECK(memcmp(muted_save, saved, written) == 0);
    CHECK(mojo8_audio_set_muted(original, false) == MOJO8_OK);

    state_frame_t reference[4];
    for (size_t i = 0U; i < 4U; ++i) {
        state_render(original, &reference[i]);
        CHECK(reference[i].status.sprite_0_hit && reference[i].status.sprite_overflow);
        CHECK(reference[i].count == HEIGHT + 1U + (i == 0U ? 1U : 0U));
        CHECK(reference[i].events[2] == 0x1010AU); /* Hit at (10, 1) after scanline 1. */
    }
    CHECK(reference[0].events[HEIGHT + 1] >= 0x20000U);
    CHECK(memcmp(reference[0].pixels, reference[1].pixels, sizeof(scratch.pixels)) != 0);
    CHECK(memcmp(reference[0].pcm, reference[1].pcm, sizeof(scratch.pcm)) != 0);
    uint8_t end[STATE_BYTES];
    CHECK(mojo8_state_save(original, end, sizeof(end), NULL) == MOJO8_OK);
    CHECK(!mojo8_audio_dmc_is_active(original, 0U));

    /* Only the fresh run attempts re-entrant saves and loads in all three callbacks. */
    second.probe = saved;
    CHECK(mojo8_state_load(fresh, muted_save, sizeof(muted_save)) == MOJO8_OK);
    CHECK(!mojo8_audio_is_muted(fresh));
    CHECK(mojo8_get_config(fresh)->video.callback_user_data == &second);
    CHECK(mojo8_get_config(fresh)->allocator.alloc == test_alloc);
    CHECK(mojo8_get_config(fresh)->allocator.free == test_free);
    CHECK(mojo8_get_config(fresh)->allocator.user_data == &b);
    check_status(fresh, true, true);
    state_compare_bytes(fresh, saved);
    for (size_t i = 0U; i < 4U; ++i) {
        state_compare_frame(fresh, &reference[i]);
    }
    state_compare_bytes(fresh, end);

    state_render(original, &scratch);
    CHECK(mojo8_video_clear_sprites(original) == MOJO8_OK);
    CHECK(mojo8_audio_set_muted(original, true) == MOJO8_OK);
    CHECK(mojo8_state_load(original, saved, sizeof(storage) - 1U) == MOJO8_OK);
    CHECK(mojo8_audio_is_muted(original));
    CHECK(mojo8_get_config(original)->video.callback_user_data == &first);
    CHECK(mojo8_get_config(original)->allocator.user_data == &a);
    state_compare_bytes(original, saved);
    CHECK(mojo8_audio_set_muted(original, false) == MOJO8_OK);
    for (size_t i = 0U; i < 4U; ++i) {
        state_compare_frame(original, &reference[i]);
    }
    state_compare_bytes(original, end);
    CHECK(mojo8_reset(original) == MOJO8_OK && mojo8_state_size(original) == written);
    CHECK(mojo8_state_load(original, end, written) == MOJO8_OK);
    state_compare_bytes(original, end); /* Completed DMC, inactive with a valid play descriptor. */

    CHECK(a.allocations == allocations && b.allocations == allocations);
    CHECK(a.frees == 0U && b.frees == 0U);
    mojo8_destroy(original);
    CHECK(a.frees == allocations && b.frees == 0U);
    mojo8_destroy(fresh);
    CHECK(b.frees == allocations);
}

static void test_state_minimal(void) {
    mojo8_config_t cfg = {
        .video = {
            .width = 1U, .height = 1U, .tile_width = 1U, .tile_height = 1U,
            .attribute_cell_width = 1U, .attribute_cell_height = 1U,
            .palette_size = 2U, .colors_per_palette = 1U, .bg_palette_count = 1U,
            .pattern_table_count = 1U, .tiles_per_pattern_table = 1U, .nametable_count = 1U,
        },
        .audio = {
            .sample_rate = 8000U, .clock_hz = 8000U, .output_channels = 1U,
            .mixer = MOJO8_AUDIO_MIXER_LINEAR, .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_OFF,
        },
    };
    uint8_t saved[103 + 1 + 2 + 1 + 1 + 73];
    mojo8_context_t* ctx = create_context(&cfg);
    CHECK(mojo8_state_size(ctx) == sizeof(saved));
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_video_set_backdrop_color(ctx, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_sprite_offset(ctx, INT32_MIN, INT32_MAX) == MOJO8_OK);
    CHECK(mojo8_state_save(ctx, saved, sizeof(saved), NULL) == MOJO8_OK);
    CHECK(mojo8_reset(ctx) == MOJO8_OK && mojo8_state_size(ctx) == sizeof(saved));
    CHECK(mojo8_state_load(ctx, saved, sizeof(saved)) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 1U);
    uint8_t pixel = 0U;
    CHECK(mojo8_video_render(ctx, &pixel, 1U) == MOJO8_OK && pixel == 1U);
    check_constant(ctx, 16U, 0);
    uint8_t again[sizeof(saved)];
    CHECK(mojo8_state_save(ctx, again, sizeof(again), NULL) == MOJO8_OK);
    CHECK(memcmp(saved, again, sizeof(saved)) == 0);
    mojo8_destroy(ctx);

    /* With no channels the audio allocations fit. Only the serialized size overflows. */
    cfg.audio.dmc_memory_bytes = SIZE_MAX - sizeof(saved);
    CHECK(mojo8_config_validate(&cfg) == MOJO8_OK);
    ++cfg.audio.dmc_memory_bytes;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_ERR_INVALID_CONFIG);
}

/* The incoming state is deliberately different from the live target. Even a
 * partial write of otherwise valid fields before a late error must be visible. */
typedef struct {
    mojo8_context_t* ctx;
    uint8_t before[STATE_BYTES];
    uint8_t incoming[STATE_BYTES];
    state_frame_t next;
    state_host_t host;
} state_target_t;

static void state_prepare(state_target_t* target, mojo8_audio_frame_seq_mode_t seq,
                          uint8_t channels, bool filter) {
    target->host = (state_host_t){0};
    mojo8_config_t cfg = state_config(&target->host);
    cfg.audio.frame_seq_mode = seq;
    cfg.audio.output_channels = channels;
    cfg.audio.enable_filter = filter;
    mojo8_context_t* ctx = create_scene(&cfg);
    target->ctx = ctx;
    state_start(ctx, MOJO8_SPRITE_MODE_8X8);
    state_frame_t scratch;
    state_render(ctx, &scratch);
    state_render(ctx, &scratch);
    CHECK(mojo8_state_save(ctx, target->incoming, STATE_BYTES, NULL) == MOJO8_OK);
    CHECK(mojo8_state_load(ctx, target->incoming, STATE_BYTES) == MOJO8_OK);

    CHECK(mojo8_video_set_sprite_mode(ctx, MOJO8_SPRITE_MODE_8X16) == MOJO8_OK);
    CHECK(mojo8_video_set_backdrop_color(ctx, 6U) == MOJO8_OK);
    solid_tile(ctx, 0U, 2U, 3U);
    const uint8_t tail = 0x37U;
    CHECK(mojo8_audio_dmc_write_memory(ctx, 15U, &tail, 1U) == MOJO8_OK);
    state_render(ctx, &scratch);
    CHECK(mojo8_state_save(ctx, target->before, STATE_BYTES, NULL) == MOJO8_OK);
    state_render(ctx, &target->next);
    CHECK(target->next.count == HEIGHT + 2U);
    CHECK(mojo8_state_load(ctx, target->before, STATE_BYTES) == MOJO8_OK);
}

static void state_unchanged(state_target_t* target) {
    CHECK(!mojo8_audio_is_muted(target->ctx));
    CHECK(mojo8_get_config(target->ctx)->video.callback_user_data == &target->host);
    state_compare_bytes(target->ctx, target->before);
    state_compare_frame(target->ctx, &target->next);
    CHECK(mojo8_state_load(target->ctx, target->before, STATE_BYTES) == MOJO8_OK);
}

static void state_reject(state_target_t* target, const uint8_t* data, size_t size,
                         mojo8_status_t expected, int line, size_t offset) {
    const mojo8_status_t actual = mojo8_state_load(target->ctx, data, size);
    if (actual != expected) {
        fprintf(stderr, "FAIL: %s:%d: offset %zu, size %zu: got %d, expected %d\n",
                __FILE__, line, offset, size, (int)actual, (int)expected);
        exit(EXIT_FAILURE);
    }
    state_unchanged(target);
}

static void test_state_errors(void) {
    CHECK(state_crc((const uint8_t*)"123456789", 9U) == UINT32_C(0xCBF43926));
    state_target_t target;
    state_prepare(&target, MOJO8_AUDIO_FRAME_SEQ_4_STEP, 2U, true);
    const uint8_t* good = target.incoming;
    uint8_t bad[STATE_BYTES];
    size_t written = SIZE_MAX;
    memcpy(bad, good, sizeof(bad));
    CHECK(mojo8_state_save(NULL, bad, 0U, &written) == MOJO8_ERR_INVALID_ARG);
    CHECK(written == SIZE_MAX && memcmp(bad, good, sizeof(bad)) == 0);
    state_unchanged(&target);
    CHECK(mojo8_state_save(target.ctx, NULL, 0U, &written) == MOJO8_ERR_INVALID_ARG);
    CHECK(written == SIZE_MAX);
    state_unchanged(&target);
    CHECK(mojo8_state_save(target.ctx, bad, sizeof(bad) - 1U, &written) ==
          MOJO8_ERR_BUFFER_TOO_SMALL);
    CHECK(written == SIZE_MAX && memcmp(bad, good, sizeof(bad)) == 0);
    state_unchanged(&target);
    CHECK(mojo8_state_load(NULL, good, sizeof(bad)) == MOJO8_ERR_INVALID_ARG);
    state_unchanged(&target);
    state_reject(&target, NULL, 0U, MOJO8_ERR_INVALID_ARG, __LINE__, 0U);

    /* Check the precedence of the magic, header length, version, size and CRC. */
    bad[0] ^= 1U;
    for (size_t n = 0U; n < 24U; ++n) {
        state_reject(&target, good, n, MOJO8_ERR_BUFFER_TOO_SMALL, __LINE__, 0U);
        state_reject(&target, bad, n, n < 8U ? MOJO8_ERR_BUFFER_TOO_SMALL : MOJO8_ERR_INVALID_STATE,
                     __LINE__, 0U);
    }
    state_reject(&target, bad, sizeof(bad), MOJO8_ERR_INVALID_STATE, __LINE__, 0U);
    state_reject(&target, good, sizeof(bad) - 1U, MOJO8_ERR_BUFFER_TOO_SMALL, __LINE__, 12U);
    memcpy(bad, good, sizeof(bad));
    const uint32_t versions[] = {0U, 2U, UINT32_MAX};
    for (size_t i = 0U; i < sizeof(versions) / sizeof(versions[0]); ++i) {
        state_put(bad + 8, 4U, versions[i]);
        state_reject(&target, bad, 23U, MOJO8_ERR_BUFFER_TOO_SMALL, __LINE__, 8U);
        state_reject(&target, bad, 24U, MOJO8_ERR_UNSUPPORTED_VERSION, __LINE__, 8U);
        state_reject(&target, bad, sizeof(bad), MOJO8_ERR_UNSUPPORTED_VERSION, __LINE__, 8U);
    }
    memcpy(bad, good, sizeof(bad));
    state_put(bad + 12, 8U, UINT64_MAX);
    state_reject(&target, bad, sizeof(bad), MOJO8_ERR_BUFFER_TOO_SMALL, __LINE__, 12U);
    state_put(bad + 12, 8U, 23U);
    state_reject(&target, bad, sizeof(bad), MOJO8_ERR_INVALID_STATE, __LINE__, 12U);
    state_put(bad + 12, 8U, 24U);
    state_reseal(bad, 24U);
    state_reject(&target, bad, 24U, MOJO8_ERR_CONFIG_MISMATCH, __LINE__, 12U);

    /* Flip one bit in total_size (shrink), the CRC, config, frame count and last RAM byte. */
    const size_t flips[] = {13U, 20U, 44U, 68U, STATE_BYTES - 1U};
    for (size_t i = 0U; i < sizeof(flips) / sizeof(flips[0]); ++i) {
        memcpy(bad, good, sizeof(bad));
        const size_t offset = flips[i];
        bad[offset] ^= offset == 13U ? 4U : 1U;
        state_reject(&target, bad, sizeof(bad), MOJO8_ERR_INVALID_STATE, __LINE__, offset);
    }
    /* Every byte of the 44-byte config participates in compatibility, even high bytes. */
    for (size_t i = 24U; i < 68U; ++i) {
        memcpy(bad, good, sizeof(bad));
        bad[i] ^= i == 52U || i == 66U ? 3U : 1U;
        state_reseal(bad, sizeof(bad));
        state_reject(&target, bad, sizeof(bad), MOJO8_ERR_CONFIG_MISMATCH, __LINE__, i);
    }
    bad[97] = 2U; /* Config mismatch wins even over an invalid payload. */
    state_reseal(bad, sizeof(bad));
    state_reject(&target, bad, sizeof(bad), MOJO8_ERR_CONFIG_MISMATCH, __LINE__, 67U);
    mojo8_destroy(target.ctx);
}

static void state_invalid_field(state_target_t* target, size_t offset, size_t width,
                                uint64_t value, int line) {
    uint8_t bad[STATE_BYTES];
    CHECK(offset >= 68U && offset + width <= sizeof(bad));
    memcpy(bad, target->incoming, sizeof(bad));
    state_put(bad + offset, width, value);
    CHECK(memcmp(bad, target->incoming, sizeof(bad)) != 0);
    state_reseal(bad, sizeof(bad));
    state_reject(target, bad, sizeof(bad), MOJO8_ERR_INVALID_STATE, line, offset);
}

#define BAD_FIELD(offset, width, value) \
    state_invalid_field(&target, (offset), (width), (uint64_t)(value), __LINE__)

static void test_state_corruption(void) {
    state_target_t target;
    state_prepare(&target, MOJO8_AUDIO_FRAME_SEQ_4_STEP, 2U, true);
    BAD_FIELD(92, 1, 4);
    BAD_FIELD(92, 1, MOJO8_MIRROR_FOUR_SCREEN);
    BAD_FIELD(93, 1, 2);
    BAD_FIELD(94, 1, 32);
    BAD_FIELD(95, 1, 2);
    BAD_FIELD(96, 1, 2);
    for (size_t i = 97U; i <= 102U; ++i) {
        BAD_FIELD(i, 1, 2);
    }
    /* Corrupt the last entry of each table to cover all loop boundaries. */
    BAD_FIELD(STATE_TILES - 1, 1, 4);
    BAD_FIELD(STATE_BLOCKS - 2, 2, 5);
    BAD_FIELD(STATE_BG - 1, 1, 4);
    BAD_FIELD(STATE_OBJ - 1, 1, 32);
    BAD_FIELD(STATE_OAM - 1, 1, 32);
    BAD_FIELD(STATE_AUDIO - 4, 2, 5);
    BAD_FIELD(STATE_AUDIO - 2, 1, 4);
    BAD_FIELD(STATE_AUDIO - 1, 1, 8);

    BAD_FIELD(STATE_AUDIO, 4, 44100);
    BAD_FIELD(STATE_AUDIO + 4, 4, 1789773);
    BAD_FIELD(STATE_AUDIO + 8, 1, 4);
    const int64_t peak = INT64_C(32767) * 65536;
    for (size_t f = STATE_FILTER; f < STATE_PULSE; f += 32U) {
        BAD_FIELD(f, 8, -65536);
        BAD_FIELD(f, 8, 1);
        BAD_FIELD(f, 8, peak + 65536);
        BAD_FIELD(f + 16, 8, 0); /* lp_in != hp_out */
        BAD_FIELD(f + 24, 8, 2 * peak + 1);
        BAD_FIELD(f + 24, 8, -2 * peak - 1);
        /* Reject extreme signed values before forming either Q28 product. */
        for (size_t field = f; field < f + 32U; field += 8U) {
            BAD_FIELD(field, 8, INT64_MAX);
            BAD_FIELD(field, 8, INT64_MIN);
        }
        /* Keep lp_in equal to hp_out to isolate the high-pass range check. */
        const uint64_t saved = state_get(target.incoming + f + 16, 8U);
        state_put(target.incoming + f + 16, 8U, (uint64_t)(peak + 1));
        BAD_FIELD(f + 8, 8, peak + 1);
        state_put(target.incoming + f + 16, 8U, (uint64_t)(-peak - 1));
        BAD_FIELD(f + 8, 8, -peak - 1);
        state_put(target.incoming + f + 16, 8U, saved);
    }

    /* Live length counters are nonzero, so clearing enabled alone is invalid. */
    BAD_FIELD(STATE_PULSE, 1, 0);
    BAD_FIELD(STATE_PULSE + 1, 2, 2048);
    BAD_FIELD(STATE_PULSE + 3, 1, 4);
    BAD_FIELD(STATE_PULSE + 4, 1, 4);
    BAD_FIELD(STATE_PULSE + 7, 1, 16);
    BAD_FIELD(STATE_PULSE + 10, 1, 8);
    BAD_FIELD(STATE_PULSE + 12, 1, 8);
    BAD_FIELD(STATE_PULSE + 19, 1, 2);
    BAD_FIELD(STATE_PULSE + 20, 1, 16);
    BAD_FIELD(STATE_PULSE + 21, 1, 16);
    BAD_FIELD(STATE_PULSE + 22, 4, 4096);
    BAD_FIELD(STATE_PULSE + 26, 1, 8);
    BAD_FIELD(STATE_PULSE + 28, 1, 8);
    BAD_FIELD(STATE_PULSE + 30 + 29, 1, 2);

    BAD_FIELD(STATE_TRIANGLE, 1, 0);
    BAD_FIELD(STATE_TRIANGLE + 1, 2, 2048);
    BAD_FIELD(STATE_TRIANGLE + 3, 1, 4);
    BAD_FIELD(STATE_TRIANGLE + 6, 1, 128);
    BAD_FIELD(STATE_TRIANGLE + 11, 4, 2048);
    BAD_FIELD(STATE_TRIANGLE + 15, 1, 32);
    BAD_FIELD(STATE_TRIANGLE + 17, 1, 128);
    BAD_FIELD(STATE_TRIANGLE + 18, 1, 2);

    BAD_FIELD(STATE_NOISE, 1, 0);
    BAD_FIELD(STATE_NOISE + 1, 2, 0);
    BAD_FIELD(STATE_NOISE + 3, 1, 2);
    BAD_FIELD(STATE_NOISE + 4, 1, 4);
    BAD_FIELD(STATE_NOISE + 7, 1, 16);
    BAD_FIELD(STATE_NOISE + 13, 1, 16);
    BAD_FIELD(STATE_NOISE + 14, 1, 16);
    BAD_FIELD(STATE_NOISE + 15, 4, 65535);
    BAD_FIELD(STATE_NOISE + 19, 2, 0);
    BAD_FIELD(STATE_NOISE + 22 + 19, 2, 0x8000);

    BAD_FIELD(STATE_DMC, 2, 0);
    BAD_FIELD(STATE_DMC + 2, 8, 5); /* Sample crosses the end of RAM by one byte. */
    BAD_FIELD(STATE_DMC + 2, 8, UINT64_MAX);
    BAD_FIELD(STATE_DMC + 10, 8, 0);
    BAD_FIELD(STATE_DMC + 10, 8, UINT64_MAX);
    BAD_FIELD(STATE_DMC + 18, 1, 2);
    BAD_FIELD(STATE_DMC + 19, 1, 2);
    BAD_FIELD(STATE_DMC + 20, 1, 4);
    BAD_FIELD(STATE_DMC + 21, 1, 4);
    BAD_FIELD(STATE_DMC + 22, 4, 367);
    BAD_FIELD(STATE_DMC + 26, 8, 12);
    BAD_FIELD(STATE_DMC + 26, 8, UINT64_MAX);
    BAD_FIELD(STATE_DMC + 34, 1, 8);
    BAD_FIELD(STATE_DMC + 36, 1, 128);
    BAD_FIELD(STATE_DMC + 37, 1, 2);
    BAD_FIELD(STATE_DMC + 38, 1, 1);
    target.incoming[STATE_DMC + 37] = 0U; /* Stopped mid-byte still needs a valid position. */
    state_reseal(target.incoming, STATE_BYTES);
    CHECK(mojo8_state_load(target.ctx, target.incoming, STATE_BYTES) == MOJO8_OK);
    state_compare_bytes(target.ctx, target.incoming);
    CHECK(mojo8_state_load(target.ctx, target.before, STATE_BYTES) == MOJO8_OK);
    BAD_FIELD(STATE_DMC + 26, 8, 12);

    /* Reset noise must have exactly its seed. Unstarted DMC allows only pan and DAC writes. */
    CHECK(mojo8_reset(target.ctx) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_level(target.ctx, 0U, 127U) == MOJO8_OK);
    CHECK(mojo8_audio_dmc_set_pan(target.ctx, 0U, MOJO8_PAN_LEFT) == MOJO8_OK);
    CHECK(mojo8_state_save(target.ctx, target.incoming, STATE_BYTES, NULL) == MOJO8_OK);
    CHECK(mojo8_state_load(target.ctx, target.incoming, STATE_BYTES) == MOJO8_OK);
    CHECK(mojo8_state_load(target.ctx, target.before, STATE_BYTES) == MOJO8_OK);
    for (size_t i = 0U; i < 22U; ++i) {
        if (i != 1U && i != 2U) {
            BAD_FIELD(STATE_NOISE + i, 1, i == 19U ? 2U : 1U);
        }
    }
    const size_t unstarted[] = {2U, 10U, 18U, 19U, 20U, 22U, 26U, 34U, 35U, 37U, 38U};
    for (size_t i = 0U; i < sizeof(unstarted) / sizeof(unstarted[0]); ++i) {
        BAD_FIELD(STATE_DMC + unstarted[i], 1, 1);
    }
    mojo8_destroy(target.ctx);

    state_prepare(&target, MOJO8_AUDIO_FRAME_SEQ_OFF, 2U, false);
    BAD_FIELD(STATE_AUDIO + 4, 4, 1);
    BAD_FIELD(STATE_AUDIO + 8, 1, 1);
    BAD_FIELD(STATE_FILTER, 8, 65536);
    BAD_FIELD(STATE_FILTER + 32 + 24, 8, 1);
    mojo8_destroy(target.ctx);

    state_prepare(&target, MOJO8_AUDIO_FRAME_SEQ_5_STEP, 1U, true);
    BAD_FIELD(STATE_AUDIO + 8, 1, 5);
    BAD_FIELD(STATE_FILTER + 32, 8, 65536);
    mojo8_destroy(target.ctx);
}
#undef BAD_FIELD

static void test_state_filter_limits(uint32_t rate, int64_t lp_gain) {
    mojo8_config_t cfg = scene_config();
    cfg.audio = (mojo8_audio_config_t){
        .sample_rate = rate, .clock_hz = 1789773U, .output_channels = 1U, .enable_filter = true,
    };
    mojo8_context_t* ctx = create_context(&cfg);
    /* No channels or sample RAM. The stream ends immediately after the filter blocks. */
    uint8_t before[STATE_PULSE], data[STATE_PULSE], after[STATE_PULSE];
    CHECK(mojo8_state_size(ctx) == sizeof(before));
    CHECK(mojo8_state_save(ctx, before, sizeof(before), NULL) == MOJO8_OK);
    memcpy(data, before, sizeof(data));
    state_put(data + 68, 8U, 7U); /* A partial load would change the target frame count. */
    const int64_t peak = INT64_C(32767) * 65536;
    const int64_t one = INT64_C(1) << 28;
    const int64_t limit = (lp_gain > one - lp_gain ? lp_gain : one - lp_gain) * peak;
    const int64_t last = limit / one;

    /* All individual fields are in range. The first history used to load at
     * 44100 Hz, then become impossible to reload after one silent sample.
     * The last two miss the LP bound by one history unit with zero LP input. */
    const int64_t invalid[][4] = {
        {peak, -peak, -peak, 0},
        {0, 1, 1, 0},
        {0, 0, 0, last + 1},
        {0, 0, 0, -last - 1},
    };
    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        for (size_t j = 0U; j < 4U; ++j) {
            state_put(data + STATE_FILTER + 8U * j, 8U, (uint64_t)invalid[i][j]);
        }
        state_reseal(data, sizeof(data));
        CHECK(mojo8_state_load(ctx, data, sizeof(data)) == MOJO8_ERR_INVALID_STATE);
        CHECK(mojo8_state_save(ctx, after, sizeof(after), NULL) == MOJO8_OK);
        CHECK(memcmp(before, after, sizeof(before)) == 0);
    }
    check_constant(ctx, 1U, 0);

    /* The largest allowed magnitude of either sign must survive a render and reload. */
    memcpy(data, before, sizeof(data));
    for (int sign = -1; sign <= 1; sign += 2) {
        state_put(data + STATE_FILTER + 24, 8U, (uint64_t)(sign * last));
        state_reseal(data, sizeof(data));
        CHECK(mojo8_state_load(ctx, data, sizeof(data)) == MOJO8_OK);
        int16_t sample;
        CHECK(mojo8_audio_render(ctx, &sample, 1U) == MOJO8_OK);
        CHECK(mojo8_state_save(ctx, after, sizeof(after), NULL) == MOJO8_OK);
        CHECK(mojo8_state_load(ctx, after, sizeof(after)) == MOJO8_OK);
    }
    mojo8_destroy(ctx);
}

static void test_state_filtered_sweep(void) {
    mojo8_config_t cfg = scene_config();
    cfg.audio = (mojo8_audio_config_t){
        .sample_rate = 44100U, .clock_hz = 1789773U, .output_channels = 1U,
        .pulse_channels = 1U, .mixer = MOJO8_AUDIO_MIXER_LINEAR,
        .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_4_STEP, .enable_filter = true,
    };
    mojo8_context_t* ctx = create_context(&cfg);
    mojo8_pulse_params_t p = pulse(19U, MOJO8_DUTY_50);
    p.sweep = (mojo8_audio_sweep_t){.enabled = true, .shift = 1U, .reload = true};
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &p) == MOJO8_OK);
    /* A 40-cycle duty step gives two full-scale inputs after the initial low.
     * The PCM clips, but the serialized LP history retains the overshoot. */
    int16_t start[3];
    CHECK(mojo8_audio_render(ctx, start, 3U) == MOJO8_OK);
    CHECK(start[0] == 0 && start[1] > 0 && start[2] == INT16_MAX);
    uint8_t saved[STATE_PULSE + 30], again[STATE_PULSE + 30];
    CHECK(mojo8_state_size(ctx) == sizeof(saved));
    const uint64_t peak = UINT64_C(32767) * 65536U;
    const uint16_t periods[] = {19U, 28U, 42U}; /* Each sweep adds period >> 1. */
    for (size_t i = 0U; i < 3U; ++i) {
        CHECK(mojo8_state_save(ctx, saved, sizeof(saved), NULL) == MOJO8_OK);
        if (i == 0U) {
            const uint64_t lp_out = state_get(saved + STATE_FILTER + 24, 8U);
            CHECK(lp_out > peak && lp_out <= 2U * peak);
        }
        CHECK(state_get(saved + STATE_PULSE + 1, 2U) == periods[i]);
        /* Each block crosses one half-frame clock. Restore the previous live
         * period and verify that the sweep and filter resume on the same sample. */
        int16_t expected[368], actual[368];
        CHECK(mojo8_audio_render(ctx, expected, 368U) == MOJO8_OK);
        CHECK(mojo8_state_load(ctx, saved, sizeof(saved)) == MOJO8_OK);
        CHECK(mojo8_state_save(ctx, again, sizeof(again), NULL) == MOJO8_OK);
        CHECK(memcmp(saved, again, sizeof(saved)) == 0);
        CHECK(mojo8_audio_render(ctx, actual, 368U) == MOJO8_OK);
        CHECK(memcmp(expected, actual, sizeof(actual)) == 0);
    }
    mojo8_destroy(ctx);
}

static void test_state_boundaries(void) {
    state_target_t target;
    state_prepare(&target, MOJO8_AUDIO_FRAME_SEQ_5_STEP, 2U, true);
    uint8_t* data = target.incoming;
    /* A register can change without reloading the running divider. These
     * timers may exceed the current period, except for DMC, which restarts. */
    state_put(data + STATE_PULSE + 22, 4U, 4095U);
    state_put(data + STATE_TRIANGLE + 11, 4U, 2047U);
    state_put(data + STATE_NOISE + 15, 4U, 65534U);
    state_put(data + STATE_NOISE + 19, 2U, 0x7FFFU);
    state_put(data + STATE_DMC + 22, 4U, 366U);
    state_put(data + STATE_DMC + 26, 8U, 11U);
    data[STATE_DMC + 34] = 7U;
    data[STATE_DMC + 36] = 127U;
    state_put(data + STATE_AUDIO, 4U, 44099U);
    state_put(data + STATE_AUDIO + 4, 4U, 1789772U);
    data[STATE_AUDIO + 8] = 4U;
    state_put(data + 68, 8U, UINT64_MAX);
    state_put(data + 76, 4U, UINT32_MAX);
    state_put(data + 84, 4U, (uint32_t)INT32_MIN);
    state_put(data + 88, 4U, INT32_MAX);
    state_reseal(data, STATE_BYTES);
    CHECK(mojo8_state_load(target.ctx, data, STATE_BYTES) == MOJO8_OK);
    state_compare_bytes(target.ctx, data);
    state_frame_t frame;
    state_render(target.ctx, &frame);
    CHECK(frame.frame == 0U && !frame.status.sprite_0_hit && !frame.status.sprite_overflow);
    /* The initial remainder lets the ninth sample reach cycle 366. */
    CHECK(frame.count == HEIGHT + 1U && frame.events[HEIGHT] == 0x20008U);
    CHECK(mojo8_state_save(target.ctx, data, STATE_BYTES, NULL) == MOJO8_OK);
    CHECK(mojo8_state_load(target.ctx, data, STATE_BYTES) == MOJO8_OK);
    mojo8_destroy(target.ctx);
}

/* ---- Audio-only contexts ---- */

enum { AUDIO_ONLY_BYTES = STATE_BYTES - (STATE_AUDIO - STATE_PATTERNS) };

static mojo8_config_t audio_only_config(void) {
    mojo8_config_t cfg = state_config(NULL);
    cfg.video = (mojo8_video_config_t){0};
    cfg.audio.on_dmc_finish = NULL;
    return cfg;
}

static void test_audio_only_config(void) {
    mojo8_config_t cfg = audio_only_config();
    CHECK(mojo8_config_validate(&cfg) == MOJO8_OK);

    /* Each field alone must switch on full video validation. */
#define CHECK_PARTIAL(field, value)                                             \
    do {                                                                        \
        cfg.video = (mojo8_video_config_t){.field = (value)};                   \
        CHECK(mojo8_config_validate(&cfg) == MOJO8_ERR_INVALID_CONFIG);          \
    } while (0)
    CHECK_PARTIAL(width, 1U);
    CHECK_PARTIAL(height, 1U);
    CHECK_PARTIAL(tile_width, 1U);
    CHECK_PARTIAL(tile_height, 1U);
    CHECK_PARTIAL(attribute_cell_width, 1U);
    CHECK_PARTIAL(attribute_cell_height, 1U);
    CHECK_PARTIAL(palette_size, 1U);
    CHECK_PARTIAL(bg_palette_count, 1U);
    CHECK_PARTIAL(obj_palette_count, 1U);
    CHECK_PARTIAL(colors_per_palette, 1U);
    CHECK_PARTIAL(pattern_table_count, 1U);
    CHECK_PARTIAL(tiles_per_pattern_table, 1U);
    CHECK_PARTIAL(nametable_count, 1U);
    CHECK_PARTIAL(max_sprites, 1U);
    CHECK_PARTIAL(max_sprites_per_scanline, 1U);
    CHECK_PARTIAL(on_scanline, on_scanline);
    CHECK_PARTIAL(on_sprite0_hit, on_hit);
    CHECK_PARTIAL(callback_user_data, &cfg);
#undef CHECK_PARTIAL

    cfg = audio_only_config();
    cfg.audio.sample_rate = 0U;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_ERR_INVALID_CONFIG);
}

static void test_audio_only_allocations(void) {
    allocation_log_t log = {.fail_at = SIZE_MAX};
    mojo8_config_t cfg = audio_only_config();
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &log};
    mojo8_context_t* ctx = create_context(&cfg);
    /* Context, one array per channel type and DMC sample RAM. */
    const size_t steps = 1U + 4U + 1U;
    CHECK(log.allocations == steps && log.active_allocs == steps && log.frees == 0U);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    mojo8_destroy(ctx);
    CHECK(log.allocations == steps && log.frees == steps && log.active_allocs == 0U);
    for (size_t i = 0; i < steps; ++i) {
        log = (allocation_log_t){.fail_at = i};
        ctx = NULL;
        CHECK(mojo8_create(&cfg, &ctx) == MOJO8_ERR_OUT_OF_MEMORY);
        CHECK(ctx == NULL && log.allocations == i + 1U);
        CHECK(log.frees == i && log.active_allocs == 0U);
    }

    /* With no channels or DMC RAM, even a single extra buffer would be visible. */
    cfg.audio.pulse_channels = cfg.audio.triangle_channels = 0U;
    cfg.audio.noise_channels = cfg.audio.dmc_channels = 0U;
    cfg.audio.dmc_memory_bytes = 0U;
    log = (allocation_log_t){.fail_at = SIZE_MAX};
    ctx = create_context(&cfg);
    CHECK(mojo8_state_size(ctx) == 103U + 73U);
    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    mojo8_destroy(ctx);
    CHECK(log.allocations == 1U && log.frees == 1U && log.active_allocs == 0U);
}

static void check_disabled_video_calls(mojo8_context_t* ctx, mojo8_status_t expected) {
    uint8_t pixel = 42U;
    const uint16_t tile = 0U;
    const mojo8_sprite_t sprite = {0};
    const mojo8_video_mask_t mask = {true, true, true, true};
    CHECK(mojo8_video_render(ctx, &pixel, 1U) == expected && pixel == 42U);
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 0U, &pixel, 1U) == expected);
    CHECK(mojo8_video_write_pattern_tiles(ctx, 0U, 0U, &pixel, 1U) == expected);
    CHECK(mojo8_video_write_pattern_tiles(ctx, 0U, 0U, NULL, 0U) == expected);
    CHECK(mojo8_video_set_backdrop_color(ctx, 1U) == expected);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, &pixel, 1U) == expected);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, &pixel, 1U) == expected);
    CHECK(mojo8_video_set_bg_pattern_table(ctx, 1U) == expected);
    CHECK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_HORIZONTAL) == expected);
    CHECK(mojo8_video_set_mirroring(ctx, (mojo8_mirroring_t)4) == expected);
    CHECK(mojo8_video_set_bg_scroll(ctx, 5U, 7U) == expected);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 0U, 0U, 0U) == expected);
    CHECK(mojo8_video_set_nametable_block(ctx, 0U, 0U, 0U, 0U) == expected);
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, &tile, 1U) == expected);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 0U, &pixel, 1U) == expected);
    CHECK(mojo8_video_set_obj_pattern_table(ctx, 1U) == expected);
    CHECK(mojo8_video_set_sprite_mode(ctx, MOJO8_SPRITE_MODE_8X16) == expected);
    CHECK(mojo8_video_set_sprite_mode(ctx, (mojo8_sprite_mode_t)2) == expected);
    CHECK(mojo8_video_set_sprite_offset(ctx, -2, 3) == expected);
    CHECK(mojo8_video_set_sprite(ctx, 0U, &sprite) == expected);
    CHECK(mojo8_video_clear_sprites(ctx) == expected);
    CHECK(mojo8_video_set_mask(ctx, &mask) == expected);
}

static void check_audio_only_bytes(mojo8_context_t* ctx, const uint8_t* expected) {
    uint8_t actual[AUDIO_ONLY_BYTES];
    CHECK(mojo8_state_save(ctx, actual, sizeof(actual), NULL) == MOJO8_OK);
    CHECK(memcmp(actual, expected, sizeof(actual)) == 0);
}

static void test_audio_only_video(void) {
    const mojo8_config_t cfg = audio_only_config();
    mojo8_context_t* ctx = create_context(&cfg);
    CHECK(!mojo8_video_is_enabled(NULL) && !mojo8_video_is_enabled(ctx));
    uint16_t width = 1U, height = 1U, tc = 1U, tr = 1U, bc = 1U, br = 1U;
    CHECK(mojo8_video_get_size(ctx, &width, &height) == MOJO8_OK);
    CHECK(width == 0U && height == 0U);
    CHECK(mojo8_video_get_size(NULL, &width, &height) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_size(ctx, NULL, &height) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_size(ctx, &width, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_nametable_size(ctx, &tc, &tr, &bc, &br) == MOJO8_OK);
    CHECK(tc == 0U && tr == 0U && bc == 0U && br == 0U);
    CHECK(mojo8_video_get_nametable_size(ctx, NULL, NULL, NULL, NULL) == MOJO8_OK);
    CHECK(mojo8_video_get_nametable_size(NULL, &tc, &tr, &bc, &br) == MOJO8_ERR_INVALID_ARG);
    mojo8_video_mask_t mask = {true, true, true, true};
    mojo8_video_status_t status = {true, true};
    CHECK(mojo8_video_get_mask(ctx, &mask) == MOJO8_OK);
    CHECK(!mask.show_bg && !mask.show_sprites && !mask.clip_bg_left && !mask.clip_sprites_left);
    CHECK(mojo8_video_get_mask(NULL, &mask) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_mask(ctx, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_status(ctx, &status) == MOJO8_OK);
    CHECK(!status.sprite_0_hit && !status.sprite_overflow);
    CHECK(mojo8_video_get_status(NULL, &status) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_get_status(ctx, NULL) == MOJO8_ERR_INVALID_ARG);

    uint8_t before[AUDIO_ONLY_BYTES];
    CHECK(mojo8_state_save(ctx, before, sizeof(before), NULL) == MOJO8_OK);
    check_disabled_video_calls(NULL, MOJO8_ERR_INVALID_ARG);
    check_disabled_video_calls(ctx, MOJO8_ERR_INVALID_CONFIG);
    CHECK(mojo8_video_render(ctx, NULL, 0U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_pattern_tiles(ctx, 0U, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_obj_palette(ctx, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_nametable_tiles(ctx, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_write_nametable_blocks(ctx, 0U, NULL, 1U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_sprite(ctx, 0U, NULL) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_video_set_mask(ctx, NULL) == MOJO8_ERR_INVALID_ARG);
    check_audio_only_bytes(ctx, before);
    mojo8_destroy(ctx);
}

static void test_audio_only_state(void) {
    mojo8_config_t cfg = audio_only_config();
    mojo8_context_t* ctx = create_context(&cfg);
    cfg.video = scene_config().video;
    mojo8_context_t* video = create_scene(&cfg);
    CHECK(mojo8_video_is_enabled(video));
    CHECK(mojo8_state_size(video) == STATE_BYTES);
    CHECK(mojo8_state_size(ctx) == AUDIO_ONLY_BYTES);

    /* Start pulse, triangle, noise and DMC together. Save while DMC is in flight. */
    start_audio(ctx);
    start_audio(video);
    int16_t pcm[2 * STATE_SAMPLES], reference[2 * STATE_SAMPLES];
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 1U);
    CHECK(mojo8_audio_render(ctx, pcm, STATE_SAMPLES) == MOJO8_OK);
    CHECK(mojo8_audio_render(video, reference, STATE_SAMPLES) == MOJO8_OK);
    CHECK(memcmp(pcm, reference, sizeof(pcm)) == 0);
    CHECK(mojo8_audio_dmc_is_active(ctx, 0U));
    uint8_t saved[AUDIO_ONLY_BYTES], full[STATE_BYTES];
    size_t written = 0U;
    CHECK(mojo8_state_save(ctx, saved, sizeof(saved), &written) == MOJO8_OK);
    CHECK(written == sizeof(saved));
    for (size_t i = 24U; i < 44U; ++i) {
        CHECK(saved[i] == 0U); /* Video config */
    }
    for (size_t i = 76U; i < STATE_PATTERNS; ++i) {
        CHECK(saved[i] == (i == 92U ? MOJO8_MIRROR_SINGLE : 0U));
    }
    CHECK(mojo8_state_save(video, full, sizeof(full), NULL) == MOJO8_OK);
    CHECK(memcmp(saved + STATE_PATTERNS, full + STATE_AUDIO, STATE_BYTES - STATE_AUDIO) == 0);

    CHECK(mojo8_reset(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 0U && !mojo8_video_is_enabled(ctx));
    CHECK(!mojo8_audio_dmc_is_active(ctx, 0U));
    CHECK(mojo8_state_load(ctx, saved, sizeof(saved)) == MOJO8_OK);
    check_audio_only_bytes(ctx, saved);
    CHECK(mojo8_audio_render(ctx, pcm, STATE_SAMPLES) == MOJO8_OK);
    CHECK(mojo8_audio_render(video, reference, STATE_SAMPLES) == MOJO8_OK);
    CHECK(memcmp(pcm, reference, sizeof(pcm)) == 0);
    CHECK(!mojo8_audio_dmc_is_active(ctx, 0U));

    /* The live audio has advanced past both incoming snapshots. */
    uint8_t before[AUDIO_ONLY_BYTES];
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_state_save(ctx, before, sizeof(before), NULL) == MOJO8_OK);
    CHECK(mojo8_state_load(ctx, full, sizeof(full)) == MOJO8_ERR_CONFIG_MISMATCH);
    check_audio_only_bytes(ctx, before);
    CHECK(mojo8_state_save(video, full, sizeof(full), NULL) == MOJO8_OK);
    CHECK(mojo8_state_load(video, saved, sizeof(saved)) == MOJO8_ERR_CONFIG_MISMATCH);
    state_compare_bytes(video, full);

    /* Mutate every byte of the registers, mask and status independently, including
     * the high bytes of scroll and signed offsets. Use valid enum and bool values. */
    for (size_t i = 76U; i < STATE_PATTERNS; ++i) {
        uint8_t bad[AUDIO_ONLY_BYTES];
        memcpy(bad, saved, sizeof(bad));
        bad[i] = 1U; /* Mirroring changes from SINGLE (2) to VERTICAL (1). */
        state_reseal(bad, sizeof(bad));
        const mojo8_status_t result = mojo8_state_load(ctx, bad, sizeof(bad));
        if (result != MOJO8_ERR_INVALID_STATE) {
            fprintf(stderr, "FAIL: audio-only state byte %zu, got %d\n", i, (int)result);
            exit(EXIT_FAILURE);
        }
        check_audio_only_bytes(ctx, before);
    }
    CHECK(mojo8_audio_render(ctx, pcm, STATE_SAMPLES) == MOJO8_OK);
    CHECK(mojo8_audio_render(video, reference, STATE_SAMPLES) == MOJO8_OK);
    CHECK(memcmp(pcm, reference, sizeof(pcm)) == 0);
    mojo8_destroy(video);
    mojo8_destroy(ctx);
}

int main(void) {
    test_validation();
    test_lifecycle();
    test_video_configs();
    test_minimal();
    test_vram();
    test_pattern_tiles();
    test_pattern_tile_inspection();
    test_pattern_scanline();
    test_mirroring();
    test_sprite_flips();
    test_tall_sprites();
    test_sprite_offsets();
    test_sprite_priority();
    test_overflow();
    test_reset();
    test_reset_during_render();
    test_scanlines();
    test_sprite0_hit();
    test_mask_and_hit_exclusions();
    test_fine_scroll();
    test_periods();
    test_channel_validation();
    test_pulse();
    test_sweep(false, false, 58U); /* 19 + 9 */
    test_sweep(true, false, 22U);  /* 19 - 9 */
    test_sweep(true, true, 20U);   /* 19 - 9 - 1 */
    test_sequencer(MOJO8_AUDIO_FRAME_SEQ_OFF);
    test_sequencer(MOJO8_AUDIO_FRAME_SEQ_4_STEP);
    test_sequencer(MOJO8_AUDIO_FRAME_SEQ_5_STEP);
    test_sequencer_off();
    test_triangle();
    test_noise_sequence(MOJO8_NOISE_LONG, 32767U, 1U);
    test_noise_sequence(MOJO8_NOISE_SHORT, 93U, 6U);
    test_noise_envelope();
    test_dmc();
    test_dmc_finish();
    test_dmc_mute(true, 1U);
    test_dmc_mute(false, 1U);
    test_dmc_mute(true, 3U);
    test_dmc_mute(false, 3U);
    test_fractional_clock();
    test_panning(1U);
    test_panning(2U);
    test_mixers();
    test_peak_mix(8000U, MOJO8_AUDIO_MIXER_NES_NONLINEAR);
    test_peak_mix(192000U, MOJO8_AUDIO_MIXER_NES_NONLINEAR);
    test_peak_mix(8000U, MOJO8_AUDIO_MIXER_LINEAR);
    test_peak_mix(192000U, MOJO8_AUDIO_MIXER_LINEAR);
    test_filter(8000U);
    test_filter(44100U);
    test_filter(192000U);
    test_audio(1U);
    test_audio(2U);
    test_inspection_errors();
    test_inspection_callbacks();
    test_inspection_round_trip();
    test_dmc_status();
    test_audio_only_config();
    test_audio_only_allocations();
    test_audio_only_video();
    test_audio_only_video_inspection();
    test_audio_only_status_inspection();
    test_audio_only_state();
    test_state_replay(MOJO8_SPRITE_MODE_8X8);
    test_state_replay(MOJO8_SPRITE_MODE_8X16);
    test_state_minimal();
    test_state_errors();
    test_state_corruption();
    /* Q28 low-pass gains for negative and positive poles, respectively. */
    test_state_filter_limits(44100U, 163095312);
    test_state_filter_limits(96000U, 88656946);
    test_state_filtered_sweep();
    test_state_boundaries();
    printf("mojo8 tests passed (version %s)\n", mojo8_version_string());
    return EXIT_SUCCESS;
}
