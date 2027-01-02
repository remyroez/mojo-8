#include <mojo8/mojo8.h>

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(MOJO8_VERSION_MAJOR == MOJO8_CMAKE_VERSION_MAJOR, "CMake major version mismatch");
_Static_assert(MOJO8_VERSION_MINOR == MOJO8_CMAKE_VERSION_MINOR, "CMake minor version mismatch");
_Static_assert(MOJO8_VERSION_PATCH == MOJO8_CMAKE_VERSION_PATCH, "CMake patch version mismatch");

/* Keep these expectations independent of the library implementation. */
#define CHECK_VALUE(name, value) _Static_assert((name) == (value), #name " changed")

CHECK_VALUE(MOJO8_VERSION_MAJOR, 0);
CHECK_VALUE(MOJO8_VERSION_MINOR, 1);
CHECK_VALUE(MOJO8_VERSION_PATCH, 1);
CHECK_VALUE(MOJO8_MAX_PALETTE_SIZE, 256U);
CHECK_VALUE(MOJO8_MAX_NAMETABLES, 4U);
CHECK_VALUE(MOJO8_SPRITE_HIDDEN_Y, 65535U);
CHECK_VALUE(MOJO8_SPRITE_FLAG_BEHIND_BG, 1U);
CHECK_VALUE(MOJO8_SPRITE_FLAG_FLIP_H, 2U);
CHECK_VALUE(MOJO8_SPRITE_FLAG_FLIP_V, 4U);
CHECK_VALUE(MOJO8_AUDIO_MIN_SAMPLE_RATE, 8000U);
CHECK_VALUE(MOJO8_AUDIO_MAX_SAMPLE_RATE, 192000U);
CHECK_VALUE(MOJO8_AUDIO_MAX_CLOCK_HZ, 50000000U);
CHECK_VALUE(MOJO8_AUDIO_MAX_TIMER_11BIT, 2047U);
CHECK_VALUE(MOJO8_AUDIO_MAX_DMC_LEVEL, 127U);

CHECK_VALUE(MOJO8_OK, 0);
CHECK_VALUE(MOJO8_ERR_INVALID_ARG, -1);
CHECK_VALUE(MOJO8_ERR_INVALID_CONFIG, -2);
CHECK_VALUE(MOJO8_ERR_OUT_OF_MEMORY, -3);
CHECK_VALUE(MOJO8_ERR_BUFFER_TOO_SMALL, -4);
CHECK_VALUE(MOJO8_ERR_OUT_OF_RANGE, -5);
CHECK_VALUE(MOJO8_ERR_INVALID_STATE, -6);
CHECK_VALUE(MOJO8_ERR_UNSUPPORTED_VERSION, -7);
CHECK_VALUE(MOJO8_ERR_CONFIG_MISMATCH, -8);

CHECK_VALUE(MOJO8_MIRROR_HORIZONTAL, 0);
CHECK_VALUE(MOJO8_MIRROR_VERTICAL, 1);
CHECK_VALUE(MOJO8_MIRROR_SINGLE, 2);
CHECK_VALUE(MOJO8_MIRROR_FOUR_SCREEN, 3);

CHECK_VALUE(MOJO8_SPRITE_MODE_8X8, 0);
CHECK_VALUE(MOJO8_SPRITE_MODE_8X16, 1);

CHECK_VALUE(MOJO8_AUDIO_MIXER_NES_NONLINEAR, 0);
CHECK_VALUE(MOJO8_AUDIO_MIXER_LINEAR, 1);

CHECK_VALUE(MOJO8_AUDIO_FRAME_SEQ_OFF, 0);
CHECK_VALUE(MOJO8_AUDIO_FRAME_SEQ_4_STEP, 1);
CHECK_VALUE(MOJO8_AUDIO_FRAME_SEQ_5_STEP, 2);

CHECK_VALUE(MOJO8_PAN_CENTER, 0);
CHECK_VALUE(MOJO8_PAN_LEFT, 1);
CHECK_VALUE(MOJO8_PAN_RIGHT, 2);
CHECK_VALUE(MOJO8_PAN_OFF, 3);

