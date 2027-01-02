#include "mojo8_internal.h"

#include <string.h>

/*
 * Save states. docs/state-spec.md specifies the format; every value is little-endian and written
 * field by field, so struct padding, enum sizes, and the host's byte order never reach the stream.
 */

#define MOJO8_STATE_VERSION 1U

/* Header: magic (8), version (4), total size (8), CRC-32 (4). */
#define MOJO8_STATE_MAGIC_SIZE 8U
#define MOJO8_STATE_CRC_OFFSET 20U
#define MOJO8_STATE_HEADER_SIZE 24U

/* Serialized sizes. Each must match its mojo8_write_*() and mojo8_read_*() functions. */
#define MOJO8_STATE_CONFIG_SIZE 44U
#define MOJO8_STATE_CONTEXT_SIZE 8U
#define MOJO8_STATE_VIDEO_REGISTERS_SIZE 27U
#define MOJO8_STATE_SPRITE_SIZE 8U
#define MOJO8_STATE_AUDIO_GLOBALS_SIZE 73U
#define MOJO8_STATE_PULSE_SIZE 30U
#define MOJO8_STATE_TRIANGLE_SIZE 19U
#define MOJO8_STATE_NOISE_SIZE 22U
#define MOJO8_STATE_DMC_SIZE 39U

#define MOJO8_STATE_FIXED_SIZE                                                                 \
    (MOJO8_STATE_HEADER_SIZE + MOJO8_STATE_CONFIG_SIZE + MOJO8_STATE_CONTEXT_SIZE +            \
     MOJO8_STATE_VIDEO_REGISTERS_SIZE + MOJO8_STATE_AUDIO_GLOBALS_SIZE)

static const uint8_t mojo8_state_magic[MOJO8_STATE_MAGIC_SIZE] = {
    'M', 'O', 'J', 'O', '8', 'S', 'T', '\0',
};

/* ---- CRC-32 ---- */

/* IEEE 802.3 CRC-32 (reflected polynomial 0xEDB88320), four bits at a time. */
static uint32_t mojo8_crc32_update(uint32_t crc, const uint8_t* data, size_t size) {
    static const uint32_t table[16] = {
        0x00000000U, 0x1DB71064U, 0x3B6E20C8U, 0x26D930ACU, 0x76DC4190U, 0x6B6B51F4U,
        0x4DB26158U, 0x5005713CU, 0xEDB88320U, 0xF00F9344U, 0xD6D6A3E8U, 0xCB61B38CU,
        0x9B64C2B0U, 0x86D3D2D4U, 0xA00AE278U, 0xBDBDF21CU,
    };
    for (size_t i = 0U; i < size; ++i) {
        crc ^= data[i];
        crc = (crc >> 4U) ^ table[crc & 0xFU];
        crc = (crc >> 4U) ^ table[crc & 0xFU];
    }
    return crc;
}

/* Covers the whole state except the CRC field itself. */
static uint32_t mojo8_state_crc(const uint8_t* data, size_t total_size) {
    uint32_t crc = UINT32_MAX;
    crc = mojo8_crc32_update(crc, data, MOJO8_STATE_CRC_OFFSET);
    crc = mojo8_crc32_update(
        crc, data + MOJO8_STATE_HEADER_SIZE, total_size - MOJO8_STATE_HEADER_SIZE
    );
    return crc ^ UINT32_MAX;
}

/* ---- Size ---- */

static bool mojo8_size_add_items(size_t* total, size_t count, size_t item_size) {
    return mojo8_size_mul(&count, item_size) && mojo8_size_add(total, count);
}

MOJO8_INTERNAL bool mojo8_state_compute_size(
    const mojo8_config_t* config,
    const mojo8_video_layout_t* video,
    const mojo8_audio_layout_t* audio,
    size_t* out_size
) {
    const mojo8_audio_config_t* a = &config->audio;
    size_t total = MOJO8_STATE_FIXED_SIZE;
    const bool ok =
        mojo8_size_add(&total, video->patterns_size) &&
        mojo8_size_add(&total, video->tiles_size) &&
        mojo8_size_add(&total, video->blocks_size) &&
        mojo8_size_add(&total, video->bg_palettes_size) &&
        mojo8_size_add(&total, video->obj_palettes_size) &&
        mojo8_size_add_items(&total, config->video.max_sprites, MOJO8_STATE_SPRITE_SIZE) &&
        mojo8_size_add_items(&total, a->pulse_channels, MOJO8_STATE_PULSE_SIZE) &&
        mojo8_size_add_items(&total, a->triangle_channels, MOJO8_STATE_TRIANGLE_SIZE) &&
        mojo8_size_add_items(&total, a->noise_channels, MOJO8_STATE_NOISE_SIZE) &&
        mojo8_size_add_items(&total, a->dmc_channels, MOJO8_STATE_DMC_SIZE) &&
        mojo8_size_add(&total, audio->dmc_memory_size);
    if (ok) {
        *out_size = total;
    }
    return ok;
}

