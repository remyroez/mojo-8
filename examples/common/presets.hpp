#pragma once

/*
 * Sample hardware presets shared by the example hosts (SDL3 and libretro).
 *
 * MOJO-8 itself ships no presets and no colors: a host picks its own constraints through
 * `mojo8_config_t` and owns the master palette that maps palette indices to RGB.
 */

#include "mojo8/mojo8.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace sandbox {

/* Host palette LUT (0x00RRGGBB). Sized so that any uint8_t index is in bounds. */
using MasterPalette = std::array<uint32_t, MOJO8_MAX_PALETTE_SIZE>;

enum class PresetId {
    Console8,
    Handheld8,
    Master8,
};

struct SandboxPreset {
    const char* name = "";
    mojo8_config_t config{};
    /* Registers the host applies right after mojo8_create(). */
    int32_t sprite_offset_x = 0;
    int32_t sprite_offset_y = 0;
    mojo8_mirroring_t mirroring = MOJO8_MIRROR_SINGLE;
    uint32_t target_fps_num = 60U;
    uint32_t target_fps_den = 1U;
    MasterPalette master_palette{};
    size_t palette_size = 0U; /* Number of valid entries in `master_palette`. */
};

/* 2C02-inspired 64-color palette. */
inline constexpr MasterPalette k_console8_palette = {
    0x626262U, 0x001FB2U, 0x2404C8U, 0x5200B2U, 0x730076U, 0x800024U, 0x730B00U, 0x522800U,
    0x244400U, 0x005700U, 0x005C00U, 0x005324U, 0x003C76U, 0x000000U, 0x000000U, 0x000000U,
    0xABABABU, 0x0D57FFU, 0x4B30FFU, 0x8A13FFU, 0xBC08D6U, 0xD21269U, 0xC72E00U, 0x9D5400U,
    0x607B00U, 0x209800U, 0x00A300U, 0x009942U, 0x007DB4U, 0x000000U, 0x000000U, 0x000000U,
    0xFFFFFFU, 0x53AEFFU, 0x9085FFU, 0xD365FFU, 0xFF57FFU, 0xFF5DCFU, 0xFF7757U, 0xFA9E00U,
    0xBDC700U, 0x7AE700U, 0x43F611U, 0x26EF7EU, 0x2CD5F6U, 0x4E4E4EU, 0x000000U, 0x000000U,
    0xFFFFFFU, 0xB6E1FFU, 0xCED1FFU, 0xE9C3FFU, 0xFFBCFFU, 0xFFBDF4U, 0xFFC6C3U, 0xFFD59AU,
    0xE9E681U, 0xCEF481U, 0xB6FB9AU, 0xA9FAC3U, 0xA9F0F4U, 0xB8B8B8U, 0x000000U, 0x000000U
};

/* DMG-inspired 4-shade olive-green palette (darkest to lightest). */
inline constexpr MasterPalette k_handheld8_palette = {
    0x0F380FU, 0x306230U, 0x8BAC0FU, 0x9BBC0FU
};

/* 64-color RGB222 palette (index bits: BBGGRR). */
constexpr MasterPalette make_rgb222_palette() {
    MasterPalette palette{};
    for (uint32_t i = 0; i < 64U; ++i) {
        const uint32_t r = (i & 0x3U) * 85U;
        const uint32_t g = ((i >> 2U) & 0x3U) * 85U;
        const uint32_t b = ((i >> 4U) & 0x3U) * 85U;
        palette[i] = (r << 16U) | (g << 8U) | b;
    }
    return palette;
}

inline constexpr MasterPalette k_master8_palette = make_rgb222_palette();

inline SandboxPreset make_console8() {
    return SandboxPreset{
        .name = "Console-8",
        .config = {
            .video = {
                .width = 256U,
                .height = 240U,
                .tile_width = 8U,
                .tile_height = 8U,
                .attribute_cell_width = 16U,
                .attribute_cell_height = 16U,
                .palette_size = 64U,
                .bg_palette_count = 4U,
                .obj_palette_count = 4U,
                .colors_per_palette = 4U,
                .pattern_table_count = 2U,
                .tiles_per_pattern_table = 256U,
                .nametable_count = 2U,
                .max_sprites = 64U,
                .max_sprites_per_scanline = 8U,
                .on_scanline = nullptr,
                .on_sprite0_hit = nullptr,
                .callback_user_data = nullptr,
            },
            .audio = {
                .sample_rate = 44100U,
                .clock_hz = 1789773U,
                .output_channels = 2U,
                .pulse_channels = 2U,
                .triangle_channels = 1U,
                .noise_channels = 1U,
                .dmc_channels = 1U,
                .dmc_memory_bytes = 4096U,
                .mixer = MOJO8_AUDIO_MIXER_NES_NONLINEAR,
                .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_4_STEP,
                .enable_filter = true,
                .on_dmc_finish = nullptr,
                .callback_user_data = nullptr,
            },
            .allocator = {.alloc = nullptr, .free = nullptr, .user_data = nullptr},
        },
        .sprite_offset_x = 0,
        .sprite_offset_y = 1,
        .mirroring = MOJO8_MIRROR_VERTICAL,
        .target_fps_num = 60U,
        .target_fps_den = 1U,
        .master_palette = k_console8_palette,
        .palette_size = 64U,
    };
}

