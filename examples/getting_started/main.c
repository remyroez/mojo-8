/*
 * MOJO-8 getting started: one tile, one sprite, scrolling, and sound, in pure C11.
 *
 * docs/getting-started.md explains this program step by step. It opens no window and no audio
 * device. Where a real host would show the picture and queue the sound, it checks them instead, and
 * it exits with a nonzero status if anything is wrong.
 */
#include <mojo8/mojo8.h>

#include <stdio.h>
#include <stdlib.h>

#define WIDTH 256U
#define HEIGHT 240U
#define TILE_SIZE 8U
#define TILE_COLS (WIDTH / TILE_SIZE)
#define TILE_ROWS (HEIGHT / TILE_SIZE)

#define SAMPLE_RATE 44100U
#define CLOCK_HZ 1789773U

/* 59.94 fps, so that a video frame is not a whole number of PCM frames (it is 735.735). */
#define FPS_NUM 60000U
#define FPS_DEN 1001U
#define MAX_PCM_FRAMES (SAMPLE_RATE * FPS_DEN / FPS_NUM + 1U)

#define FRAME_COUNT 120U
#define NOTE_FRAMES 30U
#define SLIDE_FRAME 15U

/* Master palette indices. What they look like is up to the host. */
#define COLOR_SKY 33U
#define COLOR_BRICK 22U
#define COLOR_MORTAR 7U
#define COLOR_BALL 40U

#define TILE_BRICK 1U /* Tile 0 stays blank, as every tile does after mojo8_create(). */
#define TILE_BALL 2U
#define GROUND_ROW (TILE_ROWS - 2U)

#define BALL_Y 100U
#define BALL_START_X 16U

/* Unlike assert(), this also works in release builds. */
#define CHECK(expr)                                                           \
    do {                                                                      \
        if (!(expr)) {                                                        \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #expr); \
            exit(EXIT_FAILURE);                                               \
        }                                                                     \
    } while (0)

#define CHECK_OK(call) CHECK((call) == MOJO8_OK)

/* One byte per pixel: a color of the sub-palette, where 0 is transparent. */
static const uint8_t k_brick[TILE_SIZE * TILE_SIZE] = {
    1, 1, 1, 2, 1, 1, 1, 1,
    1, 1, 1, 2, 1, 1, 1, 1,
    1, 1, 1, 2, 1, 1, 1, 1,
    2, 2, 2, 2, 2, 2, 2, 2,
    1, 1, 1, 1, 1, 1, 1, 2,
    1, 1, 1, 1, 1, 1, 1, 2,
    1, 1, 1, 1, 1, 1, 1, 2,
    2, 2, 2, 2, 2, 2, 2, 2,
};

static const uint8_t k_ball[TILE_SIZE * TILE_SIZE] = {
    0, 0, 1, 1, 1, 1, 0, 0,
    0, 1, 1, 1, 1, 1, 1, 0,
    1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1,
    0, 1, 1, 1, 1, 1, 1, 0,
    0, 0, 1, 1, 1, 1, 0, 0,
};

static uint8_t s_frame[WIDTH * HEIGHT]; /* Master palette indices. */
static int16_t s_pcm[MAX_PCM_FRAMES];   /* Mono. */

/* Step 1: choose the hardware limits and create the machine. */
static mojo8_context_t* create_console(void) {
    const mojo8_config_t config = {
        .video = {
            .width = WIDTH, .height = HEIGHT,
            .tile_width = TILE_SIZE, .tile_height = TILE_SIZE,
            .attribute_cell_width = 16U, .attribute_cell_height = 16U,
            .palette_size = 64U,
            .bg_palette_count = 4U, .obj_palette_count = 4U, .colors_per_palette = 4U,
            .pattern_table_count = 1U, .tiles_per_pattern_table = 256U,
            .nametable_count = 2U,
            .max_sprites = 64U, .max_sprites_per_scanline = 8U,
        },
        .audio = {
            .sample_rate = SAMPLE_RATE, .clock_hz = CLOCK_HZ,
            .output_channels = 1U, .pulse_channels = 2U,
            .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_4_STEP, /* Clocks the envelopes. */
            .enable_filter = true,
        },
    };
    mojo8_context_t* ctx = NULL;
    CHECK_OK(mojo8_create(&config, &ctx));
    return ctx;
}

/* Step 2: one background tile, repeated along the ground. */
static void load_background(mojo8_context_t* ctx) {
    const uint8_t palette[4] = {0U, COLOR_BRICK, COLOR_MORTAR, 0U}; /* Entry 0 is never shown. */

    CHECK_OK(mojo8_video_set_pattern_tile(ctx, 0U, TILE_BRICK, k_brick, sizeof(k_brick)));
    CHECK_OK(mojo8_video_set_bg_palette(ctx, 0U, palette, 4U));
    CHECK_OK(mojo8_video_set_backdrop_color(ctx, COLOR_SKY));

    /* Two nametables side by side. Every attribute cell already uses BG sub-palette 0. */
    CHECK_OK(mojo8_video_set_mirroring(ctx, MOJO8_MIRROR_VERTICAL));
    for (uint8_t nametable = 0U; nametable < 2U; ++nametable) {
        for (uint16_t x = 0U; x < TILE_COLS; ++x) {
            /* Leave a gap in the ground every eight tiles, so that scrolling is visible. */
            if (x % 8U != 7U) {
                CHECK_OK(mojo8_video_set_nametable_tile(ctx, nametable, x, GROUND_ROW, TILE_BRICK));
            }
        }
    }
}