size_t mojo8_state_size(const mojo8_context_t* ctx) {
    size_t size = 0U;
    if (ctx != NULL) {
        /* Cannot fail: mojo8_config_validate() rejects configs whose state size overflows. */
        (void)mojo8_state_compute_size(
            &ctx->config, &ctx->video.layout, &ctx->audio.layout, &size
        );
    }
    return size;
}

/* ---- Writer ---- */

/* Each function stores one value at `*out` and advances it. */

static void mojo8_put_u8(uint8_t** out, uint8_t value) {
    *(*out)++ = value;
}

static void mojo8_put_bool(uint8_t** out, bool value) {
    mojo8_put_u8(out, value ? 1U : 0U);
}

static void mojo8_put_u16(uint8_t** out, uint16_t value) {
    mojo8_put_u8(out, (uint8_t)(value & 0xFFU));
    mojo8_put_u8(out, (uint8_t)(value >> 8U));
}

static void mojo8_put_u32(uint8_t** out, uint32_t value) {
    mojo8_put_u16(out, (uint16_t)(value & 0xFFFFU));
    mojo8_put_u16(out, (uint16_t)(value >> 16U));
}

static void mojo8_put_u64(uint8_t** out, uint64_t value) {
    mojo8_put_u32(out, (uint32_t)(value & UINT32_MAX));
    mojo8_put_u32(out, (uint32_t)(value >> 32U));
}

static void mojo8_put_bytes(uint8_t** out, const uint8_t* bytes, size_t size) {
    if (size > 0U) {
        memcpy(*out, bytes, size);
        *out += size;
    }
}

static void mojo8_write_config(uint8_t** out, const mojo8_config_t* config) {
    const mojo8_video_config_t* v = &config->video;
    mojo8_put_u16(out, v->width);
    mojo8_put_u16(out, v->height);
    mojo8_put_u8(out, v->tile_width);
    mojo8_put_u8(out, v->tile_height);
    mojo8_put_u8(out, v->attribute_cell_width);
    mojo8_put_u8(out, v->attribute_cell_height);
    mojo8_put_u16(out, v->palette_size);
    mojo8_put_u8(out, v->bg_palette_count);
    mojo8_put_u8(out, v->obj_palette_count);
    mojo8_put_u8(out, v->colors_per_palette);
    mojo8_put_u8(out, v->pattern_table_count);
    mojo8_put_u16(out, v->tiles_per_pattern_table);
    mojo8_put_u8(out, v->nametable_count);
    mojo8_put_u16(out, v->max_sprites);
    mojo8_put_u8(out, v->max_sprites_per_scanline);

    const mojo8_audio_config_t* a = &config->audio;
    mojo8_put_u32(out, a->sample_rate);
    mojo8_put_u32(out, a->clock_hz);
    mojo8_put_u8(out, a->output_channels);
    mojo8_put_u8(out, a->pulse_channels);
    mojo8_put_u8(out, a->triangle_channels);
    mojo8_put_u8(out, a->noise_channels);
    mojo8_put_u8(out, a->dmc_channels);
    mojo8_put_u64(out, a->dmc_memory_bytes);
    mojo8_put_u8(out, (uint8_t)a->mixer);
    mojo8_put_u8(out, (uint8_t)a->frame_seq_mode);
    mojo8_put_bool(out, a->enable_filter);
}

static void mojo8_write_video(uint8_t** out, const mojo8_context_t* ctx) {
    const mojo8_video_config_t* cfg = &ctx->config.video;
    const mojo8_video_state_t* v = &ctx->video;

    mojo8_put_u32(out, v->bg_scroll_x);
    mojo8_put_u32(out, v->bg_scroll_y);
    mojo8_put_u32(out, (uint32_t)v->sprite_offset_x);
    mojo8_put_u32(out, (uint32_t)v->sprite_offset_y);
    mojo8_put_u8(out, (uint8_t)v->mirroring);
    mojo8_put_u8(out, (uint8_t)v->sprite_mode);
    mojo8_put_u8(out, v->backdrop_color);
    mojo8_put_u8(out, v->bg_pattern_table);
    mojo8_put_u8(out, v->obj_pattern_table);
    mojo8_put_bool(out, v->mask.show_bg);
    mojo8_put_bool(out, v->mask.show_sprites);
    mojo8_put_bool(out, v->mask.clip_bg_left);
    mojo8_put_bool(out, v->mask.clip_sprites_left);
    mojo8_put_bool(out, v->status.sprite_0_hit);
    mojo8_put_bool(out, v->status.sprite_overflow);

    mojo8_put_bytes(out, v->patterns, v->layout.patterns_size);
    const size_t tile_count = v->layout.nametable_tiles * cfg->nametable_count;
    for (size_t i = 0U; i < tile_count; ++i) {
        mojo8_put_u16(out, v->tiles[i]);
    }
    mojo8_put_bytes(out, v->blocks, v->layout.blocks_size);
    mojo8_put_bytes(out, v->bg_palettes, v->layout.bg_palettes_size);
    mojo8_put_bytes(out, v->obj_palettes, v->layout.obj_palettes_size);
    for (size_t i = 0U; i < cfg->max_sprites; ++i) {
        const mojo8_sprite_t* sprite = &v->sprites[i];
        mojo8_put_u16(out, sprite->x);
        mojo8_put_u16(out, sprite->y);
        mojo8_put_u16(out, sprite->tile_index);
        mojo8_put_u8(out, sprite->palette);
        mojo8_put_u8(out, sprite->flags);
    }
}

