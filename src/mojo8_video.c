#include "mojo8_internal.h"

#include <string.h>

#define MOJO8_SPRITE_FLAGS_ALL \
    (MOJO8_SPRITE_FLAG_BEHIND_BG | MOJO8_SPRITE_FLAG_FLIP_H | MOJO8_SPRITE_FLAG_FLIP_V)

/* Physical nametable for each logical quadrant (top-left, top-right, bottom-left, bottom-right). */
static const uint8_t mojo8_mirroring_map[4][4] = {
    {0U, 0U, 1U, 1U}, /* MOJO8_MIRROR_HORIZONTAL */
    {0U, 1U, 0U, 1U}, /* MOJO8_MIRROR_VERTICAL */
    {0U, 0U, 0U, 0U}, /* MOJO8_MIRROR_SINGLE */
    {0U, 1U, 2U, 3U}, /* MOJO8_MIRROR_FOUR_SCREEN */
};

/* ---- VRAM layout and lifetime ---- */

static uint16_t mojo8_div_ceil(uint16_t value, uint8_t divisor) {
    return (uint16_t)(((uint32_t)value + divisor - 1U) / divisor);
}

MOJO8_INTERNAL bool mojo8_video_config_is_disabled(const mojo8_video_config_t* config) {
    return config->width == 0U && config->height == 0U && config->tile_width == 0U &&
           config->tile_height == 0U && config->attribute_cell_width == 0U &&
           config->attribute_cell_height == 0U && config->palette_size == 0U &&
           config->bg_palette_count == 0U && config->obj_palette_count == 0U &&
           config->colors_per_palette == 0U && config->pattern_table_count == 0U &&
           config->tiles_per_pattern_table == 0U && config->nametable_count == 0U &&
           config->max_sprites == 0U && config->max_sprites_per_scanline == 0U &&
           config->on_scanline == NULL && config->on_sprite0_hit == NULL &&
           config->callback_user_data == NULL;
}

MOJO8_INTERNAL bool mojo8_video_compute_layout(
    const mojo8_video_config_t* config,
    mojo8_video_layout_t* out_layout
) {
    if (mojo8_video_config_is_disabled(config)) {
        memset(out_layout, 0, sizeof(*out_layout));
        return true;
    }

    mojo8_video_layout_t l;
    l.tile_cols = (uint16_t)(config->width / config->tile_width);
    l.tile_rows = (uint16_t)(config->height / config->tile_height);
    l.block_cols = mojo8_div_ceil(config->width, config->attribute_cell_width);
    l.block_rows = mojo8_div_ceil(config->height, config->attribute_cell_height);

    bool ok = true;

    l.tile_pixels = config->tile_width;
    ok = ok && mojo8_size_mul(&l.tile_pixels, config->tile_height);
    l.patterns_size = l.tile_pixels;
    ok = ok && mojo8_size_mul(&l.patterns_size, config->tiles_per_pattern_table);
    ok = ok && mojo8_size_mul(&l.patterns_size, config->pattern_table_count);

    l.nametable_tiles = l.tile_cols;
    ok = ok && mojo8_size_mul(&l.nametable_tiles, l.tile_rows);
    l.tiles_size = l.nametable_tiles;
    ok = ok && mojo8_size_mul(&l.tiles_size, config->nametable_count);
    ok = ok && mojo8_size_mul(&l.tiles_size, sizeof(uint16_t));

    l.nametable_blocks = l.block_cols;
    ok = ok && mojo8_size_mul(&l.nametable_blocks, l.block_rows);
    l.blocks_size = l.nametable_blocks;
    ok = ok && mojo8_size_mul(&l.blocks_size, config->nametable_count);

    l.bg_palettes_size = config->bg_palette_count;
    ok = ok && mojo8_size_mul(&l.bg_palettes_size, config->colors_per_palette);
    l.obj_palettes_size = config->obj_palette_count;
    ok = ok && mojo8_size_mul(&l.obj_palettes_size, config->colors_per_palette);

    l.sprites_size = config->max_sprites;
    ok = ok && mojo8_size_mul(&l.sprites_size, sizeof(mojo8_sprite_t));

    if (ok) {
        *out_layout = l;
    }
    return ok;
}