/* Step 3: one sprite. Its tile and palette are loaded once; its position changes every frame. */
static void load_sprite(mojo8_context_t* ctx) {
    const uint8_t palette[4] = {0U, COLOR_BALL, 0U, 0U};

    CHECK_OK(mojo8_video_set_pattern_tile(ctx, 0U, TILE_BALL, k_ball, sizeof(k_ball)));
    CHECK_OK(mojo8_video_set_obj_palette(ctx, 0U, palette, 4U));
}

static void move_ball(mojo8_context_t* ctx, uint32_t x) {
    const mojo8_sprite_t ball = {
        .x = (uint16_t)x, .y = BALL_Y,
        .tile_index = TILE_BALL,
        .palette = 0U,
    };
    CHECK_OK(mojo8_video_set_sprite(ctx, 0U, &ball));
}

/* Step 5: start a note with the triggers set, then change its pitch with the triggers clear. */
static void update_sound(mojo8_context_t* ctx, mojo8_pulse_params_t* pulse, uint32_t frame) {
    const uint32_t note_frame = frame % NOTE_FRAMES;

    if (note_frame == 0U) {
        pulse->enabled = true;
        pulse->duty = MOJO8_DUTY_50;
        pulse->timer_period = mojo8_audio_mhz_to_pulse_period(CLOCK_HZ, 440000U); /* 440 Hz */
        pulse->envelope.volume_or_period = 7U; /* Fade by one level every 8 quarter frames. */
        pulse->envelope.restart = true;        /* Triggers: a new note starts here. */
        pulse->reset_phase = true;
        CHECK_OK(mojo8_audio_set_pulse(ctx, 0U, pulse));

        /* Clear them at once, so that no later write restarts the note by accident. */
        pulse->envelope.restart = false;
        pulse->reset_phase = false;
    } else if (note_frame == SLIDE_FRAME) {
        pulse->timer_period = mojo8_audio_mhz_to_pulse_period(CLOCK_HZ, 660000U); /* 660 Hz */
        CHECK_OK(mojo8_audio_set_pulse(ctx, 0U, pulse));
    }
}

/* Step 6: what the picture must look like for a given scroll and ball position. */
static void check_picture(uint32_t scroll_x, uint32_t ball_x) {
    const uint32_t ground_y = GROUND_ROW * TILE_SIZE;
    for (uint32_t x = 0U; x < WIDTH; ++x) {
        const uint32_t world_x = (scroll_x + x) % (2U * WIDTH);
        const bool gap = (world_x / TILE_SIZE) % 8U == 7U;
        const uint8_t brick = k_brick[world_x % TILE_SIZE] == 1U ? COLOR_BRICK : COLOR_MORTAR;
        CHECK(s_frame[ground_y * WIDTH + x] == (gap ? COLOR_SKY : brick));
    }
    CHECK(s_frame[0] == COLOR_SKY);
    CHECK(s_frame[(BALL_Y + 4U) * WIDTH + ball_x + 4U] == COLOR_BALL);
    CHECK(s_frame[BALL_Y * WIDTH + ball_x] == COLOR_SKY); /* The corner is transparent. */
}

int main(void) {
    mojo8_context_t* ctx = create_console();
    load_background(ctx);
    load_sprite(ctx);

    mojo8_pulse_params_t pulse = {0};
    uint32_t pcm_remainder = 0U;
    uint32_t pcm_total = 0U;
    bool audible = false;

    /* Step 4: a real host runs this loop body once per video frame. */
    for (uint32_t frame = 0U; frame < FRAME_COUNT; ++frame) {
        CHECK_OK(mojo8_step_frame(ctx)); /* Only counts the frame. */

        /* Game logic: write registers, VRAM, and OAM. */
        const uint32_t scroll_x = frame * 2U;
        const uint32_t ball_x = BALL_START_X + frame;
        CHECK_OK(mojo8_video_set_bg_scroll(ctx, scroll_x, 0U));
        move_ball(ctx, ball_x);
        update_sound(ctx, &pulse, frame);

        CHECK_OK(mojo8_video_render(ctx, s_frame, WIDTH));
        check_picture(scroll_x, ball_x); /* A real host converts s_frame to RGB and shows it. */

        /* Carry the remainder over, so that sound and picture never drift apart. */
        pcm_remainder += SAMPLE_RATE * FPS_DEN;
        const uint32_t pcm_frames = pcm_remainder / FPS_NUM;
        pcm_remainder %= FPS_NUM;
        CHECK(pcm_frames <= MAX_PCM_FRAMES);

        CHECK_OK(mojo8_audio_render(ctx, s_pcm, pcm_frames));
        pcm_total += pcm_frames; /* A real host queues s_pcm on its audio device. */
        for (uint32_t i = 0U; i < pcm_frames; ++i) {
            audible = audible || s_pcm[i] != 0;
        }

        if (frame % NOTE_FRAMES == SLIDE_FRAME) {
            /* The pitch changed, but the envelope kept fading instead of starting over. */
            mojo8_pulse_status_t status;
            CHECK_OK(mojo8_audio_get_pulse_status(ctx, 0U, &status));
            CHECK(status.timer_period == pulse.timer_period);
            CHECK(status.audible && status.envelope_decay < 15U);
        }
    }

    CHECK(audible);
    CHECK(mojo8_get_frame_count(ctx) == FRAME_COUNT);
    /* 120 frames at 59.94 fps are 88288.2 PCM frames. Always rendering 735 would lose 88. */
    CHECK(pcm_total == 88288U);

    printf("MOJO-8 %s: %u video frames, %u PCM frames\n", mojo8_version_string(),
           (unsigned)FRAME_COUNT, (unsigned)pcm_total);
    mojo8_destroy(ctx);
    return EXIT_SUCCESS;
}