static void mojo8_write_envelope_params(uint8_t** out, const mojo8_audio_envelope_t* envelope) {
    mojo8_put_bool(out, envelope->constant_volume);
    mojo8_put_bool(out, envelope->loop);
    mojo8_put_u8(out, envelope->volume_or_period);
    mojo8_put_bool(out, envelope->restart);
}

static void mojo8_write_envelope_state(uint8_t** out, const mojo8_envelope_state_t* envelope) {
    mojo8_put_bool(out, envelope->start);
    mojo8_put_u8(out, envelope->divider);
    mojo8_put_u8(out, envelope->decay);
}

static void mojo8_write_pulse(uint8_t** out, const mojo8_pulse_channel_t* c) {
    const mojo8_pulse_params_t* p = &c->params;
    mojo8_put_bool(out, p->enabled);
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u8(out, (uint8_t)p->duty);
    mojo8_put_u8(out, (uint8_t)p->pan);
    mojo8_write_envelope_params(out, &p->envelope);
    mojo8_put_bool(out, p->sweep.enabled);
    mojo8_put_u8(out, p->sweep.period);
    mojo8_put_bool(out, p->sweep.negate);
    mojo8_put_u8(out, p->sweep.shift);
    mojo8_put_bool(out, p->sweep.ones_complement);
    mojo8_put_bool(out, p->sweep.reload);
    mojo8_put_bool(out, p->length_enabled);
    mojo8_put_u8(out, p->length_counter);
    mojo8_put_bool(out, p->reload_length);
    mojo8_put_bool(out, p->reset_phase);

    mojo8_write_envelope_state(out, &c->envelope);
    mojo8_put_u32(out, c->timer);
    mojo8_put_u8(out, c->step);
    mojo8_put_u8(out, c->length);
    mojo8_put_u8(out, c->sweep_divider);
    mojo8_put_bool(out, c->sweep_reload);
}

static void mojo8_write_triangle(uint8_t** out, const mojo8_triangle_channel_t* c) {
    const mojo8_triangle_params_t* p = &c->params;
    mojo8_put_bool(out, p->enabled);
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u8(out, (uint8_t)p->pan);
    mojo8_put_bool(out, p->linear_enabled);
    mojo8_put_bool(out, p->control_flag);
    mojo8_put_u8(out, p->linear_reload);
    mojo8_put_bool(out, p->reload_linear);
    mojo8_put_bool(out, p->length_enabled);
    mojo8_put_u8(out, p->length_counter);
    mojo8_put_bool(out, p->reload_length);

    mojo8_put_u32(out, c->timer);
    mojo8_put_u8(out, c->step);
    mojo8_put_u8(out, c->length);
    mojo8_put_u8(out, c->linear);
    mojo8_put_bool(out, c->linear_reload_flag);
}

static void mojo8_write_noise(uint8_t** out, const mojo8_noise_channel_t* c) {
    const mojo8_noise_params_t* p = &c->params;
    mojo8_put_bool(out, p->enabled);
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u8(out, (uint8_t)p->mode);
    mojo8_put_u8(out, (uint8_t)p->pan);
    mojo8_write_envelope_params(out, &p->envelope);
    mojo8_put_bool(out, p->length_enabled);
    mojo8_put_u8(out, p->length_counter);
    mojo8_put_bool(out, p->reload_length);

    mojo8_write_envelope_state(out, &c->envelope);
    mojo8_put_u32(out, c->timer);
    mojo8_put_u16(out, c->lfsr);
    mojo8_put_u8(out, c->length);
}

static void mojo8_write_dmc(uint8_t** out, const mojo8_dmc_channel_t* c) {
    const mojo8_dmc_play_t* p = &c->play;
    mojo8_put_u16(out, p->timer_period);
    mojo8_put_u64(out, p->sample_offset);
    mojo8_put_u64(out, p->sample_length);
    mojo8_put_bool(out, p->loop);
    mojo8_put_bool(out, p->irq_enabled);
    mojo8_put_u8(out, (uint8_t)p->pan);

    mojo8_put_u8(out, (uint8_t)c->pan);
    mojo8_put_u32(out, c->timer);
    mojo8_put_u64(out, c->position);
    mojo8_put_u8(out, c->bit);
    mojo8_put_u8(out, c->shift);
    mojo8_put_u8(out, c->level);
    mojo8_put_bool(out, c->active);
    mojo8_put_bool(out, c->finish_pending);
}

