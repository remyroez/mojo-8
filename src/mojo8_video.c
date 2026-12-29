#include "mojo8_internal.h"

#include <string.h>

/* Classic NES 2C02-inspired 64-color master palette (0x00RRGGBB). */
static const uint32_t k_nes_2c02_palette[64] = {
    0x626262U, 0x001FB2U, 0x2404C8U, 0x5200B2U, 0x730076U, 0x800024U, 0x730B00U, 0x522800U,
    0x244400U, 0x005700U, 0x005C00U, 0x005324U, 0x003C76U, 0x000000U, 0x000000U, 0x000000U,
    0xABABABU, 0x0D57FFU, 0x4B30FFU, 0x8A13FFU, 0xBC08D6U, 0xD21269U, 0xC72E00U, 0x9D5400U,
    0x607B00U, 0x209800U, 0x00A300U, 0x009942U, 0x007DB4U, 0x000000U, 0x000000U, 0x000000U,
    0xFFFFFFU, 0x53AEFFU, 0x9085FFU, 0xD365FFU, 0xFF57FFU, 0xFF5DCFU, 0xFF7757U, 0xFA9E00U,
    0xBDC700U, 0x7AE700U, 0x43F611U, 0x26EF7EU, 0x2CD5F6U, 0x4E4E4EU, 0x000000U, 0x000000U,
    0xFFFFFFU, 0xB6E1FFU, 0xCED1FFU, 0xE9C3FFU, 0xFFBCFFU, 0xFFBDF4U, 0xFFC6C3U, 0xFFD59AU,
    0xE9E681U, 0xCEF481U, 0xB6FB9AU, 0xA9FAC3U, 0xA9F0F4U, 0xB8B8B8U, 0x000000U, 0x000000U
};

/* Classic 4-shade olive-green handheld palette (darkest to lightest). */
static const uint32_t k_dmg_4_palette[4] = {
    0x0F380FU, 0x306230U, 0x8BAC0FU, 0x9BBC0FU
};

void mojo8_video_init_palette(mojo8_context_t* ctx) {
    memset(ctx->master_palette, 0, sizeof(ctx->master_palette));

    switch (ctx->profile.video.palette_kind) {
    case MOJO8_PALETTE_DMG_4:
        for (size_t i = 0; i < 4U; ++i) {
            ctx->master_palette[i] = k_dmg_4_palette[i];
        }
        break;

    case MOJO8_PALETTE_RGB222:
        for (uint32_t i = 0; i < 64U; ++i) {
            uint32_t r = ((i >> 0U) & 0x3U) * 85U;
            uint32_t g = ((i >> 2U) & 0x3U) * 85U;
            uint32_t b = ((i >> 4U) & 0x3U) * 85U;
            ctx->master_palette[i] = (r << 16U) | (g << 8U) | b;
        }
        break;

    case MOJO8_PALETTE_NES_2C02:
    default:
        memcpy(ctx->master_palette, k_nes_2c02_palette, sizeof(k_nes_2c02_palette));
        break;
    }
}

size_t mojo8_pixel_format_bytes_per_pixel(mojo8_pixel_format_t format) {
    switch (format) {
    case MOJO8_PIXEL_FORMAT_XRGB8888:
    case MOJO8_PIXEL_FORMAT_RGBA8888:
        return 4U;
    case MOJO8_PIXEL_FORMAT_RGB565:
        return 2U;
    default:
        return 0U;
    }
}

mojo8_status_t mojo8_video_get_size(
    const mojo8_context_t* ctx,
    uint16_t* out_width,
    uint16_t* out_height
) {
    if (ctx == NULL || out_width == NULL || out_height == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    *out_width = ctx->profile.video.width;
    *out_height = ctx->profile.video.height;
    return MOJO8_OK;
}

uint32_t mojo8_video_get_master_palette_color(
    const mojo8_context_t* ctx,
    uint8_t index
) {
    if (ctx == NULL || index >= ctx->profile.video.master_palette_size) {
        return 0U;
    }
    return ctx->master_palette[index];
}

mojo8_status_t mojo8_video_set_demo_pattern(mojo8_context_t* ctx, bool enabled) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->demo_pattern_enabled = enabled;
    return MOJO8_OK;
}

