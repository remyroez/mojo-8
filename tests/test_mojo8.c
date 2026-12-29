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
            .bg_palette_count = 1U, .obj_palette_count = 2U,
            .max_sprites = 64U, .max_sprites_per_scanline = 8U,
        },
        .audio = {
            .sample_rate = 44100U, .output_channels = 2U, .pulse_channels = 2U,
            .triangle_channels = 1U, .noise_channels = 1U, .dac_bits = 4U,
        },
    };
}

typedef struct {
    unsigned allocations;
    unsigned frees;
    bool fail;
} allocation_log_t;

static void* test_alloc(size_t size, void* user_data) {
    allocation_log_t* log = user_data;
    ++log->allocations;
    return log->fail ? NULL : malloc(size);
}

static void test_free(void* ptr, void* user_data) {
    allocation_log_t* log = user_data;
    CHECK(ptr != NULL);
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
}

static mojo8_context_t* create_context(const mojo8_config_t* cfg) {
    mojo8_context_t* ctx = NULL;
    CHECK(mojo8_create(cfg, &ctx) == MOJO8_OK);
    CHECK(ctx != NULL);
    return ctx;
}

static void test_lifecycle(void) {
    allocation_log_t log = {0};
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
    log.fail = true;
    CHECK(mojo8_create(&cfg, &ctx) == MOJO8_ERR_OUT_OF_MEMORY);
    CHECK(ctx == NULL && log.allocations == 1U && log.frees == 0U);
    log.fail = false;
    ctx = create_context(&cfg);
    CHECK(log.allocations == 2U && log.frees == 0U);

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
    mojo8_destroy(ctx);
    CHECK(log.frees == 1U);
}

static void test_video(uint16_t width, uint16_t height, uint16_t colors) {
    const mojo8_config_t cfg = make_config(width, height, colors);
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
        memset(padded, 0xAA, padded_size);
        memset(packed, 0x55, packed_size);
        CHECK(mojo8_video_render(a, padded, stride) == MOJO8_OK);
        CHECK(mojo8_video_render(b, packed, width) == MOJO8_OK);
        for (size_t i = 0U; i < packed_size; ++i) {
            CHECK(packed[i] == 0U);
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
    test_video(256U, 240U, 64U);
    test_video(160U, 144U, 4U);
    test_video(64U, 64U, 1U);
    test_video(256U, 192U, 256U);
    test_audio(1U);
    test_audio(2U);
    printf("mojo8 tests passed (version %s)\n", mojo8_version_string());
    return EXIT_SUCCESS;
}