/* `muted` is a host setting, so it is left out on purpose. */
static void mojo8_write_audio(uint8_t** out, const mojo8_context_t* ctx) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;
    const mojo8_audio_state_t* a = &ctx->audio;

    mojo8_put_u32(out, a->cycle_accum);
    mojo8_put_u32(out, a->frame_accum);
    mojo8_put_u8(out, a->frame_step);
    for (size_t i = 0U; i < MOJO8_AUDIO_MAX_BUSES; ++i) {
        mojo8_put_u64(out, (uint64_t)a->filter[i].hp_in);
        mojo8_put_u64(out, (uint64_t)a->filter[i].hp_out);
        mojo8_put_u64(out, (uint64_t)a->filter[i].lp_in);
        mojo8_put_u64(out, (uint64_t)a->filter[i].lp_out);
    }

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_write_pulse(out, &a->pulse[i]);
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_write_triangle(out, &a->triangle[i]);
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_write_noise(out, &a->noise[i]);
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        mojo8_write_dmc(out, &a->dmc[i]);
    }
    mojo8_put_bytes(out, a->dmc_memory, a->layout.dmc_memory_size);
}

mojo8_status_t mojo8_state_save(
    const mojo8_context_t* ctx,
    void* out_data,
    size_t out_size,
    size_t* out_written
) {
    if (ctx == NULL || out_data == NULL || ctx->video.rendering || ctx->audio.rendering) {
        return MOJO8_ERR_INVALID_ARG;
    }
    const size_t total_size = mojo8_state_size(ctx);
    if (out_size < total_size) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    uint8_t* const data = (uint8_t*)out_data;
    uint8_t* out = data;
    mojo8_put_bytes(&out, mojo8_state_magic, MOJO8_STATE_MAGIC_SIZE);
    mojo8_put_u32(&out, MOJO8_STATE_VERSION);
    mojo8_put_u64(&out, total_size);
    mojo8_put_u32(&out, 0U); /* The CRC, filled in below. */

    mojo8_write_config(&out, &ctx->config);
    mojo8_put_u64(&out, ctx->frame_count);
    mojo8_write_video(&out, ctx);
    mojo8_write_audio(&out, ctx);

    out = data + MOJO8_STATE_CRC_OFFSET;
    mojo8_put_u32(&out, mojo8_state_crc(data, total_size));

    if (out_written != NULL) {
        *out_written = total_size;
    }
    return MOJO8_OK;
}

/* ---- Reader ---- */

/*
 * A cursor over data whose length was checked beforehand. `ok` turns false at the first invalid
 * value and stays false; reading simply continues, so callers check it once at the end.
 */
typedef struct mojo8_reader {
    const uint8_t* in;
    bool ok;
} mojo8_reader_t;

static void mojo8_require(mojo8_reader_t* r, bool condition) {
    r->ok = r->ok && condition;
}

static uint8_t mojo8_get_u8(mojo8_reader_t* r) {
    return *r->in++;
}

static bool mojo8_get_bool(mojo8_reader_t* r) {
    const uint8_t value = mojo8_get_u8(r);
    mojo8_require(r, value <= 1U);
    return value != 0U;
}

/*
 * Reads an enum whose values are 0..`last`. An invalid value never reaches the enum type, because
 * converting one is undefined behavior in C++.
 */
static uint8_t mojo8_get_enum(mojo8_reader_t* r, uint8_t last) {
    const uint8_t value = mojo8_get_u8(r);
    mojo8_require(r, value <= last);
    return value <= last ? value : (uint8_t)0U;
}

static uint16_t mojo8_get_u16(mojo8_reader_t* r) {
    const uint32_t low = mojo8_get_u8(r);
    const uint32_t high = mojo8_get_u8(r);
    return (uint16_t)(low | (high << 8U));
}

static uint32_t mojo8_get_u32(mojo8_reader_t* r) {
    const uint32_t low = mojo8_get_u16(r);
    const uint32_t high = mojo8_get_u16(r);
    return low | (high << 16U);
}

static uint64_t mojo8_get_u64(mojo8_reader_t* r) {
    const uint64_t low = mojo8_get_u32(r);
    const uint64_t high = mojo8_get_u32(r);
    return low | (high << 32U);
}

/* Two's complement decoding without implementation-defined conversions. */
static int32_t mojo8_get_i32(mojo8_reader_t* r) {
    const uint32_t value = mojo8_get_u32(r);
    return value <= INT32_MAX ? (int32_t)value : -(int32_t)(UINT32_MAX - value) - 1;
}

static int64_t mojo8_get_i64(mojo8_reader_t* r) {
    const uint64_t value = mojo8_get_u64(r);
    return value <= INT64_MAX ? (int64_t)value : -(int64_t)(UINT64_MAX - value) - 1;
}

/* Rejects values that a 32-bit size_t cannot hold. */
static size_t mojo8_get_size(mojo8_reader_t* r) {
    const uint64_t value = mojo8_get_u64(r);
    const size_t size = (size_t)value;
    mojo8_require(r, (uint64_t)size == value);
    return size;
}

/*
 * The mojo8_read_*() functions decode and validate one part of the payload. They store it in the
 * context only if `apply` is true, so the same code serves the dry run and the actual load.
 */

