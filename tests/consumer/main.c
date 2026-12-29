/* Downstream smoke test: uses the public API only, exactly as an external project would. */
#include <mojo8/mojo8.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIDTH 128U
#define HEIGHT 128U
#define PCM_FRAMES 735U /* 44100 Hz / 60 fps */

#define CHECK(expr)                                                           \
    do {                                                                      \
        if (!(expr)) {                                                        \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #expr); \
            exit(EXIT_FAILURE);                                               \
        }                                                                     \
    } while (0)

static uint8_t s_frame[WIDTH * HEIGHT];
static uint8_t s_replayed_frame[WIDTH * HEIGHT];
static int16_t s_pcm[PCM_FRAMES];
static int16_t s_replayed_pcm[PCM_FRAMES];

int main(void) {
    const mojo8_config_t config = {
        .video = {
            .width = WIDTH, .height = HEIGHT,
            .tile_width = 8U, .tile_height = 8U,
            .attribute_cell_width = 16U, .attribute_cell_height = 16U,
            .palette_size = 64U,
            .bg_palette_count = 1U, .colors_per_palette = 4U,
            .pattern_table_count = 1U, .tiles_per_pattern_table = 16U,
            .nametable_count = 1U,
        },
        .audio = {
            .sample_rate = 44100U, .clock_hz = 1789773U,
            .output_channels = 1U, .pulse_channels = 1U,
        },
    };
    mojo8_context_t* ctx = NULL;
    CHECK(mojo8_create(&config, &ctx) == MOJO8_OK);

    /* One solid tile at tile position (1, 1), on top of the backdrop. */
    uint8_t tile[8U * 8U];
    memset(tile, 1, sizeof(tile));
    const uint8_t palette[4] = {0U, 33U, 34U, 35U};
    const mojo8_video_mask_t mask = {.show_bg = true};
    CHECK(mojo8_video_set_pattern_tile(ctx, 0U, 1U, tile, sizeof(tile)) == MOJO8_OK);
    CHECK(mojo8_video_set_bg_palette(ctx, 0U, palette, 4U) == MOJO8_OK);
    CHECK(mojo8_video_set_backdrop_color(ctx, 7U) == MOJO8_OK);
    CHECK(mojo8_video_set_nametable_tile(ctx, 0U, 1U, 1U, 1U) == MOJO8_OK);
    CHECK(mojo8_video_set_mask(ctx, &mask) == MOJO8_OK);

    const mojo8_pulse_params_t pulse = {
        .enabled = true,
        .timer_period = mojo8_audio_mhz_to_pulse_period(config.audio.clock_hz, 440000U),
        .duty = MOJO8_DUTY_50,
        .envelope = {.constant_volume = true, .volume_or_period = 15U},
    };
    CHECK(mojo8_audio_set_pulse(ctx, 0U, &pulse) == MOJO8_OK);

    const size_t state_size = mojo8_state_size(ctx);
    size_t written = 0U;
    void* state = malloc(state_size);
    CHECK(state != NULL);
    CHECK(mojo8_state_save(ctx, state, state_size, &written) == MOJO8_OK);
    CHECK(written == state_size);

    CHECK(mojo8_step_frame(ctx) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 1U);
    CHECK(mojo8_video_render(ctx, s_frame, WIDTH) == MOJO8_OK);
    CHECK(s_frame[0] == 7U);
    CHECK(s_frame[8U * WIDTH + 8U] == 33U);
    CHECK(mojo8_audio_render(ctx, s_pcm, PCM_FRAMES) == MOJO8_OK);
    bool audible = false;
    for (size_t i = 0U; i < PCM_FRAMES; ++i) {
        audible = audible || s_pcm[i] != 0;
    }
    CHECK(audible);

    /* Replaying from the saved state must give the same picture and sound. */
    CHECK(mojo8_state_load(ctx, state, state_size) == MOJO8_OK);
    CHECK(mojo8_get_frame_count(ctx) == 0U);
    CHECK(mojo8_video_render(ctx, s_replayed_frame, WIDTH) == MOJO8_OK);
    CHECK(mojo8_audio_render(ctx, s_replayed_pcm, PCM_FRAMES) == MOJO8_OK);
    CHECK(memcmp(s_frame, s_replayed_frame, sizeof(s_frame)) == 0);
    CHECK(memcmp(s_pcm, s_replayed_pcm, sizeof(s_pcm)) == 0);

    free(state);
    mojo8_destroy(ctx);
    printf("mojo8 %s: consumer smoke test passed\n", mojo8_version_string());
    return EXIT_SUCCESS;
}
