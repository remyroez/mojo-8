#include "mojo8/mojo8.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(expr)                                                                               \
    do {                                                                                          \
        if (!(expr)) {                                                                            \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #expr);                      \
            g_failures += 1;                                                                      \
        }                                                                                         \
    } while (0)

static void test_presets_and_validation(void) {
    mojo8_profile_t p;

    CHECK(mojo8_profile_init_preset(&p, MOJO8_PRESET_FES_NES) == MOJO8_OK);
    CHECK(mojo8_profile_validate(&p) == MOJO8_OK);
    CHECK(p.video.width == 256U && p.video.height == 240U);
    CHECK(p.video.max_sprites == 64U && p.video.max_sprites_per_scanline == 8U);
    CHECK(p.audio.pulse_channels == 2U);

    CHECK(mojo8_profile_init_preset(&p, MOJO8_PRESET_HANDHELD_8) == MOJO8_OK);
    CHECK(mojo8_profile_validate(&p) == MOJO8_OK);
    CHECK(p.video.width == 160U && p.video.height == 144U);
    CHECK(p.video.master_palette_size == 4U);

    CHECK(mojo8_profile_init_preset(&p, MOJO8_PRESET_MASTER_8) == MOJO8_OK);
    CHECK(mojo8_profile_validate(&p) == MOJO8_OK);
    CHECK(p.video.width == 256U && p.video.height == 192U);

    /* Non-tile-aligned width must fail validation. */
    p.video.width = 255U;
    CHECK(mojo8_profile_validate(&p) == MOJO8_ERR_INVALID_PROFILE);
}

static void test_video_rendering(void) {
    mojo8_config_t cfg;
    CHECK(mojo8_config_init_default(&cfg, MOJO8_PRESET_FES_NES) == MOJO8_OK);

    mojo8_context_t* ctx = NULL;
    CHECK(mojo8_create(&cfg, &ctx) == MOJO8_OK);
    CHECK(ctx != NULL);

    uint16_t w = 0U;
    uint16_t h = 0U;
    CHECK(mojo8_video_get_size(ctx, &w, &h) == MOJO8_OK);
    CHECK(w == 256U && h == 240U);

    CHECK(mojo8_video_set_demo_pattern(ctx, true) == MOJO8_OK);
    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 1U);

    size_t stride = (size_t)w * mojo8_pixel_format_bytes_per_pixel(MOJO8_PIXEL_FORMAT_XRGB8888);
    uint8_t* fb = (uint8_t*)calloc((size_t)h, stride);
    CHECK(fb != NULL);

    /* Too-small stride rejected. */
    CHECK(mojo8_video_render(ctx, fb, stride - 4U, MOJO8_PIXEL_FORMAT_XRGB8888) ==
          MOJO8_ERR_BUFFER_TOO_SMALL);

    /* Valid render produces non-zero alpha/color pixels. */
    CHECK(mojo8_video_render(ctx, fb, stride, MOJO8_PIXEL_FORMAT_XRGB8888) == MOJO8_OK);
    uint32_t first_pixel = 0U;
    memcpy(&first_pixel, fb, sizeof(first_pixel));
    CHECK((first_pixel & 0xFF000000U) == 0xFF000000U);

    /* RGB565 output also works. */
    size_t stride565 = (size_t)w * mojo8_pixel_format_bytes_per_pixel(MOJO8_PIXEL_FORMAT_RGB565);
    CHECK(mojo8_video_render(ctx, fb, stride565, MOJO8_PIXEL_FORMAT_RGB565) == MOJO8_OK);

    free(fb);
    mojo8_destroy(ctx);
}

static void test_audio_synthesis_and_determinism(void) {
    mojo8_config_t cfg;
    CHECK(mojo8_config_init_default(&cfg, MOJO8_PRESET_FES_NES) == MOJO8_OK);

    mojo8_context_t* ctx_a = NULL;
    mojo8_context_t* ctx_b = NULL;
    CHECK(mojo8_create(&cfg, &ctx_a) == MOJO8_OK);
    CHECK(mojo8_create(&cfg, &ctx_b) == MOJO8_OK);

    CHECK(mojo8_audio_set_pulse(ctx_a, 0U, 440U, MOJO8_DUTY_25, 10U) == MOJO8_OK);
    CHECK(mojo8_audio_set_pulse(ctx_b, 0U, 440U, MOJO8_DUTY_25, 10U) == MOJO8_OK);

    /* Out-of-range channel index rejected for FES-NES (2 pulse channels). */
    CHECK(mojo8_audio_set_pulse(ctx_a, 2U, 440U, MOJO8_DUTY_50, 8U) == MOJO8_ERR_OUT_OF_RANGE);

    int16_t pcm_a[512];
    int16_t pcm_b[512];
    CHECK(mojo8_audio_render(ctx_a, pcm_a, 256U) == MOJO8_OK);
    CHECK(mojo8_audio_render(ctx_b, pcm_b, 256U) == MOJO8_OK);

    /* Two identical contexts must generate bit-identical PCM. */
    CHECK(memcmp(pcm_a, pcm_b, sizeof(pcm_a)) == 0);

    bool has_positive = false;
    bool has_negative = false;
    for (size_t i = 0; i < 512U; ++i) {
        if (pcm_a[i] > 0) {
            has_positive = true;
        }
        if (pcm_a[i] < 0) {
            has_negative = true;
        }
    }
    CHECK(has_positive && has_negative);

    /* Muting zeroes output. */
    CHECK(mojo8_audio_set_muted(ctx_a, true) == MOJO8_OK);
    CHECK(mojo8_audio_is_muted(ctx_a));
    CHECK(mojo8_audio_render(ctx_a, pcm_a, 256U) == MOJO8_OK);
    bool all_zero = true;
    for (size_t i = 0; i < 512U; ++i) {
        if (pcm_a[i] != 0) {
            all_zero = false;
            break;
        }
    }
    CHECK(all_zero);

    mojo8_destroy(ctx_a);
    mojo8_destroy(ctx_b);
}

int main(void) {
    test_presets_and_validation();
    test_video_rendering();
    test_audio_synthesis_and_determinism();

    if (g_failures > 0) {
        fprintf(stderr, "mojo8 tests failed: %d failure(s)\n", g_failures);
        return EXIT_FAILURE;
    }

    printf("mojo8 tests passed (version %s)\n", mojo8_version_string());
    return EXIT_SUCCESS;
}