/* Reads `count` bytes that must all be below `limit`. The dry run has checked applied ones. */
static void mojo8_read_bytes(
    mojo8_reader_t* r,
    uint8_t* dest,
    size_t count,
    uint16_t limit,
    bool apply
) {
    if (count == 0U) {
        return;
    }
    if (apply) {
        memcpy(dest, r->in, count);
    } else {
        mojo8_require(r, mojo8_all_below(r->in, count, limit));
    }
    r->in += count;
}

static void mojo8_read_video(mojo8_reader_t* r, mojo8_context_t* ctx, bool apply) {
    const mojo8_video_config_t* cfg = &ctx->config.video;

    /* Starting from a copy keeps the layout, the buffers, and the `rendering` flag. */
    mojo8_video_state_t v = ctx->video;
    v.bg_scroll_x = mojo8_get_u32(r);
    v.bg_scroll_y = mojo8_get_u32(r);
    v.sprite_offset_x = mojo8_get_i32(r);
    v.sprite_offset_y = mojo8_get_i32(r);
    v.mirroring = (mojo8_mirroring_t)mojo8_get_enum(r, MOJO8_MIRROR_FOUR_SCREEN);
    v.sprite_mode = (mojo8_sprite_mode_t)mojo8_get_enum(r, MOJO8_SPRITE_MODE_8X16);
    v.backdrop_color = mojo8_get_u8(r);
    v.bg_pattern_table = mojo8_get_u8(r);
    v.obj_pattern_table = mojo8_get_u8(r);
    v.mask.show_bg = mojo8_get_bool(r);
    v.mask.show_sprites = mojo8_get_bool(r);
    v.mask.clip_bg_left = mojo8_get_bool(r);
    v.mask.clip_sprites_left = mojo8_get_bool(r);
    v.status.sprite_0_hit = mojo8_get_bool(r);
    v.status.sprite_overflow = mojo8_get_bool(r);

    if (cfg->width == 0U) {
        /* Audio-only: no setter can change a register, so all still have their reset values. */
        mojo8_require(r, v.bg_scroll_x == 0U && v.bg_scroll_y == 0U);
        mojo8_require(r, v.sprite_offset_x == 0 && v.sprite_offset_y == 0);
        mojo8_require(r, v.mirroring == MOJO8_MIRROR_SINGLE);
        mojo8_require(r, v.sprite_mode == MOJO8_SPRITE_MODE_8X8);
        mojo8_require(r, v.backdrop_color == 0U);
        mojo8_require(r, v.bg_pattern_table == 0U && v.obj_pattern_table == 0U);
        mojo8_require(r, !v.mask.show_bg && !v.mask.show_sprites);
        mojo8_require(r, !v.mask.clip_bg_left && !v.mask.clip_sprites_left);
        mojo8_require(r, !v.status.sprite_0_hit && !v.status.sprite_overflow);
    } else {
        mojo8_require(r, mojo8_mirroring_check(cfg, v.mirroring) == MOJO8_OK);
        mojo8_require(
            r, v.sprite_mode == MOJO8_SPRITE_MODE_8X8 || v.sprite_mode == MOJO8_SPRITE_MODE_8X16
        );
        mojo8_require(r, v.backdrop_color < cfg->palette_size);
        mojo8_require(r, v.bg_pattern_table < cfg->pattern_table_count);
        mojo8_require(r, v.obj_pattern_table < cfg->pattern_table_count);
    }
    if (apply) {
        ctx->video = v;
    }

    mojo8_read_bytes(r, v.patterns, v.layout.patterns_size, cfg->colors_per_palette, apply);
    const size_t tile_count = v.layout.nametable_tiles * cfg->nametable_count;
    for (size_t i = 0U; i < tile_count; ++i) {
        const uint16_t tile = mojo8_get_u16(r);
        mojo8_require(r, tile < cfg->tiles_per_pattern_table);
        if (apply) {
            v.tiles[i] = tile;
        }
    }
    mojo8_read_bytes(r, v.blocks, v.layout.blocks_size, cfg->bg_palette_count, apply);
    mojo8_read_bytes(r, v.bg_palettes, v.layout.bg_palettes_size, cfg->palette_size, apply);
    mojo8_read_bytes(r, v.obj_palettes, v.layout.obj_palettes_size, cfg->palette_size, apply);
    for (size_t i = 0U; i < cfg->max_sprites; ++i) {
        mojo8_sprite_t sprite;
        sprite.x = mojo8_get_u16(r);
        sprite.y = mojo8_get_u16(r);
        sprite.tile_index = mojo8_get_u16(r);
        sprite.palette = mojo8_get_u8(r);
        sprite.flags = mojo8_get_u8(r);
        mojo8_require(r, mojo8_sprite_check(cfg, &sprite) == MOJO8_OK);
        if (apply) {
            v.sprites[i] = sprite;
        }
    }
}

static void mojo8_read_envelope_params(mojo8_reader_t* r, mojo8_audio_envelope_t* envelope) {
    envelope->constant_volume = mojo8_get_bool(r);
    envelope->loop = mojo8_get_bool(r);
    envelope->volume_or_period = mojo8_get_u8(r);
    envelope->restart = mojo8_get_bool(r);
}

