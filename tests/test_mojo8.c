#include "mojo8/mojo8.h"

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
            .sample_rate = 44100U, .output_channels = 2U, .pulse_channels = 2U,
            .triangle_channels = 1U, .noise_channels = 1U, .dpcm_channels = 1U, .dac_bits = 4U,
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
    CHECK_INVALID(audio.pulse_channels, MOJO8_MAX_PULSE_CHANNELS + 1U);
    CHECK_INVALID(audio.dac_bits, 0U);
    CHECK_INVALID(audio.dac_bits, 17U);
#undef CHECK_INVALID

    cfg = make_config(1024U, 1024U, 256U);
    cfg.audio.sample_rate = 8000U;
    cfg.audio.pulse_channels = 0U;
    cfg.audio.dac_bits = 1U;
    CHECK(mojo8_config_validate(&cfg) == MOJO8_OK);
    cfg.audio.sample_rate = 192000U;
    cfg.audio.pulse_channels = MOJO8_MAX_PULSE_CHANNELS;
    cfg.audio.dac_bits = 16U;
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
    CHECK(steps == 7U && log.active_allocs == steps && log.frees == 0U);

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
    CHECK_FIELD(audio.output_channels);
    CHECK_FIELD(audio.pulse_channels);
    CHECK_FIELD(audio.triangle_channels);
    CHECK_FIELD(audio.noise_channels);
    CHECK_FIELD(audio.wave_channels);
    CHECK_FIELD(audio.dpcm_channels);
    CHECK_FIELD(audio.dac_bits);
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
    cfg.audio.dpcm_channels = 0U;
    cfg.audio.wave_channels = 1U;
    test_video(cfg);

    cfg.video.width = 256U;
    cfg.video.height = 192U;
    cfg.video.palette_size = 64U;
    cfg.video.colors_per_palette = 16U;
    cfg.video.obj_palette_count = 1U;
    cfg.video.tiles_per_pattern_table = 512U;
    cfg.video.max_sprites = 64U;
    cfg.video.max_sprites_per_scanline = 8U;
    cfg.audio.wave_channels = 0U;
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
    allocation_log_t log = {.fail_at = SIZE_MAX};
    cfg.allocator = (mojo8_allocator_t){test_alloc, test_free, &log};
    mojo8_context_t* ctx = create_context(&cfg);
    CHECK(log.allocations == 5U);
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

static void test_audio(uint8_t channels) {
    mojo8_config_t cfg = make_config(160U, 144U, 4U);
    cfg.audio.output_channels = channels;
    mojo8_context_t* a = create_context(&cfg);
    mojo8_context_t* b = create_context(&cfg);
    enum { frames = 257, split = 103 };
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
    CHECK(mojo8_audio_set_pulse(NULL, 0U, 440U, MOJO8_DUTY_25, 10U) == MOJO8_ERR_INVALID_ARG);
    CHECK(mojo8_audio_set_pulse(a, 2U, 440U, MOJO8_DUTY_25, 10U) == MOJO8_ERR_OUT_OF_RANGE);
    CHECK(mojo8_audio_set_pulse(a, 0U, 440U, (mojo8_pulse_duty_t)4, 10U) == MOJO8_ERR_INVALID_ARG);

    CHECK(mojo8_audio_set_pulse(a, 0U, 440U, MOJO8_DUTY_25, 10U) == MOJO8_OK);
    CHECK(mojo8_audio_set_pulse(b, 0U, 440U, MOJO8_DUTY_25, 10U) == MOJO8_OK);
    CHECK(mojo8_audio_set_pulse(a, 1U, 220U, MOJO8_DUTY_50, 4U) == MOJO8_OK);
    CHECK(mojo8_audio_set_pulse(b, 1U, 220U, MOJO8_DUTY_50, 4U) == MOJO8_OK);

    /* Splitting a render must preserve phase and interleaved sample order. */
    memset(pcm, 0xAA, sizeof(pcm));
    memset(reference, 0x55, sizeof(reference));
    CHECK(mojo8_audio_render(a, pcm, frames) == MOJO8_OK);
    CHECK(mojo8_audio_render(b, reference, split) == MOJO8_OK);
    CHECK(mojo8_audio_render(b, NULL, 0U) == MOJO8_OK);
    CHECK(mojo8_audio_render(b, reference + split * channels, frames - split) == MOJO8_OK);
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

int main(void) {
    test_validation();
    test_lifecycle();
    test_video_configs();
    test_minimal();
    test_vram();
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
    test_audio(1U);
    test_audio(2U);
    printf("mojo8 tests passed (version %s)\n", mojo8_version_string());
    return EXIT_SUCCESS;
}