MOJO8_INTERNAL mojo8_status_t mojo8_video_alloc_state(mojo8_context_t* ctx) {
    mojo8_video_state_t* v = &ctx->video;
    if (!mojo8_video_compute_layout(&ctx->config.video, &v->layout)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    const mojo8_allocator_t* a = &ctx->allocator;
    bool ok = true;
    v->patterns = (uint8_t*)mojo8_buffer_alloc(a, v->layout.patterns_size, &ok);
    v->tiles = (uint16_t*)mojo8_buffer_alloc(a, v->layout.tiles_size, &ok);
    v->blocks = (uint8_t*)mojo8_buffer_alloc(a, v->layout.blocks_size, &ok);
    v->bg_palettes = (uint8_t*)mojo8_buffer_alloc(a, v->layout.bg_palettes_size, &ok);
    v->obj_palettes = (uint8_t*)mojo8_buffer_alloc(a, v->layout.obj_palettes_size, &ok);
    v->sprites = (mojo8_sprite_t*)mojo8_buffer_alloc(a, v->layout.sprites_size, &ok);
    if (!ok) {
        mojo8_video_free_state(ctx);
        return MOJO8_ERR_OUT_OF_MEMORY;
    }
    return MOJO8_OK;
}

MOJO8_INTERNAL void mojo8_video_free_state(mojo8_context_t* ctx) {
    mojo8_video_state_t* v = &ctx->video;
    const mojo8_allocator_t* a = &ctx->allocator;
    mojo8_buffer_free(a, v->sprites);
    mojo8_buffer_free(a, v->obj_palettes);
    mojo8_buffer_free(a, v->bg_palettes);
    mojo8_buffer_free(a, v->blocks);
    mojo8_buffer_free(a, v->tiles);
    mojo8_buffer_free(a, v->patterns);
    v->sprites = NULL;
    v->obj_palettes = NULL;
    v->bg_palettes = NULL;
    v->blocks = NULL;
    v->tiles = NULL;
    v->patterns = NULL;
}

static void mojo8_hide_sprites(mojo8_context_t* ctx) {
    mojo8_sprite_t hidden;
    memset(&hidden, 0, sizeof(hidden));
    hidden.y = MOJO8_SPRITE_HIDDEN_Y;
    for (uint16_t i = 0; i < ctx->config.video.max_sprites; ++i) {
        ctx->video.sprites[i] = hidden;
    }
}

MOJO8_INTERNAL void mojo8_video_reset_state(mojo8_context_t* ctx) {
    mojo8_video_state_t* v = &ctx->video;
    const bool enabled = mojo8_video_is_enabled(ctx);

    /* An audio-only context has no VRAM; passing its NULL buffers to memset() is undefined. */
    if (enabled) {
        memset(v->patterns, 0, v->layout.patterns_size);
        memset(v->tiles, 0, v->layout.tiles_size);
        memset(v->blocks, 0, v->layout.blocks_size);
        memset(v->bg_palettes, 0, v->layout.bg_palettes_size);
        if (v->obj_palettes != NULL) {
            memset(v->obj_palettes, 0, v->layout.obj_palettes_size);
        }
        mojo8_hide_sprites(ctx);
    }

    v->bg_scroll_x = 0U;
    v->bg_scroll_y = 0U;
    v->sprite_offset_x = 0;
    v->sprite_offset_y = 0;
    v->mirroring = (ctx->config.video.nametable_count >= 2U) ? MOJO8_MIRROR_HORIZONTAL
                                                             : MOJO8_MIRROR_SINGLE;
    v->sprite_mode = MOJO8_SPRITE_MODE_8X8;
    v->backdrop_color = 0U;
    v->bg_pattern_table = 0U;
    v->obj_pattern_table = 0U;
    memset(&v->mask, 0, sizeof(v->mask));
    v->mask.show_bg = enabled;
    v->mask.show_sprites = enabled;
    memset(&v->status, 0, sizeof(v->status));
}

/* ---- Queries ---- */

bool mojo8_video_is_enabled(const mojo8_context_t* ctx) {
    /* mojo8_config_validate() accepts a width of 0 only if video is disabled. */
    return ctx != NULL && ctx->config.video.width != 0U;
}

mojo8_status_t mojo8_video_get_size(
    const mojo8_context_t* ctx,
    uint16_t* out_width,
    uint16_t* out_height
) {
    if (ctx == NULL || out_width == NULL || out_height == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    *out_width = ctx->config.video.width;
    *out_height = ctx->config.video.height;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_nametable_size(
    const mojo8_context_t* ctx,
    uint16_t* out_tile_cols,
    uint16_t* out_tile_rows,
    uint16_t* out_block_cols,
    uint16_t* out_block_rows
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (out_tile_cols != NULL) {
        *out_tile_cols = l->tile_cols;
    }
    if (out_tile_rows != NULL) {
        *out_tile_rows = l->tile_rows;
    }
    if (out_block_cols != NULL) {
        *out_block_cols = l->block_cols;
    }
    if (out_block_rows != NULL) {
        *out_block_rows = l->block_rows;
    }
    return MOJO8_OK;
}

/* ---- Pattern tables ---- */

MOJO8_INTERNAL bool mojo8_all_below(const uint8_t* values, size_t count, uint16_t limit) {
    for (size_t i = 0; i < count; ++i) {
        if (values[i] >= limit) {
            return false;
        }
    }
    return true;
}

/* `table` and `tile` must already be in range. */
static uint8_t* mojo8_pattern_tile(const mojo8_context_t* ctx, uint32_t table, uint32_t tile) {
    const size_t tiles_per_table = ctx->config.video.tiles_per_pattern_table;
    const size_t index = ((size_t)table * tiles_per_table) + tile;
    return ctx->video.patterns + (index * ctx->video.layout.tile_pixels);
}

mojo8_status_t mojo8_video_set_pattern_tile(
    mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t tile_index,
    const uint8_t* pixels,
    size_t pixel_count
) {
    if (ctx == NULL || pixels == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (pixel_count != ctx->video.layout.tile_pixels) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (table_index >= cfg->pattern_table_count || tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (!mojo8_all_below(pixels, pixel_count, cfg->colors_per_palette)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(mojo8_pattern_tile(ctx, table_index, tile_index), pixels, pixel_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_write_pattern_tiles(
    mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t start_tile,
    const uint8_t* pixels,
    size_t tile_count
) {
    if (ctx == NULL || (pixels == NULL && tile_count > 0U)) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (table_index >= cfg->pattern_table_count || start_tile > cfg->tiles_per_pattern_table ||
        tile_count > (size_t)cfg->tiles_per_pattern_table - start_tile) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    if (tile_count == 0U) {
        return MOJO8_OK;
    }
    /* Cannot overflow: this is at most the size of one pattern table. */
    const size_t total_pixels = tile_count * ctx->video.layout.tile_pixels;
    if (!mojo8_all_below(pixels, total_pixels, cfg->colors_per_palette)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(mojo8_pattern_tile(ctx, table_index, start_tile), pixels, total_pixels);
    return MOJO8_OK;
}

/* ---- Backdrop and palettes ---- */

mojo8_status_t mojo8_video_set_backdrop_color(mojo8_context_t* ctx, uint8_t color_index) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (color_index >= ctx->config.video.palette_size) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.backdrop_color = color_index;
    return MOJO8_OK;
}

/* The callers have checked `ctx` and `colors`. */
static mojo8_status_t mojo8_write_palette(
    const mojo8_video_config_t* cfg,
    uint8_t* palettes,
    uint8_t palette_count,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
) {
    if (color_count != cfg->colors_per_palette) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (palette_index >= palette_count ||
        !mojo8_all_below(colors, color_count, cfg->palette_size)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(palettes + ((size_t)palette_index * color_count), colors, color_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_bg_palette(
    mojo8_context_t* ctx,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
) {
    if (ctx == NULL || colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_write_palette(
        cfg, ctx->video.bg_palettes, cfg->bg_palette_count, palette_index, colors, color_count
    );
}

mojo8_status_t mojo8_video_set_obj_palette(
    mojo8_context_t* ctx,
    uint8_t palette_index,
    const uint8_t* colors,
    uint8_t color_count
) {
    if (ctx == NULL || colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_write_palette(
        cfg, ctx->video.obj_palettes, cfg->obj_palette_count, palette_index, colors, color_count
    );
}

/* ---- Background plane ---- */

mojo8_status_t mojo8_video_set_bg_pattern_table(mojo8_context_t* ctx, uint8_t table_index) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (table_index >= ctx->config.video.pattern_table_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.bg_pattern_table = table_index;
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_mirroring_check(
    const mojo8_video_config_t* cfg,
    mojo8_mirroring_t mirroring
) {
    uint8_t required = 0U;
    switch (mirroring) {
    case MOJO8_MIRROR_HORIZONTAL:
    case MOJO8_MIRROR_VERTICAL:
        required = 2U;
        break;
    case MOJO8_MIRROR_SINGLE:
        required = 1U;
        break;
    case MOJO8_MIRROR_FOUR_SCREEN:
        required = 4U;
        break;
    default:
        return MOJO8_ERR_INVALID_ARG;
    }
    return cfg->nametable_count < required ? MOJO8_ERR_OUT_OF_RANGE : MOJO8_OK;
}

mojo8_status_t mojo8_video_set_mirroring(mojo8_context_t* ctx, mojo8_mirroring_t mirroring) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_status_t status = mojo8_mirroring_check(&ctx->config.video, mirroring);
    if (status != MOJO8_OK) {
        return status;
    }
    ctx->video.mirroring = mirroring;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_bg_scroll(
    mojo8_context_t* ctx,
    uint32_t scroll_x,
    uint32_t scroll_y
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    ctx->video.bg_scroll_x = scroll_x;
    ctx->video.bg_scroll_y = scroll_y;
    return MOJO8_OK;
}

static uint16_t* mojo8_nametable_tiles(const mojo8_context_t* ctx, uint8_t nametable_index) {
    return ctx->video.tiles + ((size_t)nametable_index * ctx->video.layout.nametable_tiles);
}

static uint8_t* mojo8_nametable_blocks(const mojo8_context_t* ctx, uint8_t nametable_index) {
    return ctx->video.blocks + ((size_t)nametable_index * ctx->video.layout.nametable_blocks);
}

mojo8_status_t mojo8_video_set_nametable_tile(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t tile_x,
    uint16_t tile_y,
    uint16_t tile_index
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= cfg->nametable_count || tile_x >= l->tile_cols ||
        tile_y >= l->tile_rows || tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    uint16_t* tiles = mojo8_nametable_tiles(ctx, nametable_index);
    tiles[((size_t)tile_y * l->tile_cols) + tile_x] = tile_index;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_nametable_block(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t block_x,
    uint16_t block_y,
    uint8_t palette_index
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= cfg->nametable_count || block_x >= l->block_cols ||
        block_y >= l->block_rows || palette_index >= cfg->bg_palette_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    uint8_t* blocks = mojo8_nametable_blocks(ctx, nametable_index);
    blocks[((size_t)block_y * l->block_cols) + block_x] = palette_index;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_write_nametable_tiles(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    const uint16_t* tiles,
    size_t tile_count
) {
    if (ctx == NULL || tiles == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (tile_count != ctx->video.layout.nametable_tiles) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (nametable_index >= cfg->nametable_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    for (size_t i = 0; i < tile_count; ++i) {
        if (tiles[i] >= cfg->tiles_per_pattern_table) {
            return MOJO8_ERR_OUT_OF_RANGE;
        }
    }
    memcpy(mojo8_nametable_tiles(ctx, nametable_index), tiles, tile_count * sizeof(*tiles));
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_write_nametable_blocks(
    mojo8_context_t* ctx,
    uint8_t nametable_index,
    const uint8_t* blocks,
    size_t block_count
) {
    if (ctx == NULL || blocks == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (block_count != ctx->video.layout.nametable_blocks) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (nametable_index >= cfg->nametable_count ||
        !mojo8_all_below(blocks, block_count, cfg->bg_palette_count)) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(mojo8_nametable_blocks(ctx, nametable_index), blocks, block_count);
    return MOJO8_OK;
}

/* ---- Sprite plane ---- */

mojo8_status_t mojo8_video_set_obj_pattern_table(mojo8_context_t* ctx, uint8_t table_index) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (table_index >= ctx->config.video.pattern_table_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.obj_pattern_table = table_index;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_sprite_mode(mojo8_context_t* ctx, mojo8_sprite_mode_t mode) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (mode != MOJO8_SPRITE_MODE_8X8 && mode != MOJO8_SPRITE_MODE_8X16) {
        return MOJO8_ERR_INVALID_ARG;
    }
    ctx->video.sprite_mode = mode;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_sprite_offset(
    mojo8_context_t* ctx,
    int32_t offset_x,
    int32_t offset_y
) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    ctx->video.sprite_offset_x = offset_x;
    ctx->video.sprite_offset_y = offset_y;
    return MOJO8_OK;
}

MOJO8_INTERNAL mojo8_status_t mojo8_sprite_check(
    const mojo8_video_config_t* cfg,
    const mojo8_sprite_t* sprite
) {
    if ((sprite->flags & ~MOJO8_SPRITE_FLAGS_ALL) != 0) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (sprite->palette >= cfg->obj_palette_count ||
        sprite->tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_set_sprite(
    mojo8_context_t* ctx,
    uint16_t sprite_index,
    const mojo8_sprite_t* sprite
) {
    if (ctx == NULL || sprite == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_status_t status = mojo8_sprite_check(&ctx->config.video, sprite);
    if (status != MOJO8_OK) {
        return status;
    }
    if (sprite_index >= ctx->config.video.max_sprites) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    ctx->video.sprites[sprite_index] = *sprite;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_clear_sprites(mojo8_context_t* ctx) {
    if (ctx == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    mojo8_hide_sprites(ctx);
    return MOJO8_OK;
}

/* ---- Mask and status ---- */

mojo8_status_t mojo8_video_set_mask(mojo8_context_t* ctx, const mojo8_video_mask_t* mask) {
    if (ctx == NULL || mask == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    ctx->video.mask = *mask;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_mask(const mojo8_context_t* ctx, mojo8_video_mask_t* out_mask) {
    if (ctx == NULL || out_mask == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    *out_mask = ctx->video.mask;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_status(
    const mojo8_context_t* ctx,
    mojo8_video_status_t* out_status
) {
    if (ctx == NULL || out_status == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    *out_status = ctx->video.status;
    return MOJO8_OK;
}

/* ---- Inspection ---- */

mojo8_status_t mojo8_video_get_registers(
    const mojo8_context_t* ctx,
    mojo8_video_registers_t* out_regs
) {
    if (ctx == NULL || out_regs == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_state_t* v = &ctx->video;
    memset(out_regs, 0, sizeof(*out_regs)); /* Also clears the padding. */
    out_regs->bg_scroll_x = v->bg_scroll_x;
    out_regs->bg_scroll_y = v->bg_scroll_y;
    out_regs->sprite_offset_x = v->sprite_offset_x;
    out_regs->sprite_offset_y = v->sprite_offset_y;
    out_regs->mirroring = v->mirroring;
    out_regs->sprite_mode = v->sprite_mode;
    out_regs->backdrop_color = v->backdrop_color;
    out_regs->bg_pattern_table = v->bg_pattern_table;
    out_regs->obj_pattern_table = v->obj_pattern_table;
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_pattern_tile(
    const mojo8_context_t* ctx,
    uint8_t table_index,
    uint16_t tile_index,
    uint8_t* out_pixels,
    size_t pixel_count
) {
    if (ctx == NULL || out_pixels == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (pixel_count != ctx->video.layout.tile_pixels) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (table_index >= cfg->pattern_table_count || tile_index >= cfg->tiles_per_pattern_table) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(out_pixels, mojo8_pattern_tile(ctx, table_index, tile_index), pixel_count);
    return MOJO8_OK;
}

/*
 * The callers have checked `ctx` and `out_colors`. `palettes` may be NULL only when `palette_count`
 * is 0.
 */
static mojo8_status_t mojo8_copy_palette(
    const mojo8_video_config_t* cfg,
    const uint8_t* palettes,
    uint8_t palette_count,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
) {
    if (color_count != cfg->colors_per_palette) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (palette_index >= palette_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(out_colors, palettes + ((size_t)palette_index * color_count), color_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_bg_palette(
    const mojo8_context_t* ctx,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
) {
    if (ctx == NULL || out_colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_copy_palette(
        cfg, ctx->video.bg_palettes, cfg->bg_palette_count, palette_index, out_colors, color_count
    );
}

mojo8_status_t mojo8_video_get_obj_palette(
    const mojo8_context_t* ctx,
    uint8_t palette_index,
    uint8_t* out_colors,
    uint8_t color_count
) {
    if (ctx == NULL || out_colors == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_config_t* cfg = &ctx->config.video;
    return mojo8_copy_palette(
        cfg, ctx->video.obj_palettes, cfg->obj_palette_count, palette_index, out_colors, color_count
    );
}

mojo8_status_t mojo8_video_get_nametable_tile(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t tile_x,
    uint16_t tile_y,
    uint16_t* out_tile_index
) {
    if (ctx == NULL || out_tile_index == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= ctx->config.video.nametable_count || tile_x >= l->tile_cols ||
        tile_y >= l->tile_rows) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const uint16_t* tiles = mojo8_nametable_tiles(ctx, nametable_index);
    *out_tile_index = tiles[((size_t)tile_y * l->tile_cols) + tile_x];
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_nametable_block(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t block_x,
    uint16_t block_y,
    uint8_t* out_palette_index
) {
    if (ctx == NULL || out_palette_index == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    const mojo8_video_layout_t* l = &ctx->video.layout;
    if (nametable_index >= ctx->config.video.nametable_count || block_x >= l->block_cols ||
        block_y >= l->block_rows) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    const uint8_t* blocks = mojo8_nametable_blocks(ctx, nametable_index);
    *out_palette_index = blocks[((size_t)block_y * l->block_cols) + block_x];
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_read_nametable_tiles(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint16_t* out_tiles,
    size_t tile_count
) {
    if (ctx == NULL || out_tiles == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (tile_count != ctx->video.layout.nametable_tiles) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (nametable_index >= ctx->config.video.nametable_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(
        out_tiles, mojo8_nametable_tiles(ctx, nametable_index), tile_count * sizeof(*out_tiles)
    );
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_read_nametable_blocks(
    const mojo8_context_t* ctx,
    uint8_t nametable_index,
    uint8_t* out_blocks,
    size_t block_count
) {
    if (ctx == NULL || out_blocks == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (block_count != ctx->video.layout.nametable_blocks) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (nametable_index >= ctx->config.video.nametable_count) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    memcpy(out_blocks, mojo8_nametable_blocks(ctx, nametable_index), block_count);
    return MOJO8_OK;
}

mojo8_status_t mojo8_video_get_sprite(
    const mojo8_context_t* ctx,
    uint16_t sprite_index,
    mojo8_sprite_t* out_sprite
) {
    if (ctx == NULL || out_sprite == NULL) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }
    if (sprite_index >= ctx->config.video.max_sprites) {
        return MOJO8_ERR_OUT_OF_RANGE;
    }
    *out_sprite = ctx->video.sprites[sprite_index];
    return MOJO8_OK;
}

/* ---- Rendering ---- */

/* One plane's pixels for the current scanline. */
typedef struct mojo8_line {
    uint8_t color[MOJO8_MAX_SCREEN_DIMENSION]; /* Master palette index; valid where opaque. */
    bool opaque[MOJO8_MAX_SCREEN_DIMENSION];
} mojo8_line_t;

typedef struct mojo8_sprite_line {
    mojo8_line_t pixels;
    bool behind_bg[MOJO8_MAX_SCREEN_DIMENSION]; /* Valid where opaque. */
    bool sprite_0[MOJO8_MAX_SCREEN_DIMENSION];  /* Valid where opaque. */
} mojo8_sprite_line_t;

static void mojo8_render_bg_line(const mojo8_context_t* ctx, uint16_t y, mojo8_line_t* line) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_state_t* v = &ctx->video;
    const uint16_t width = cfg->width;

    memset(line->opaque, 0, width * sizeof(line->opaque[0]));
    if (!v->mask.show_bg) {
        return;
    }

    const uint32_t world_w = 2U * (uint32_t)width;
    const uint32_t world_h = 2U * (uint32_t)cfg->height;
    /* 64-bit sums keep scroll values near UINT32_MAX from wrapping before the modulo. */
    const uint32_t world_y = (uint32_t)(((uint64_t)v->bg_scroll_y + y) % world_h);
    const uint32_t local_y = world_y % cfg->height;
    const uint32_t row_quadrant = (world_y / cfg->height) * 2U;
    const size_t tile_row = (size_t)(local_y / cfg->tile_height) * v->layout.tile_cols;
    const size_t block_row = (size_t)(local_y / cfg->attribute_cell_height) * v->layout.block_cols;
    const size_t fine_row = (size_t)(local_y % cfg->tile_height) * cfg->tile_width;

    for (uint16_t x = v->mask.clip_bg_left ? cfg->tile_width : 0U; x < width; ++x) {
        const uint32_t world_x = (uint32_t)(((uint64_t)v->bg_scroll_x + x) % world_w);
        const uint32_t local_x = world_x % width;
        const uint8_t nametable =
            mojo8_mirroring_map[v->mirroring][row_quadrant + (world_x / width)];

        const uint16_t tile =
            mojo8_nametable_tiles(ctx, nametable)[tile_row + (local_x / cfg->tile_width)];
        const uint8_t pixel = mojo8_pattern_tile(
            ctx, v->bg_pattern_table, tile
        )[fine_row + (local_x % cfg->tile_width)];
        if (pixel != 0U) {
            const uint8_t palette = mojo8_nametable_blocks(
                ctx, nametable
            )[block_row + (local_x / cfg->attribute_cell_width)];
            line->color[x] = v->bg_palettes[((size_t)palette * cfg->colors_per_palette) + pixel];
            line->opaque[x] = true;
        }
    }
}

/*
 * Draws row `row` (0 = top of the sprite as displayed) of OAM entry `index`. Pixels already
 * covered by an earlier sprite are kept, so lower OAM indices win.
 */
static void mojo8_render_sprite_row(
    const mojo8_context_t* ctx,
    uint16_t index,
    uint32_t row,
    mojo8_sprite_line_t* line
) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_state_t* v = &ctx->video;
    const mojo8_sprite_t* sp = &v->sprites[index];
    const uint32_t tile_w = cfg->tile_width;
    const uint32_t tile_h = cfg->tile_height;
    const bool tall = v->sprite_mode == MOJO8_SPRITE_MODE_8X16;

    if ((sp->flags & MOJO8_SPRITE_FLAG_FLIP_V) != 0U) {
        row = (tall ? 2U * tile_h : tile_h) - 1U - row;
    }

    uint32_t table = v->obj_pattern_table;
    uint32_t tile = sp->tile_index;
    if (tall) {
        table = (cfg->pattern_table_count > 1U) ? (tile & 1U) : 0U;
        tile = (tile & ~(uint32_t)1U) + (row / tile_h);
        row %= tile_h;
        if (tile >= cfg->tiles_per_pattern_table) {
            return; /* Bottom half past the end of an odd-sized table is transparent. */
        }
    }

    const uint8_t* pattern = mojo8_pattern_tile(ctx, table, tile) + ((size_t)row * tile_w);
    const uint8_t* palette = v->obj_palettes + ((size_t)sp->palette * cfg->colors_per_palette);
    const bool flip_h = (sp->flags & MOJO8_SPRITE_FLAG_FLIP_H) != 0U;
    const int64_t left = (int64_t)sp->x + (int64_t)v->sprite_offset_x;
    const int64_t min_x = v->mask.clip_sprites_left ? (int64_t)tile_w : 0;

    for (uint32_t i = 0; i < tile_w; ++i) {
        const int64_t screen_x = left + (int64_t)i;
        if (screen_x < min_x || screen_x >= (int64_t)cfg->width) {
            continue;
        }
        const size_t x = (size_t)screen_x;
        const uint8_t pixel = pattern[flip_h ? (tile_w - 1U - i) : i];
        if (pixel == 0U || line->pixels.opaque[x]) {
            continue;
        }
        line->pixels.color[x] = palette[pixel];
        line->pixels.opaque[x] = true;
        line->behind_bg[x] = (sp->flags & MOJO8_SPRITE_FLAG_BEHIND_BG) != 0U;
        line->sprite_0[x] = index == 0U;
    }
}

/* Evaluates OAM for scanline `y` and draws the selected sprites. Overflow ignores the mask. */
static void mojo8_render_sprite_line(mojo8_context_t* ctx, uint16_t y, mojo8_sprite_line_t* line) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    mojo8_video_state_t* v = &ctx->video;
    const int64_t sprite_h = (v->sprite_mode == MOJO8_SPRITE_MODE_8X16)
                                 ? 2 * (int64_t)cfg->tile_height
                                 : (int64_t)cfg->tile_height;

    memset(line->pixels.opaque, 0, cfg->width * sizeof(line->pixels.opaque[0]));

    uint32_t selected = 0U;
    for (uint16_t i = 0; i < cfg->max_sprites; ++i) {
        const int64_t row =
            (int64_t)y - ((int64_t)v->sprites[i].y + (int64_t)v->sprite_offset_y);
        if (row < 0 || row >= sprite_h) {
            continue;
        }
        if (selected == cfg->max_sprites_per_scanline) {
            v->status.sprite_overflow = true;
            break;
        }
        ++selected;
        if (v->mask.show_sprites) {
            mojo8_render_sprite_row(ctx, i, (uint32_t)row, line);
        }
    }
}

/*
 * Combines both planes into `out`. Returns true and sets `*out_hit_x` if sprite 0 hits for the
 * first time this frame. Hidden and clipped pixels are already transparent in both planes, which
 * covers the mask conditions of the sprite 0 hit test.
 */
static bool mojo8_compose_line(
    mojo8_context_t* ctx,
    const mojo8_line_t* bg,
    const mojo8_sprite_line_t* sp,
    uint8_t* out,
    uint16_t* out_hit_x
) {
    const uint16_t width = ctx->config.video.width;
    const uint8_t backdrop = ctx->video.backdrop_color;
    bool hit = false;

    for (uint16_t x = 0; x < width; ++x) {
        const bool bg_opaque = bg->opaque[x];
        const bool sp_opaque = sp->pixels.opaque[x];
        uint8_t color = backdrop;
        if (sp_opaque && !(bg_opaque && sp->behind_bg[x])) {
            color = sp->pixels.color[x];
        } else if (bg_opaque) {
            color = bg->color[x];
        }
        out[x] = color;

        if (bg_opaque && sp_opaque && sp->sprite_0[x] && !ctx->video.status.sprite_0_hit &&
            (uint32_t)x + 1U < width) {
            ctx->video.status.sprite_0_hit = true;
            *out_hit_x = x;
            hit = true;
        }
    }
    return hit;
}

mojo8_status_t mojo8_video_render(
    mojo8_context_t* ctx,
    uint8_t* out_indices,
    size_t out_stride_bytes
) {
    if (ctx == NULL || out_indices == NULL || ctx->video.rendering) {
        return MOJO8_ERR_INVALID_ARG;
    }
    if (!mojo8_video_is_enabled(ctx)) {
        return MOJO8_ERR_INVALID_CONFIG;
    }

    const mojo8_video_config_t* cfg = &ctx->config.video;
    if (out_stride_bytes < (size_t)cfg->width) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    ctx->video.rendering = true;
    memset(&ctx->video.status, 0, sizeof(ctx->video.status));

    mojo8_line_t bg_line;
    mojo8_sprite_line_t sprite_line;
    for (uint16_t y = 0; y < cfg->height; ++y) {
        if (cfg->on_scanline != NULL) {
            cfg->on_scanline(ctx, y, cfg->callback_user_data);
        }

        mojo8_render_sprite_line(ctx, y, &sprite_line);
        mojo8_render_bg_line(ctx, y, &bg_line);

        uint16_t hit_x = 0U;
        uint8_t* out = out_indices + ((size_t)y * out_stride_bytes);
        const bool hit = mojo8_compose_line(ctx, &bg_line, &sprite_line, out, &hit_x);
        if (hit && cfg->on_sprite0_hit != NULL) {
            cfg->on_sprite0_hit(ctx, hit_x, y, cfg->callback_user_data);
        }
    }

    ctx->video.rendering = false;
    return MOJO8_OK;
}