static void mojo8_read_envelope_state(mojo8_reader_t* r, mojo8_envelope_state_t* envelope) {
    envelope->start = mojo8_get_bool(r);
    envelope->divider = mojo8_get_u8(r);
    envelope->decay = mojo8_get_u8(r);
    mojo8_require(r, envelope->divider <= MOJO8_MAX_VOLUME && envelope->decay <= MOJO8_MAX_VOLUME);
}

/*
 * Between render calls, a running timer has always counted at least one cycle down from the period
 * it was loaded with, so it stays below the largest period of its channel type. It can exceed the
 * current period, which may have changed since.
 */

static void mojo8_read_pulse(mojo8_reader_t* r, mojo8_pulse_channel_t* c) {
    mojo8_pulse_params_t* p = &c->params;
    p->enabled = mojo8_get_bool(r);
    p->timer_period = mojo8_get_u16(r);
    p->duty = (mojo8_pulse_duty_t)mojo8_get_enum(r, MOJO8_DUTY_75);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    mojo8_read_envelope_params(r, &p->envelope);
    p->sweep.enabled = mojo8_get_bool(r);
    p->sweep.period = mojo8_get_u8(r);
    p->sweep.negate = mojo8_get_bool(r);
    p->sweep.shift = mojo8_get_u8(r);
    p->sweep.ones_complement = mojo8_get_bool(r);
    p->sweep.reload = mojo8_get_bool(r);
    p->length_enabled = mojo8_get_bool(r);
    p->length_counter = mojo8_get_u8(r);
    p->reload_length = mojo8_get_bool(r);
    p->reset_phase = mojo8_get_bool(r);
    mojo8_require(r, mojo8_pulse_params_check(p) == MOJO8_OK);

    mojo8_read_envelope_state(r, &c->envelope);
    c->timer = mojo8_get_u32(r);
    c->step = mojo8_get_u8(r);
    c->length = mojo8_get_u8(r);
    c->sweep_divider = mojo8_get_u8(r);
    c->sweep_reload = mojo8_get_bool(r);
    mojo8_require(r, c->timer < 2U * (MOJO8_AUDIO_MAX_TIMER_11BIT + 1U));
    mojo8_require(r, c->step < 8U);
    mojo8_require(r, p->enabled || c->length == 0U);
    mojo8_require(r, c->sweep_divider <= 7U);
}

static void mojo8_read_triangle(mojo8_reader_t* r, mojo8_triangle_channel_t* c) {
    mojo8_triangle_params_t* p = &c->params;
    p->enabled = mojo8_get_bool(r);
    p->timer_period = mojo8_get_u16(r);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    p->linear_enabled = mojo8_get_bool(r);
    p->control_flag = mojo8_get_bool(r);
    p->linear_reload = mojo8_get_u8(r);
    p->reload_linear = mojo8_get_bool(r);
    p->length_enabled = mojo8_get_bool(r);
    p->length_counter = mojo8_get_u8(r);
    p->reload_length = mojo8_get_bool(r);
    mojo8_require(r, mojo8_triangle_params_check(p) == MOJO8_OK);

    c->timer = mojo8_get_u32(r);
    c->step = mojo8_get_u8(r);
    c->length = mojo8_get_u8(r);
    c->linear = mojo8_get_u8(r);
    c->linear_reload_flag = mojo8_get_bool(r);
    mojo8_require(r, c->timer < MOJO8_AUDIO_MAX_TIMER_11BIT + 1U);
    mojo8_require(r, c->step < 32U);
    mojo8_require(r, p->enabled || c->length == 0U);
    mojo8_require(r, c->linear <= MOJO8_MAX_LINEAR_RELOAD);
}

static void mojo8_read_noise(mojo8_reader_t* r, mojo8_noise_channel_t* c) {
    mojo8_noise_params_t* p = &c->params;
    p->enabled = mojo8_get_bool(r);
    p->timer_period = mojo8_get_u16(r);
    p->mode = (mojo8_noise_mode_t)mojo8_get_enum(r, MOJO8_NOISE_SHORT);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    mojo8_read_envelope_params(r, &p->envelope);
    p->length_enabled = mojo8_get_bool(r);
    p->length_counter = mojo8_get_u8(r);
    p->reload_length = mojo8_get_bool(r);

    mojo8_read_envelope_state(r, &c->envelope);
    c->timer = mojo8_get_u32(r);
    c->lfsr = mojo8_get_u16(r);
    c->length = mojo8_get_u8(r);
    mojo8_require(r, c->timer < UINT16_MAX);
    mojo8_require(r, c->lfsr != 0U && c->lfsr <= 0x7FFFU);
    mojo8_require(r, p->enabled || c->length == 0U);

    if (p->timer_period == 0U) {
        /* Not written since the last reset, so every field still has its reset value. */
        mojo8_require(r, !p->enabled && p->mode == MOJO8_NOISE_LONG && p->pan == MOJO8_PAN_CENTER);
        mojo8_require(r, !p->envelope.constant_volume && !p->envelope.loop);
        mojo8_require(r, p->envelope.volume_or_period == 0U && !p->envelope.restart);
        mojo8_require(r, !p->length_enabled && p->length_counter == 0U && !p->reload_length);
        mojo8_require(r, !c->envelope.start && c->envelope.divider == 0U);
        mojo8_require(r, c->envelope.decay == 0U && c->timer == 0U && c->lfsr == 1U);
    } else {
        mojo8_require(r, mojo8_noise_params_check(p) == MOJO8_OK);
    }
}

