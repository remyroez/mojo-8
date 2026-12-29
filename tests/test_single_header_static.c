#define MOJO8_STATIC
#define MOJO8_IMPLEMENTATION
#include "mojo8.h"

#include <stdlib.h>

/* Deliberately use only a subset of the static API to catch unused-function warnings. */
int main(void) {
    const mojo8_config_t config = {
        .video = {
            .width = 1U, .height = 1U, .tile_width = 1U, .tile_height = 1U,
            .attribute_cell_width = 1U, .attribute_cell_height = 1U,
            .palette_size = 2U, .colors_per_palette = 1U, .bg_palette_count = 1U,
            .pattern_table_count = 1U, .tiles_per_pattern_table = 1U, .nametable_count = 1U,
        },
        .audio = {
            .sample_rate = 8000U, .clock_hz = 8000U, .output_channels = 1U,
            .mixer = MOJO8_AUDIO_MIXER_LINEAR,
        },
    };
    mojo8_context_t* ctx = NULL;
    if (mojo8_create(&config, &ctx) != MOJO8_OK) {
        return EXIT_FAILURE;
    }

    const size_t size = mojo8_state_size(ctx);
    void* state = malloc(size);
    uint8_t pixel = 0U;
    int16_t sample = 1;
    const bool ok = state != NULL &&
        mojo8_video_set_backdrop_color(ctx, 1U) == MOJO8_OK &&
        mojo8_audio_render(ctx, &sample, 1U) == MOJO8_OK && sample == 0 &&
        mojo8_state_save(ctx, state, size, NULL) == MOJO8_OK &&
        mojo8_reset(ctx) == MOJO8_OK &&
        mojo8_state_load(ctx, state, size) == MOJO8_OK &&
        mojo8_video_render(ctx, &pixel, 1U) == MOJO8_OK && pixel == 1U;
    free(state);
    mojo8_destroy(ctx);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