CHECK_VALUE(MOJO8_DUTY_12_5, 0);
CHECK_VALUE(MOJO8_DUTY_25, 1);
CHECK_VALUE(MOJO8_DUTY_50, 2);
CHECK_VALUE(MOJO8_DUTY_75, 3);

CHECK_VALUE(MOJO8_NOISE_LONG, 0);
CHECK_VALUE(MOJO8_NOISE_SHORT, 1);

#define CHECK_OFFSET(type, field, offset)                                                          \
    _Static_assert(offsetof(type, field) == (offset), #type "." #field " offset changed")

CHECK_VALUE(sizeof(bool), 1);

CHECK_VALUE(sizeof(mojo8_sprite_t), 8);
CHECK_OFFSET(mojo8_sprite_t, x, 0);
CHECK_OFFSET(mojo8_sprite_t, y, 2);
CHECK_OFFSET(mojo8_sprite_t, tile_index, 4);
CHECK_OFFSET(mojo8_sprite_t, palette, 6);
CHECK_OFFSET(mojo8_sprite_t, flags, 7);

CHECK_VALUE(sizeof(mojo8_video_mask_t), 4);
CHECK_OFFSET(mojo8_video_mask_t, show_bg, 0);
CHECK_OFFSET(mojo8_video_mask_t, show_sprites, 1);
CHECK_OFFSET(mojo8_video_mask_t, clip_bg_left, 2);
CHECK_OFFSET(mojo8_video_mask_t, clip_sprites_left, 3);

CHECK_VALUE(sizeof(mojo8_video_status_t), 2);
CHECK_OFFSET(mojo8_video_status_t, sprite_0_hit, 0);
CHECK_OFFSET(mojo8_video_status_t, sprite_overflow, 1);

CHECK_VALUE(sizeof(mojo8_audio_envelope_t), 4);
CHECK_OFFSET(mojo8_audio_envelope_t, constant_volume, 0);
CHECK_OFFSET(mojo8_audio_envelope_t, loop, 1);
CHECK_OFFSET(mojo8_audio_envelope_t, volume_or_period, 2);
CHECK_OFFSET(mojo8_audio_envelope_t, restart, 3);

CHECK_VALUE(sizeof(mojo8_audio_sweep_t), 6);
CHECK_OFFSET(mojo8_audio_sweep_t, enabled, 0);
CHECK_OFFSET(mojo8_audio_sweep_t, period, 1);
CHECK_OFFSET(mojo8_audio_sweep_t, negate, 2);
CHECK_OFFSET(mojo8_audio_sweep_t, shift, 3);
CHECK_OFFSET(mojo8_audio_sweep_t, ones_complement, 4);
CHECK_OFFSET(mojo8_audio_sweep_t, reload, 5);

/* Pointer, size_t and enum alignment can vary with the target ABI. */
#define CHECK_ORDER(type, first, second)                                                           \
    _Static_assert(offsetof(type, first) < offsetof(type, second),                                 \
                   #type "." #first " must precede " #second)

_Static_assert(sizeof(mojo8_allocator_t) > 0, "mojo8_allocator_t is empty");
CHECK_ORDER(mojo8_allocator_t, alloc, free);
CHECK_ORDER(mojo8_allocator_t, free, user_data);

_Static_assert(sizeof(mojo8_config_t) > 0, "mojo8_config_t is empty");
CHECK_ORDER(mojo8_config_t, video, audio);
CHECK_ORDER(mojo8_config_t, audio, allocator);

_Static_assert(sizeof(mojo8_video_config_t) > 0, "mojo8_video_config_t is empty");
CHECK_ORDER(mojo8_video_config_t, width, height);
CHECK_ORDER(mojo8_video_config_t, height, tile_width);
CHECK_ORDER(mojo8_video_config_t, tile_width, tile_height);
CHECK_ORDER(mojo8_video_config_t, tile_height, attribute_cell_width);
CHECK_ORDER(mojo8_video_config_t, attribute_cell_width, attribute_cell_height);
CHECK_ORDER(mojo8_video_config_t, attribute_cell_height, palette_size);
CHECK_ORDER(mojo8_video_config_t, palette_size, bg_palette_count);
CHECK_ORDER(mojo8_video_config_t, bg_palette_count, obj_palette_count);
CHECK_ORDER(mojo8_video_config_t, obj_palette_count, colors_per_palette);
CHECK_ORDER(mojo8_video_config_t, colors_per_palette, pattern_table_count);
CHECK_ORDER(mojo8_video_config_t, pattern_table_count, tiles_per_pattern_table);
CHECK_ORDER(mojo8_video_config_t, tiles_per_pattern_table, nametable_count);
CHECK_ORDER(mojo8_video_config_t, nametable_count, max_sprites);
CHECK_ORDER(mojo8_video_config_t, max_sprites, max_sprites_per_scanline);
CHECK_ORDER(mojo8_video_config_t, max_sprites_per_scanline, on_scanline);
CHECK_ORDER(mojo8_video_config_t, on_scanline, on_sprite0_hit);
CHECK_ORDER(mojo8_video_config_t, on_sprite0_hit, callback_user_data);

_Static_assert(sizeof(mojo8_audio_config_t) > 0, "mojo8_audio_config_t is empty");
CHECK_ORDER(mojo8_audio_config_t, sample_rate, clock_hz);
CHECK_ORDER(mojo8_audio_config_t, clock_hz, output_channels);
CHECK_ORDER(mojo8_audio_config_t, output_channels, pulse_channels);
CHECK_ORDER(mojo8_audio_config_t, pulse_channels, triangle_channels);
CHECK_ORDER(mojo8_audio_config_t, triangle_channels, noise_channels);
CHECK_ORDER(mojo8_audio_config_t, noise_channels, dmc_channels);
CHECK_ORDER(mojo8_audio_config_t, dmc_channels, dmc_memory_bytes);
CHECK_ORDER(mojo8_audio_config_t, dmc_memory_bytes, mixer);
CHECK_ORDER(mojo8_audio_config_t, mixer, frame_seq_mode);
CHECK_ORDER(mojo8_audio_config_t, frame_seq_mode, enable_filter);
CHECK_ORDER(mojo8_audio_config_t, enable_filter, on_dmc_finish);
CHECK_ORDER(mojo8_audio_config_t, on_dmc_finish, callback_user_data);

_Static_assert(sizeof(mojo8_pulse_params_t) > 0, "mojo8_pulse_params_t is empty");
CHECK_ORDER(mojo8_pulse_params_t, enabled, timer_period);
CHECK_ORDER(mojo8_pulse_params_t, timer_period, duty);
CHECK_ORDER(mojo8_pulse_params_t, duty, pan);
CHECK_ORDER(mojo8_pulse_params_t, pan, envelope);
CHECK_ORDER(mojo8_pulse_params_t, envelope, sweep);
CHECK_ORDER(mojo8_pulse_params_t, sweep, length_enabled);
CHECK_ORDER(mojo8_pulse_params_t, length_enabled, length_counter);
CHECK_ORDER(mojo8_pulse_params_t, length_counter, reload_length);
CHECK_ORDER(mojo8_pulse_params_t, reload_length, reset_phase);

_Static_assert(sizeof(mojo8_triangle_params_t) > 0, "mojo8_triangle_params_t is empty");
CHECK_ORDER(mojo8_triangle_params_t, enabled, timer_period);
CHECK_ORDER(mojo8_triangle_params_t, timer_period, pan);
CHECK_ORDER(mojo8_triangle_params_t, pan, linear_enabled);
CHECK_ORDER(mojo8_triangle_params_t, linear_enabled, control_flag);
CHECK_ORDER(mojo8_triangle_params_t, control_flag, linear_reload);
CHECK_ORDER(mojo8_triangle_params_t, linear_reload, reload_linear);
CHECK_ORDER(mojo8_triangle_params_t, reload_linear, length_enabled);
CHECK_ORDER(mojo8_triangle_params_t, length_enabled, length_counter);
CHECK_ORDER(mojo8_triangle_params_t, length_counter, reload_length);

_Static_assert(sizeof(mojo8_noise_params_t) > 0, "mojo8_noise_params_t is empty");
CHECK_ORDER(mojo8_noise_params_t, enabled, timer_period);
CHECK_ORDER(mojo8_noise_params_t, timer_period, mode);
CHECK_ORDER(mojo8_noise_params_t, mode, pan);
CHECK_ORDER(mojo8_noise_params_t, pan, envelope);
CHECK_ORDER(mojo8_noise_params_t, envelope, length_enabled);
CHECK_ORDER(mojo8_noise_params_t, length_enabled, length_counter);
CHECK_ORDER(mojo8_noise_params_t, length_counter, reload_length);

_Static_assert(sizeof(mojo8_dmc_play_t) > 0, "mojo8_dmc_play_t is empty");
CHECK_ORDER(mojo8_dmc_play_t, timer_period, sample_offset);
CHECK_ORDER(mojo8_dmc_play_t, sample_offset, sample_length);
CHECK_ORDER(mojo8_dmc_play_t, sample_length, loop);
CHECK_ORDER(mojo8_dmc_play_t, loop, irq_enabled);
CHECK_ORDER(mojo8_dmc_play_t, irq_enabled, pan);

_Static_assert(sizeof(mojo8_video_registers_t) > 0, "mojo8_video_registers_t is empty");
CHECK_ORDER(mojo8_video_registers_t, bg_scroll_x, bg_scroll_y);
CHECK_ORDER(mojo8_video_registers_t, bg_scroll_y, sprite_offset_x);
CHECK_ORDER(mojo8_video_registers_t, sprite_offset_x, sprite_offset_y);
CHECK_ORDER(mojo8_video_registers_t, sprite_offset_y, mirroring);
CHECK_ORDER(mojo8_video_registers_t, mirroring, sprite_mode);
CHECK_ORDER(mojo8_video_registers_t, sprite_mode, backdrop_color);
CHECK_ORDER(mojo8_video_registers_t, backdrop_color, bg_pattern_table);
CHECK_ORDER(mojo8_video_registers_t, bg_pattern_table, obj_pattern_table);

_Static_assert(sizeof(mojo8_pulse_status_t) > 0, "mojo8_pulse_status_t is empty");
CHECK_ORDER(mojo8_pulse_status_t, enabled, audible);
CHECK_ORDER(mojo8_pulse_status_t, audible, period_muted);
CHECK_ORDER(mojo8_pulse_status_t, period_muted, timer_period);
CHECK_ORDER(mojo8_pulse_status_t, timer_period, duty);
CHECK_ORDER(mojo8_pulse_status_t, duty, pan);
CHECK_ORDER(mojo8_pulse_status_t, pan, volume);
CHECK_ORDER(mojo8_pulse_status_t, volume, envelope_decay);
CHECK_ORDER(mojo8_pulse_status_t, envelope_decay, length_remaining);
CHECK_ORDER(mojo8_pulse_status_t, length_remaining, current_level);

_Static_assert(sizeof(mojo8_triangle_status_t) > 0, "mojo8_triangle_status_t is empty");
CHECK_ORDER(mojo8_triangle_status_t, enabled, running);
CHECK_ORDER(mojo8_triangle_status_t, running, timer_period);
CHECK_ORDER(mojo8_triangle_status_t, timer_period, pan);
CHECK_ORDER(mojo8_triangle_status_t, pan, length_remaining);
CHECK_ORDER(mojo8_triangle_status_t, length_remaining, linear_remaining);
CHECK_ORDER(mojo8_triangle_status_t, linear_remaining, current_level);

_Static_assert(sizeof(mojo8_noise_status_t) > 0, "mojo8_noise_status_t is empty");
CHECK_ORDER(mojo8_noise_status_t, enabled, audible);
CHECK_ORDER(mojo8_noise_status_t, audible, timer_period);
CHECK_ORDER(mojo8_noise_status_t, timer_period, mode);
CHECK_ORDER(mojo8_noise_status_t, mode, pan);
CHECK_ORDER(mojo8_noise_status_t, pan, volume);
CHECK_ORDER(mojo8_noise_status_t, volume, envelope_decay);
CHECK_ORDER(mojo8_noise_status_t, envelope_decay, length_remaining);
CHECK_ORDER(mojo8_noise_status_t, length_remaining, current_level);

_Static_assert(sizeof(mojo8_dmc_status_t) > 0, "mojo8_dmc_status_t is empty");
CHECK_ORDER(mojo8_dmc_status_t, active, loop);
CHECK_ORDER(mojo8_dmc_status_t, loop, irq_enabled);
CHECK_ORDER(mojo8_dmc_status_t, irq_enabled, timer_period);
CHECK_ORDER(mojo8_dmc_status_t, timer_period, pan);
CHECK_ORDER(mojo8_dmc_status_t, pan, level);
CHECK_ORDER(mojo8_dmc_status_t, level, sample_offset);
CHECK_ORDER(mojo8_dmc_status_t, sample_offset, sample_length);
CHECK_ORDER(mojo8_dmc_status_t, sample_length, bytes_remaining);

/* Expand each signature into a typed pointer and a separate presence check.
 * Automatic storage works with dllimport. Volatile keeps the link references
 * and runtime reads even when the optimizer knows each address is non-null. */
#define CORE_FUNCTIONS(X)                                                                          \
    X(mojo8_version_string, const char*, (void))                                                   \
    X(mojo8_config_validate, mojo8_status_t, (const mojo8_config_t*))                              \
    X(mojo8_create, mojo8_status_t, (const mojo8_config_t*, mojo8_context_t**))                    \
    X(mojo8_destroy, void, (mojo8_context_t*))                                                     \
    X(mojo8_reset, mojo8_status_t, (mojo8_context_t*))                                             \
    X(mojo8_step_frame, mojo8_status_t, (mojo8_context_t*))                                        \
    X(mojo8_get_config, const mojo8_config_t*, (const mojo8_context_t*))                           \
    X(mojo8_get_frame_count, uint64_t, (const mojo8_context_t*))                                   \
    X(mojo8_state_size, size_t, (const mojo8_context_t*))                                          \
    X(mojo8_state_save, mojo8_status_t, (const mojo8_context_t*, void*, size_t, size_t*))          \
    X(mojo8_state_load, mojo8_status_t, (mojo8_context_t*, const void*, size_t))

#define VIDEO_FUNCTIONS(X)                                                                         \
    X(mojo8_video_is_enabled, bool, (const mojo8_context_t*))                                      \
    X(mojo8_video_get_size, mojo8_status_t, (const mojo8_context_t*, uint16_t*, uint16_t*))        \
    X(mojo8_video_get_nametable_size, mojo8_status_t,                                              \
      (const mojo8_context_t*, uint16_t*, uint16_t*, uint16_t*, uint16_t*))                        \
    X(mojo8_video_set_pattern_tile, mojo8_status_t,                                                \
      (mojo8_context_t*, uint8_t, uint16_t, const uint8_t*, size_t))                               \
    X(mojo8_video_write_pattern_tiles, mojo8_status_t,                                             \
      (mojo8_context_t*, uint8_t, uint16_t, const uint8_t*, size_t))                               \
    X(mojo8_video_set_backdrop_color, mojo8_status_t, (mojo8_context_t*, uint8_t))                 \
    X(mojo8_video_set_bg_palette, mojo8_status_t,                                                  \
      (mojo8_context_t*, uint8_t, const uint8_t*, uint8_t))                                        \
    X(mojo8_video_set_obj_palette, mojo8_status_t,                                                 \
      (mojo8_context_t*, uint8_t, const uint8_t*, uint8_t))                                        \
    X(mojo8_video_set_bg_pattern_table, mojo8_status_t, (mojo8_context_t*, uint8_t))               \
    X(mojo8_video_set_mirroring, mojo8_status_t, (mojo8_context_t*, mojo8_mirroring_t))            \
    X(mojo8_video_set_bg_scroll, mojo8_status_t, (mojo8_context_t*, uint32_t, uint32_t))           \
    X(mojo8_video_set_nametable_tile, mojo8_status_t,                                              \
      (mojo8_context_t*, uint8_t, uint16_t, uint16_t, uint16_t))                                   \
    X(mojo8_video_set_nametable_block, mojo8_status_t,                                             \
      (mojo8_context_t*, uint8_t, uint16_t, uint16_t, uint8_t))                                    \
    X(mojo8_video_write_nametable_tiles, mojo8_status_t,                                           \
      (mojo8_context_t*, uint8_t, const uint16_t*, size_t))                                        \
    X(mojo8_video_write_nametable_blocks, mojo8_status_t,                                          \
      (mojo8_context_t*, uint8_t, const uint8_t*, size_t))                                         \
    X(mojo8_video_set_obj_pattern_table, mojo8_status_t, (mojo8_context_t*, uint8_t))              \
    X(mojo8_video_set_sprite_mode, mojo8_status_t, (mojo8_context_t*, mojo8_sprite_mode_t))        \
    X(mojo8_video_set_sprite_offset, mojo8_status_t, (mojo8_context_t*, int32_t, int32_t))         \
    X(mojo8_video_set_sprite, mojo8_status_t, (mojo8_context_t*, uint16_t, const mojo8_sprite_t*)) \
    X(mojo8_video_clear_sprites, mojo8_status_t, (mojo8_context_t*))                               \
    X(mojo8_video_set_mask, mojo8_status_t, (mojo8_context_t*, const mojo8_video_mask_t*))         \
    X(mojo8_video_get_mask, mojo8_status_t, (const mojo8_context_t*, mojo8_video_mask_t*))         \
    X(mojo8_video_get_status, mojo8_status_t, (const mojo8_context_t*, mojo8_video_status_t*))     \
    X(mojo8_video_get_registers, mojo8_status_t,                                                   \
      (const mojo8_context_t*, mojo8_video_registers_t*))                                          \
    X(mojo8_video_get_pattern_tile, mojo8_status_t,                                                \
      (const mojo8_context_t*, uint8_t, uint16_t, uint8_t*, size_t))                               \
    X(mojo8_video_get_bg_palette, mojo8_status_t,                                                  \
      (const mojo8_context_t*, uint8_t, uint8_t*, uint8_t))                                        \
    X(mojo8_video_get_obj_palette, mojo8_status_t,                                                 \
      (const mojo8_context_t*, uint8_t, uint8_t*, uint8_t))                                        \
    X(mojo8_video_get_nametable_tile, mojo8_status_t,                                              \
      (const mojo8_context_t*, uint8_t, uint16_t, uint16_t, uint16_t*))                            \
    X(mojo8_video_get_nametable_block, mojo8_status_t,                                             \
      (const mojo8_context_t*, uint8_t, uint16_t, uint16_t, uint8_t*))                             \
    X(mojo8_video_read_nametable_tiles, mojo8_status_t,                                            \
      (const mojo8_context_t*, uint8_t, uint16_t*, size_t))                                        \
    X(mojo8_video_read_nametable_blocks, mojo8_status_t,                                           \
      (const mojo8_context_t*, uint8_t, uint8_t*, size_t))                                         \
    X(mojo8_video_get_sprite, mojo8_status_t,                                                      \
      (const mojo8_context_t*, uint16_t, mojo8_sprite_t*))                                         \
    X(mojo8_video_render, mojo8_status_t, (mojo8_context_t*, uint8_t*, size_t))

#define AUDIO_FUNCTIONS(X)                                                                         \
    X(mojo8_audio_mhz_to_pulse_period, uint16_t, (uint32_t, uint32_t))                             \
    X(mojo8_audio_mhz_to_triangle_period, uint16_t, (uint32_t, uint32_t))                          \
    X(mojo8_audio_hz_to_noise_period, uint16_t, (uint32_t, uint32_t))                              \
    X(mojo8_audio_hz_to_dmc_period, uint16_t, (uint32_t, uint32_t))                                \
    X(mojo8_audio_set_pulse, mojo8_status_t,                                                       \
      (mojo8_context_t*, uint8_t, const mojo8_pulse_params_t*))                                    \
    X(mojo8_audio_set_triangle, mojo8_status_t,                                                    \
      (mojo8_context_t*, uint8_t, const mojo8_triangle_params_t*))                                 \
    X(mojo8_audio_set_noise, mojo8_status_t,                                                       \
      (mojo8_context_t*, uint8_t, const mojo8_noise_params_t*))                                    \
    X(mojo8_audio_dmc_write_memory, mojo8_status_t,                                                \
      (mojo8_context_t*, size_t, const uint8_t*, size_t))                                          \
    X(mojo8_audio_dmc_set_level, mojo8_status_t, (mojo8_context_t*, uint8_t, uint8_t))             \
    X(mojo8_audio_dmc_set_pan, mojo8_status_t, (mojo8_context_t*, uint8_t, mojo8_audio_pan_t))     \
    X(mojo8_audio_dmc_start, mojo8_status_t, (mojo8_context_t*, uint8_t, const mojo8_dmc_play_t*)) \
    X(mojo8_audio_dmc_stop, mojo8_status_t, (mojo8_context_t*, uint8_t))                           \
    X(mojo8_audio_dmc_is_active, bool, (const mojo8_context_t*, uint8_t))                          \
    X(mojo8_audio_get_pulse_status, mojo8_status_t,                                                \
      (const mojo8_context_t*, uint8_t, mojo8_pulse_status_t*))                                    \
    X(mojo8_audio_get_triangle_status, mojo8_status_t,                                             \
      (const mojo8_context_t*, uint8_t, mojo8_triangle_status_t*))                                 \
    X(mojo8_audio_get_noise_status, mojo8_status_t,                                                \
      (const mojo8_context_t*, uint8_t, mojo8_noise_status_t*))                                    \
    X(mojo8_audio_get_dmc_status, mojo8_status_t,                                                  \
      (const mojo8_context_t*, uint8_t, mojo8_dmc_status_t*))                                      \
    X(mojo8_audio_set_muted, mojo8_status_t, (mojo8_context_t*, bool))                             \
    X(mojo8_audio_is_muted, bool, (const mojo8_context_t*))                                        \
    X(mojo8_audio_render, mojo8_status_t, (mojo8_context_t*, int16_t*, size_t))

#define DECLARE_POINTER(name, result, args)                                                        \
    typedef result (*name##_fn) args;                                                              \
    name##_fn volatile name##_ptr = &name;
#define CHECK_POINTER(name, result, args) {#name, name##_ptr != NULL},

#define STRINGIFY_IMPL(value) #value
#define STRINGIFY(value) STRINGIFY_IMPL(value)

int main(void) {
    CORE_FUNCTIONS(DECLARE_POINTER)
    VIDEO_FUNCTIONS(DECLARE_POINTER)
    AUDIO_FUNCTIONS(DECLARE_POINTER)

    const struct {
        const char* name;
        bool present;
    } table[] = {
        CORE_FUNCTIONS(CHECK_POINTER)
        VIDEO_FUNCTIONS(CHECK_POINTER)
        AUDIO_FUNCTIONS(CHECK_POINTER)
    };
    _Static_assert(sizeof(table) / sizeof(table[0]) == 64, "public function count changed");
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); ++i) {
        if (!table[i].present) {
            fprintf(stderr, "%s is NULL\n", table[i].name);
            return EXIT_FAILURE;
        }
    }

    const char expected[] = STRINGIFY(MOJO8_VERSION_MAJOR) "."
                            STRINGIFY(MOJO8_VERSION_MINOR) "."
                            STRINGIFY(MOJO8_VERSION_PATCH);
    const char* version = mojo8_version_string();
    if (version == NULL || strcmp(version, expected) != 0) {
        fprintf(stderr, "Expected version %s, got %s\n", expected, version ? version : "NULL");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