static void mojo8_read_dmc(mojo8_reader_t* r, mojo8_dmc_channel_t* c, size_t memory_size) {
    mojo8_dmc_play_t* p = &c->play;
    p->timer_period = mojo8_get_u16(r);
    p->sample_offset = mojo8_get_size(r);
    p->sample_length = mojo8_get_size(r);
    p->loop = mojo8_get_bool(r);
    p->irq_enabled = mojo8_get_bool(r);
    p->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);

    c->pan = (mojo8_audio_pan_t)mojo8_get_enum(r, MOJO8_PAN_OFF);
    c->timer = mojo8_get_u32(r);
    c->position = mojo8_get_size(r);
    c->bit = mojo8_get_u8(r);
    c->shift = mojo8_get_u8(r);
    c->level = mojo8_get_u8(r);
    c->active = mojo8_get_bool(r);
    c->finish_pending = mojo8_get_bool(r);
    mojo8_require(r, mojo8_pan_is_valid(c->pan));
    mojo8_require(r, c->bit < 8U);
    mojo8_require(r, c->level <= MOJO8_AUDIO_MAX_DMC_LEVEL);
    mojo8_require(r, !c->finish_pending); /* Rendering never returns with a pending callback. */

    if (p->timer_period == 0U) {
        /* No sample was started since the last reset. */
        mojo8_require(r, p->sample_offset == 0U && p->sample_length == 0U);
        mojo8_require(r, !p->loop && !p->irq_enabled && p->pan == MOJO8_PAN_CENTER);
        mojo8_require(r, c->timer == 0U && c->position == 0U && c->bit == 0U && c->shift == 0U);
        mojo8_require(r, !c->active);
    } else {
        /* Starting a sample is the only way to change the period, and it resets the timer. */
        mojo8_require(r, mojo8_dmc_play_check(p, memory_size) == MOJO8_OK);
        mojo8_require(r, c->timer < p->timer_period);
        mojo8_require(r, c->position < p->sample_length);
    }
}

/*
 * Accepts exactly those histories that satisfy a closed invariant: it holds after a reset, and
 * mojo8_filter_run() preserves it for every mixer output. A loaded state therefore stays loadable
 * however long it runs, and the 64-bit filter arithmetic cannot overflow. docs/state-spec.md
 * derives the bounds. They need no rounding tolerance because the filter rounds toward zero.
 *
 * The ranges are checked first so that the products below fit in 64 bits.
 */
static bool mojo8_filter_state_is_valid(
    const mojo8_audio_state_t* a,
    const mojo8_filter_state_t* f,
    bool in_use
) {
    if (!in_use) {
        return f->hp_in == 0 && f->hp_out == 0 && f->lp_in == 0 && f->lp_out == 0;
    }

    const int64_t one = INT64_C(1) << MOJO8_COEFF_SHIFT;
    const int64_t peak = (int64_t)MOJO8_MAX_OUTPUT * MOJO8_FILTER_SCALE;
    if (f->hp_in < 0 || f->hp_in > peak || f->hp_in % MOJO8_FILTER_SCALE != 0 ||
        f->hp_out < -peak || f->hp_out > peak || f->lp_in != f->hp_out ||
        f->lp_out < -2 * peak || f->lp_out > 2 * peak) {
        return false;
    }

    /* What remains of each output without the contribution of the latest input. */
    const int64_t hp_rest = one * f->hp_out - a->high_pass.gain * f->hp_in;
    const int64_t lp_rest = one * f->lp_out - a->low_pass.gain * f->lp_in;
    const int64_t lp_gain = a->low_pass.gain;
    const int64_t lp_limit = (lp_gain > one - lp_gain ? lp_gain : one - lp_gain) * peak;
    return hp_rest >= -a->high_pass.gain * peak && hp_rest <= 0 && lp_rest >= -lp_limit &&
           lp_rest <= lp_limit;
}