inline SandboxPreset make_handheld8() {
    return SandboxPreset{
        .name = "Handheld-8",
        .config = {
            .video = {
                .width = 160U,
                .height = 144U,
                .tile_width = 8U,
                .tile_height = 8U,
                .attribute_cell_width = 8U,
                .attribute_cell_height = 8U,
                .palette_size = 4U,
                .bg_palette_count = 1U,
                .obj_palette_count = 2U,
                .colors_per_palette = 4U,
                .pattern_table_count = 1U,
                .tiles_per_pattern_table = 256U,
                .nametable_count = 1U,
                .max_sprites = 40U,
                .max_sprites_per_scanline = 10U,
                .on_scanline = nullptr,
                .on_sprite0_hit = nullptr,
                .callback_user_data = nullptr,
            },
            .audio = {
                .sample_rate = 44100U,
                .clock_hz = 4194304U,
                .output_channels = 2U,
                .pulse_channels = 2U,
                .triangle_channels = 0U,
                .noise_channels = 1U,
                .dmc_channels = 0U,
                .dmc_memory_bytes = 0U,
                .mixer = MOJO8_AUDIO_MIXER_LINEAR,
                .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_4_STEP,
                .enable_filter = true,
                .on_dmc_finish = nullptr,
                .callback_user_data = nullptr,
            },
            .allocator = {.alloc = nullptr, .free = nullptr, .user_data = nullptr},
        },
        .sprite_offset_x = -8,
        .sprite_offset_y = -16,
        .mirroring = MOJO8_MIRROR_SINGLE,
        .target_fps_num = 60U,
        .target_fps_den = 1U,
        .master_palette = k_handheld8_palette,
        .palette_size = 4U,
    };
}

inline SandboxPreset make_master8() {
    return SandboxPreset{
        .name = "Master-8",
        .config = {
            .video = {
                .width = 256U,
                .height = 192U,
                .tile_width = 8U,
                .tile_height = 8U,
                .attribute_cell_width = 8U,
                .attribute_cell_height = 8U,
                .palette_size = 64U,
                .bg_palette_count = 1U,
                .obj_palette_count = 1U,
                .colors_per_palette = 16U,
                .pattern_table_count = 1U,
                .tiles_per_pattern_table = 512U,
                .nametable_count = 1U,
                .max_sprites = 64U,
                .max_sprites_per_scanline = 8U,
                .on_scanline = nullptr,
                .on_sprite0_hit = nullptr,
                .callback_user_data = nullptr,
            },
            .audio = {
                .sample_rate = 44100U,
                .clock_hz = 3579545U,
                .output_channels = 2U,
                .pulse_channels = 3U,
                .triangle_channels = 0U,
                .noise_channels = 1U,
                .dmc_channels = 0U,
                .dmc_memory_bytes = 0U,
                .mixer = MOJO8_AUDIO_MIXER_LINEAR,
                .frame_seq_mode = MOJO8_AUDIO_FRAME_SEQ_OFF,
                .enable_filter = true,
                .on_dmc_finish = nullptr,
                .callback_user_data = nullptr,
            },
            .allocator = {.alloc = nullptr, .free = nullptr, .user_data = nullptr},
        },
        .sprite_offset_x = 0,
        .sprite_offset_y = 1,
        .mirroring = MOJO8_MIRROR_SINGLE,
        .target_fps_num = 60U,
        .target_fps_den = 1U,
        .master_palette = k_master8_palette,
        .palette_size = 64U,
    };
}

inline SandboxPreset make_preset(PresetId id) {
    switch (id) {
    case PresetId::Handheld8:
        return make_handheld8();
    case PresetId::Master8:
        return make_master8();
    case PresetId::Console8:
        break;
    }
    return make_console8();
}

}  // namespace sandbox