static uint8_t mojo8_demo_pixel_index(
    const mojo8_context_t* ctx,
    uint16_t x,
    uint16_t y
) {
    const mojo8_video_profile_t* v = &ctx->profile.video;
    const uint8_t pal_size = v->master_palette_size;
    const uint16_t scroll = (uint16_t)(ctx->frame_count % v->width);

    /* Top band: master palette swatch preview */
    const uint16_t swatch_h = (uint16_t)(v->tile_height * 4U);
    if (y < swatch_h) {
        if (pal_size <= 4U) {
            uint16_t band = (uint16_t)((x * pal_size) / v->width);
            return (uint8_t)(band % pal_size);
        }
        uint16_t col = (uint16_t)((x * 16U) / v->width);
        uint16_t row = (uint16_t)((y * 4U) / swatch_h);
        return (uint8_t)(((row * 16U) + col) % pal_size);
    }

    /* Middle band: animated 8x8 tile & attribute-cell checkerboard + moving sprites */
    uint16_t sx = (uint16_t)((x + scroll) % v->width);
    uint16_t tile_x = (uint16_t)(sx / v->tile_width);
    uint16_t tile_y = (uint16_t)(y / v->tile_height);
    uint16_t attr_x = (uint16_t)(sx / v->attribute_cell_width);
    uint16_t attr_y = (uint16_t)(y / v->attribute_cell_height);

    /* Simulated row of hardware-limited sprites (max_sprites_per_scanline) */
    uint16_t sprite_band_y = (uint16_t)(v->height / 2U);
    if (y >= sprite_band_y && y < (uint16_t)(sprite_band_y + v->tile_height)) {
        uint8_t count = v->max_sprites_per_scanline;
        uint16_t spacing = (uint16_t)(v->tile_width * 2U);
        uint16_t base_x = (uint16_t)((ctx->frame_count * 2U) % v->width);
        for (uint8_t s = 0; s < count; ++s) {
            uint16_t obj_x = (uint16_t)((base_x + (uint16_t)(s * spacing)) % v->width);
            uint16_t dx = (uint16_t)((x + v->width - obj_x) % v->width);
            if (dx < v->tile_width) {
                uint16_t dy = (uint16_t)(y - sprite_band_y);
                bool border = (dx == 0U || dy == 0U || dx == v->tile_width - 1U ||
                               dy == v->tile_height - 1U);
                if (pal_size <= 4U) {
                    return border ? 0U : 3U;
                }
                return border ? 0x20U : (uint8_t)((0x16U + (s % 6U) * 2U) % pal_size);
            }
        }
    }

    bool tile_edge = ((sx % v->tile_width) == 0U) || ((y % v->tile_height) == 0U);
    if (pal_size <= 4U) {
        if (tile_edge) {
            return 1U;
        }
        return (uint8_t)(((attr_x + attr_y) & 1U) ? 2U : 3U);
    }

    if (tile_edge) {
        return 0x0FU;
    }

    static const uint8_t k_attr_colors[4] = {0x01U, 0x11U, 0x02U, 0x0CU};
    uint8_t cell_id = (uint8_t)((attr_x + attr_y) & 3U);
    uint8_t base = k_attr_colors[cell_id];
    if (((tile_x + tile_y) & 1U) != 0U) {
        base = (uint8_t)((base + 0x10U) % pal_size);
    }
    return base;
}

static void mojo8_write_pixel(
    uint8_t* row_ptr,
    uint16_t x,
    uint32_t rgb24,
    mojo8_pixel_format_t format
) {
    uint8_t r = (uint8_t)((rgb24 >> 16U) & 0xFFU);
    uint8_t g = (uint8_t)((rgb24 >> 8U) & 0xFFU);
    uint8_t b = (uint8_t)(rgb24 & 0xFFU);

    switch (format) {
    case MOJO8_PIXEL_FORMAT_XRGB8888: {
        uint32_t* dst = (uint32_t*)(void*)row_ptr;
        dst[x] = 0xFF000000U | rgb24;
        break;
    }
    case MOJO8_PIXEL_FORMAT_RGBA8888: {
        uint8_t* dst = row_ptr + ((size_t)x * 4U);
        dst[0] = r;
        dst[1] = g;
        dst[2] = b;
        dst[3] = 0xFFU;
        break;
    }
    case MOJO8_PIXEL_FORMAT_RGB565: {
        uint16_t* dst = (uint16_t*)(void*)row_ptr;
        uint16_t p = (uint16_t)(((uint16_t)(r & 0xF8U) << 8U) |
                                ((uint16_t)(g & 0xFCU) << 3U) |
                                ((uint16_t)b >> 3U));
        dst[x] = p;
        break;
    }
    }
}

mojo8_status_t mojo8_video_render(
    const mojo8_context_t* ctx,
    void* out_pixels,
    size_t out_stride_bytes,
    mojo8_pixel_format_t format
) {
    if (ctx == NULL || out_pixels == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }

    size_t bpp = mojo8_pixel_format_bytes_per_pixel(format);
    if (bpp == 0U) {
        return MOJO8_ERR_INVALID_ARG;
    }

    const uint16_t width = ctx->profile.video.width;
    const uint16_t height = ctx->profile.video.height;
    const size_t min_stride = (size_t)width * bpp;
    if (out_stride_bytes < min_stride) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    uint8_t* base_ptr = (uint8_t*)out_pixels;
    for (uint16_t y = 0; y < height; ++y) {
        uint8_t* row_ptr = base_ptr + ((size_t)y * out_stride_bytes);
        for (uint16_t x = 0; x < width; ++x) {
            uint8_t pal_index = ctx->demo_pattern_enabled ? mojo8_demo_pixel_index(ctx, x, y) : 0U;
            uint32_t rgb24 = ctx->master_palette[pal_index];
            mojo8_write_pixel(row_ptr, x, rgb24, format);
        }
    }

    return MOJO8_OK;
}