static void mojo8_read_audio(mojo8_reader_t* r, mojo8_context_t* ctx, bool apply) {
    const mojo8_audio_config_t* cfg = &ctx->config.audio;

    /* Starting from a copy keeps everything that is not serialized, such as `muted`. */
    mojo8_audio_state_t a = ctx->audio;
    a.cycle_accum = mojo8_get_u32(r);
    a.frame_accum = mojo8_get_u32(r);
    a.frame_step = mojo8_get_u8(r);
    mojo8_require(r, a.cycle_accum < cfg->sample_rate);
    if (cfg->frame_seq_mode == MOJO8_AUDIO_FRAME_SEQ_OFF) {
        mojo8_require(r, a.frame_accum == 0U && a.frame_step == 0U);
    } else {
        const uint8_t steps = cfg->frame_seq_mode == MOJO8_AUDIO_FRAME_SEQ_5_STEP ? 5U : 4U;
        mojo8_require(r, a.frame_accum < cfg->clock_hz && a.frame_step < steps);
    }
    for (size_t i = 0U; i < MOJO8_AUDIO_MAX_BUSES; ++i) {
        a.filter[i].hp_in = mojo8_get_i64(r);
        a.filter[i].hp_out = mojo8_get_i64(r);
        a.filter[i].lp_in = mojo8_get_i64(r);
        a.filter[i].lp_out = mojo8_get_i64(r);
        const bool in_use = cfg->enable_filter && i < cfg->output_channels;
        mojo8_require(r, mojo8_filter_state_is_valid(&a, &a.filter[i], in_use));
    }
    if (apply) {
        ctx->audio = a;
    }

    for (size_t i = 0U; i < cfg->pulse_channels; ++i) {
        mojo8_pulse_channel_t channel;
        mojo8_read_pulse(r, &channel);
        if (apply) {
            a.pulse[i] = channel;
        }
    }
    for (size_t i = 0U; i < cfg->triangle_channels; ++i) {
        mojo8_triangle_channel_t channel;
        mojo8_read_triangle(r, &channel);
        if (apply) {
            a.triangle[i] = channel;
        }
    }
    for (size_t i = 0U; i < cfg->noise_channels; ++i) {
        mojo8_noise_channel_t channel;
        mojo8_read_noise(r, &channel);
        if (apply) {
            a.noise[i] = channel;
        }
    }
    for (size_t i = 0U; i < cfg->dmc_channels; ++i) {
        mojo8_dmc_channel_t channel;
        mojo8_read_dmc(r, &channel, a.layout.dmc_memory_size);
        if (apply) {
            a.dmc[i] = channel;
        }
    }
    mojo8_read_bytes(r, a.dmc_memory, a.layout.dmc_memory_size, UINT8_MAX + 1U, apply);
}

/* Returns whether the payload is valid. Writes to `ctx` only if `apply` is true. */
static bool mojo8_read_payload(const uint8_t* payload, mojo8_context_t* ctx, bool apply) {
    mojo8_reader_t r;
    r.in = payload;
    r.ok = true;
    const uint64_t frame_count = mojo8_get_u64(&r);
    if (apply) {
        ctx->frame_count = frame_count;
    }
    mojo8_read_video(&r, ctx, apply);
    mojo8_read_audio(&r, ctx, apply);
    return r.ok;
}

mojo8_status_t mojo8_state_load(
    mojo8_context_t* ctx,
    const void* data,
    size_t size
) {
    if (ctx == NULL || data == NULL || ctx->video.rendering || ctx->audio.rendering) {
        return MOJO8_ERR_INVALID_ARG;
    }

    /* A wrong magic is reported even if the rest of the header is missing. */
    const uint8_t* const bytes = (const uint8_t*)data;
    if (size < MOJO8_STATE_MAGIC_SIZE) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }
    if (memcmp(bytes, mojo8_state_magic, MOJO8_STATE_MAGIC_SIZE) != 0) {
        return MOJO8_ERR_INVALID_STATE;
    }
    if (size < MOJO8_STATE_HEADER_SIZE) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }

    mojo8_reader_t header;
    header.in = bytes + MOJO8_STATE_MAGIC_SIZE;
    header.ok = true;
    const uint32_t version = mojo8_get_u32(&header);
    const uint64_t total_size = mojo8_get_u64(&header);
    const uint32_t crc = mojo8_get_u32(&header);
    if (version != MOJO8_STATE_VERSION) {
        return MOJO8_ERR_UNSUPPORTED_VERSION;
    }
    if (total_size < MOJO8_STATE_HEADER_SIZE) {
        return MOJO8_ERR_INVALID_STATE;
    }
    if (size < total_size) {
        return MOJO8_ERR_BUFFER_TOO_SMALL;
    }
    if (crc != mojo8_state_crc(bytes, (size_t)total_size)) {
        return MOJO8_ERR_INVALID_STATE;
    }

    /* Checking the size first guarantees that the config and the payload are fully present. */
    if (total_size != mojo8_state_size(ctx)) {
        return MOJO8_ERR_CONFIG_MISMATCH;
    }
    uint8_t config[MOJO8_STATE_CONFIG_SIZE];
    uint8_t* config_end = config;
    mojo8_write_config(&config_end, &ctx->config);
    if (memcmp(bytes + MOJO8_STATE_HEADER_SIZE, config, sizeof(config)) != 0) {
        return MOJO8_ERR_CONFIG_MISMATCH;
    }

    const uint8_t* payload = bytes + MOJO8_STATE_HEADER_SIZE + MOJO8_STATE_CONFIG_SIZE;
    /*
     * For atomicity, validation must depend only on the unchanged input, the config and constants
     * derived from it. The apply pass must have no new failure conditions once writes begin.
     */
    if (!mojo8_read_payload(payload, ctx, false)) {
        return MOJO8_ERR_INVALID_STATE;
    }
    (void)mojo8_read_payload(payload, ctx, true);
    return MOJO8_OK;
}
