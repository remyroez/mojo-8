#pragma once

/*
 * Side-scrolling demo scene drawn entirely by the MOJO-8 PPU.
 *
 * The host only writes pattern tables, palettes, nametables, OAM, and scroll registers. The world
 * is built from 16x16 "metatiles" (2x2 tiles), so it lines up with 16x16 attribute cells.
 */

#include "presets.hpp"

#include "mojo8/mojo8.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string_view>
#include <vector>

namespace sandbox {

/*
 * All art uses three colors ('1' to '3'; '.' is transparent) from one of four "ramps". How a ramp
 * reaches the screen depends on the hardware:
 *   - several sub-palettes (Console-8): one ramp per sub-palette, chosen by the block table or OAM
 *   - one 16-color palette (Master-8): all ramps share it, and the pattern pixels pick the ramp
 *   - 4 shades (Handheld-8): fewer sub-palettes than ramps, so ramps collapse onto them
 */
inline constexpr size_t k_ramp_count = 4U;
using Ramp = std::array<uint8_t, 3>;

enum BgRamp : uint8_t { RampSky, RampGround, RampGreen, RampHud };
enum ObjRamp : uint8_t { RampHero, RampGold, RampSlime, RampGhost };

/* Master palette indices for one preset. */
struct Theme {
    std::array<Ramp, k_ramp_count> bg;
    std::array<Ramp, k_ramp_count> obj;
    std::array<uint8_t, 4> sky;     /* Backdrop bands, top to horizon. */
    std::array<uint8_t, 4> twinkle; /* Star color cycle. */
};

inline constexpr Theme k_console8_theme = {
    .bg = {{{0x30U, 0x31U, 0x30U}, {0x07U, 0x17U, 0x27U}, {0x0AU, 0x1AU, 0x2AU},
            {0x0FU, 0x27U, 0x30U}}},
    .obj = {{{0x0FU, 0x16U, 0x36U}, {0x07U, 0x27U, 0x37U}, {0x0FU, 0x2AU, 0x30U},
             {0x04U, 0x24U, 0x30U}}},
    .sky = {0x0CU, 0x01U, 0x11U, 0x21U},
    .twinkle = {0x30U, 0x31U, 0x21U, 0x31U},
};

inline constexpr Theme k_handheld8_theme = {
    .bg = {{{0U, 1U, 2U}, {0U, 1U, 2U}, {0U, 1U, 2U}, {0U, 1U, 2U}}},
    .obj = {{{0U, 1U, 3U}, {0U, 2U, 3U}, {0U, 1U, 3U}, {0U, 2U, 3U}}},
    .sky = {3U, 3U, 3U, 3U},
    .twinkle = {0U, 0U, 0U, 0U},
};

inline constexpr Theme k_master8_theme = {
    .bg = {{{0x3FU, 0x3EU, 0x3FU}, {0x01U, 0x06U, 0x0BU}, {0x04U, 0x08U, 0x1DU},
            {0x00U, 0x0BU, 0x3FU}}},
    .obj = {{{0x00U, 0x03U, 0x2FU}, {0x01U, 0x0BU, 0x1FU}, {0x04U, 0x0CU, 0x3FU},
             {0x10U, 0x32U, 0x3FU}}},
    .sky = {0x10U, 0x20U, 0x34U, 0x38U},
    .twinkle = {0x3FU, 0x3EU, 0x38U, 0x3EU},
};

/* ---- Art ---- */

using Art = std::span<const std::string_view>;

namespace art {

inline constexpr std::array<std::string_view, 8> star_small = {
    "........", "........", "........", "...1....",
    "........", "........", "........", "........",
};
inline constexpr std::array<std::string_view, 8> star_big = {
    "...1....", "...1....", "..111...", "1111111.",
    "..111...", "...1....", "...1....", "........",
};
inline constexpr std::array<std::string_view, 16> cloud_half = {
    "................", "................", "...........33333", ".........3333333",
    "........33333333", "......3333333333", "....333333333333", "...3333333333333",
    "..33333333333333", "..33333333333333", ".333333333333333", ".333333333333333",
    "..33333333333222", "...2233322222222", ".....222...22222", "................",
};
inline constexpr std::array<std::string_view, 8> brick = {
    "33333331", "32222221", "32222221", "11111111",
    "33313333", "22213222", "22213222", "11111111",
};
inline constexpr std::array<std::string_view, 16> gem_block = {
    "1111111111111111", "1333333333333331", "1322222222222221", "1321222222221221",
    "1322222112222221", "1322221331222221", "1322213333122221", "1322133333312221",
    "1322133333312221", "1322213333122221", "1322221331222221", "1322222112222221",
    "1321222222221221", "1322222222222221", "1322222222222221", "1111111111111111",
};
inline constexpr std::array<std::string_view, 8> ground_top = {
    "3333333333333333", "3323332333233323", "2322232223222322", "2222222222222222",
    "2212222222212222", "2222221222222222", "1222222222221222", "2222222212222222",
};
inline constexpr std::array<std::string_view, 8> ground_fill = {
    "2222222222222222", "2212222222222122", "2222222122222222", "2222222222222222",
    "2222122222212222", "2222222222222222", "1222222221222222", "2222222222222212",
};
inline constexpr std::array<std::string_view, 8> pipe_top = {
    "1111111111111111", "1233322222221121", "1233322222221121", "1233322222221121",
    "1233322222221121", "1233322222221121", "1233322222221121", "1111111111111111",
};
inline constexpr std::array<std::string_view, 8> pipe_body = {
    ".12332222221121.", ".12332222221121.", ".12332222221121.", ".12332222221121.",
    ".12332222221121.", ".12332222221121.", ".12332222221121.", ".12332222221121.",
};
inline constexpr std::array<std::string_view, 16> bush_half = {
    "................", "................", "................", "................",
    "................", "................", "............1111", "..........113333",
    ".........1333222", "......1113322222", "....113332222222", "...1333222222222",
    "..13322222222222", ".133222222222122", ".132222212222222", "1322222222222222",
};
inline constexpr std::array<std::string_view, 8> hud_fill = {
    "11111111", "11111111", "11111111", "11111111",
    "11111111", "11111111", "11111111", "11111111",
};
inline constexpr std::array<std::string_view, 8> hud_border = {
    "11111111", "11111111", "11111111", "33333333",
    "22222222", "11111111", "11111111", "11111111",
};

inline constexpr std::array<std::string_view, 16> hero = {
    ".......11.......", ".......13.......", "....11111111....", "...1222222221...",
    "...1223322331...", "...1223122311...", "...1222222221...", "....11111111....",
    "..111222222111..", ".12112222221121.", ".12112333321121.", "..1.12222221.1..",
    "....11111111....", "....121..121....", "....121..121....", "...1111..1111...",
};
/* Second walk frame: replaces the bottom half of `hero`. */
inline constexpr std::array<std::string_view, 8> hero_stride = {
    "..111222222111..", ".12112222221121.", ".12112333321121.", "..1.12222221.1..",
    "....11111111....", "...121....121...", "..121......121..", ".1111......1111.",
};
/* Symmetric sprites store one half (or quarter) and rely on hardware H/V flip. */
inline constexpr std::array<std::string_view, 8> gem_quarter = {
    "......11", ".....133", "....1333", "...13322",
    "..133222", ".1332222", "13322222", "13322222",
};
inline constexpr std::array<std::string_view, 16> ghost_half = {
    "....1111", "..112222", ".1222222", ".1223322", "12223122", "12223322", "12222222", "12222222",
    "12222222", "12222211", "12222222", "12222222", "12222222", "12212221", "1211.121", ".1....1.",
};
inline constexpr std::array<std::string_view, 8> slime_half = {
    "........", "....1111", "..112222", ".1222332",
    ".1223122", "12222222", "12222222", "11111111",
};
inline constexpr std::array<std::string_view, 8> slime_squash_half = {
    "........", "........", "........", "...11111",
    ".1122332", "12223122", "12222222", "11111111",
};
inline constexpr std::array<std::string_view, 8> coin = {
    "..1111..", ".132221.", "13222221", "13211221",
    "13211221", "12222221", ".122221.", "..1111..",
};

/* 1bpp HUD font. */
struct Glyph {
    char ch;
    std::array<uint8_t, 7> rows;
};
inline constexpr std::array<Glyph, 16> font = {{
    {'0', {0x38, 0x44, 0x4C, 0x54, 0x64, 0x44, 0x38}},
    {'1', {0x10, 0x30, 0x10, 0x10, 0x10, 0x10, 0x38}},
    {'2', {0x38, 0x44, 0x04, 0x08, 0x10, 0x20, 0x7C}},
    {'3', {0x7C, 0x08, 0x10, 0x08, 0x04, 0x44, 0x38}},
    {'4', {0x08, 0x18, 0x28, 0x48, 0x7C, 0x08, 0x08}},
    {'5', {0x7C, 0x40, 0x78, 0x04, 0x04, 0x44, 0x38}},
    {'6', {0x18, 0x20, 0x40, 0x78, 0x44, 0x44, 0x38}},
    {'7', {0x7C, 0x04, 0x08, 0x10, 0x20, 0x20, 0x20}},
    {'8', {0x38, 0x44, 0x44, 0x38, 0x44, 0x44, 0x38}},
    {'9', {0x38, 0x44, 0x44, 0x3C, 0x04, 0x08, 0x30}},
    {'M', {0x44, 0x6C, 0x54, 0x54, 0x44, 0x44, 0x44}},
    {'O', {0x38, 0x44, 0x44, 0x44, 0x44, 0x44, 0x38}},
    {'J', {0x1C, 0x08, 0x08, 0x08, 0x08, 0x48, 0x30}},
    {'V', {0x44, 0x44, 0x44, 0x44, 0x44, 0x28, 0x10}},
    {'F', {0x7C, 0x40, 0x40, 0x78, 0x40, 0x40, 0x40}},
    {'-', {0x00, 0x00, 0x00, 0x7C, 0x00, 0x00, 0x00}},
}};

}  // namespace art

/* BG tile numbers. Larger art occupies consecutive tiles in row-major order. */
enum BgTile : uint16_t {
    TileBlank = 0,
    TileStarSmall = 1,
    TileStarBig = 2,
    TileBrick = 3,
    TileCloudL = 4,
    TileCloudR = 8,
    TileGemBlock = 12,
    TileGroundTop = 16,
    TileGroundFill = 18,
    TilePipeTop = 20,
    TilePipeBody = 22,
    TileBushL = 24,
    TileBushR = 28,
    TileHudFill = 32,
    TileHudBorder = 33,
    TileFont = 40,
};

/* OBJ tile numbers, relative to the start of the sprite tiles. */
enum ObjTile : uint16_t {
    ObjHero = 0,
    ObjHeroStride = 4,
    ObjGem = 6,
    ObjGhost = 7,
    ObjSlime = 9,
    ObjSlimeSquash = 10,
    ObjCoin = 11,
    ObjBankSize = 16,
};

/* ---- Scene ---- */

class DemoScene {
public:
    /* Uploads all VRAM contents for a freshly created context. */
    bool load(mojo8_context_t* ctx, PresetId id, const SandboxPreset& preset) {
        video_ = preset.config.video;
        offset_x_ = preset.sprite_offset_x;
        offset_y_ = preset.sprite_offset_y;
        scroll_x_ = 0U;
        ok_ = true;

        switch (id) {
        case PresetId::Console8:
            theme_ = &k_console8_theme;
            break;
        case PresetId::Handheld8:
            theme_ = &k_handheld8_theme;
            break;
        case PresetId::Master8:
            theme_ = &k_master8_theme;
            break;
        }

        /* Sprites get their own pattern table when there is one, as on the NES. */
        const bool two_tables = video_.pattern_table_count > 1U;
        obj_table_ = two_tables ? 1U : 0U;
        obj_first_tile_ = two_tables ? 0U : 128U;
        packed_ramps_ = video_.colors_per_palette > 3U * k_ramp_count;

        meta_cols_ = video_.width / k_meta;
        ground_row_ = video_.height / k_meta - 2;
        platform_row_ = ground_row_ - 4;
        world_width_ = meta_cols_ * k_meta * (preset.mirroring == MOJO8_MIRROR_VERTICAL ? 2 : 1);

        check(mojo8_video_set_mirroring(ctx, preset.mirroring));
        check(mojo8_video_set_sprite_offset(ctx, offset_x_, offset_y_));
        check(mojo8_video_set_bg_pattern_table(ctx, 0U));
        check(mojo8_video_set_obj_pattern_table(ctx, obj_table_));

        /*
         * Without a negative sprite offset, OAM cannot place a sprite partly off the left edge.
         * Clipping the leftmost column hides the sudden disappearance, just like NES games do.
         */
        const mojo8_video_mask_t mask = {
            .show_bg = true,
            .show_sprites = true,
            .clip_bg_left = false,
            .clip_sprites_left = offset_x_ >= 0,
        };
        check(mojo8_video_set_mask(ctx, &mask));

        upload_bg_patterns(ctx);
        upload_obj_patterns(ctx);
        upload_palettes(ctx);
        build_backdrop_lines();
        const int nametables = world_width_ / static_cast<int>(video_.width);
        for (int nt = 0; nt < nametables; ++nt) {
            upload_nametable(ctx, static_cast<uint8_t>(nt));
        }
        return ok_;
    }

    /* Per-frame VRAM and OAM writes; call once before mojo8_video_render(). Never allocates. */
    void update(mojo8_context_t* ctx) {
        const uint64_t frame = mojo8_get_frame_count(ctx);
        sync(ctx);

        update_star_color(ctx, frame);
        update_hud(ctx, frame);
        update_sprites(ctx, static_cast<int>(frame % k_animation_period));
    }

    /*
     * Recomputes the scroll position on_scanline() uses, which lives in the host, without writing
     * to the context. update() includes it, so it only matters after mojo8_state_load().
     */
    void sync(const mojo8_context_t* ctx) {
        scroll_x_ = static_cast<uint32_t>(mojo8_get_frame_count(ctx));
    }

    /*
     * Raster effects: the status bar is fixed, the sky scrolls at quarter speed, and the
     * playfield scrolls at full speed. The backdrop color changes per line for the sky gradient.
     */
    static void on_scanline(mojo8_context_t* ctx, uint16_t scanline, void* user_data) {
        const DemoScene& scene = *static_cast<const DemoScene*>(user_data);
        const int y = scanline;
        if (y == 0) {
            mojo8_video_set_bg_scroll(ctx, 0U, 0U);
        } else if (y == k_hud_height) {
            mojo8_video_set_bg_scroll(ctx, scene.scroll_x_ / 4U, 0U);
        } else if (y == scene.platform_row_ * k_meta) {
            mojo8_video_set_bg_scroll(ctx, scene.scroll_x_, 0U);
        }
        mojo8_video_set_backdrop_color(ctx, scene.backdrop_lines_[scanline]);
    }

private:
    static constexpr int k_meta = 16;      /* Metatile size in pixels. */
    static constexpr int k_hud_height = 16;
    static constexpr int k_group = 8;      /* Scenery repeats every 8 metatiles. */
    static constexpr int k_pipe_col = 5;   /* Pipe column within a group. */
    static constexpr int k_animation_period = 1 << 20;

    struct Metatile {
        std::array<uint16_t, 4> tiles{}; /* Top-left, top-right, bottom-left, bottom-right. */
        uint8_t ramp = RampSky;
    };

    void check(mojo8_status_t status) {
        ok_ = ok_ && status == MOJO8_OK;
    }

    /* Triangle wave over [0, range] that advances one unit per step. */
    static int ping_pong(int step, int range) {
        const int phase = step % (2 * range);
        return phase < range ? phase : 2 * range - phase;
    }

    /* ---- Patterns and palettes ---- */

    uint8_t pattern_value(char c, uint8_t ramp) const {
        if (c == '.') {
            return 0U;
        }
        const int value = c - '0';
        return static_cast<uint8_t>(packed_ramps_ ? ramp * 3 + value : value);
    }

    /* Splits `art` into 8x8 tiles stored from `first_tile` on, optionally mirrored. */
    void upload_art(
        mojo8_context_t* ctx,
        uint8_t table,
        int first_tile,
        Art art,
        uint8_t ramp,
        bool mirror = false
    ) {
        const size_t cols = art[0].size() / 8U;
        const size_t rows = art.size() / 8U;
        for (size_t t = 0; t < cols * rows; ++t) {
            std::array<uint8_t, 64> pixels{};
            for (size_t i = 0; i < pixels.size(); ++i) {
                const std::string_view line = art[(t / cols) * 8U + i / 8U];
                const size_t x = (t % cols) * 8U + i % 8U;
                pixels[i] = pattern_value(line[mirror ? line.size() - 1U - x : x], ramp);
            }
            const auto tile = static_cast<uint16_t>(first_tile + static_cast<int>(t));
            check(mojo8_video_set_pattern_tile(ctx, table, tile, pixels.data(), pixels.size()));
        }
    }

    void upload_bg_patterns(mojo8_context_t* ctx) {
        upload_art(ctx, 0U, TileStarSmall, art::star_small, RampSky);
        upload_art(ctx, 0U, TileStarBig, art::star_big, RampSky);
        upload_art(ctx, 0U, TileCloudL, art::cloud_half, RampSky);
        upload_art(ctx, 0U, TileCloudR, art::cloud_half, RampSky, true);
        upload_art(ctx, 0U, TileBrick, art::brick, RampGround);
        upload_art(ctx, 0U, TileGemBlock, art::gem_block, RampGround);
        upload_art(ctx, 0U, TileGroundTop, art::ground_top, RampGround);
        upload_art(ctx, 0U, TileGroundFill, art::ground_fill, RampGround);
        upload_art(ctx, 0U, TilePipeTop, art::pipe_top, RampGreen);
        upload_art(ctx, 0U, TilePipeBody, art::pipe_body, RampGreen);
        upload_art(ctx, 0U, TileBushL, art::bush_half, RampGreen);
        upload_art(ctx, 0U, TileBushR, art::bush_half, RampGreen, true);
        upload_art(ctx, 0U, TileHudFill, art::hud_fill, RampHud);
        upload_art(ctx, 0U, TileHudBorder, art::hud_border, RampHud);

        for (size_t g = 0; g < art::font.size(); ++g) {
            std::array<uint8_t, 64> pixels{};
            for (size_t i = 0; i < pixels.size(); ++i) {
                const size_t row = i / 8U;
                const uint32_t bits = row == 0U ? 0U : art::font[g].rows[row - 1U];
                const bool lit = ((bits >> (7U - i % 8U)) & 1U) != 0U;
                pixels[i] = pattern_value(lit ? '3' : '1', RampHud);
            }
            const auto tile = static_cast<uint16_t>(TileFont + g);
            check(mojo8_video_set_pattern_tile(ctx, 0U, tile, pixels.data(), pixels.size()));
        }
    }

    void upload_obj_patterns(mojo8_context_t* ctx) {
        /* Packed ramps are part of the pixels, so each ramp needs its own copy of the tiles. */
        const size_t banks = packed_ramps_ ? k_ramp_count : 1U;
        for (size_t bank = 0; bank < banks; ++bank) {
            const auto ramp = static_cast<uint8_t>(bank);
            const int first = obj_first_tile_ + static_cast<int>(bank) * ObjBankSize;
            upload_art(ctx, obj_table_, first + ObjHero, art::hero, ramp);
            upload_art(ctx, obj_table_, first + ObjHeroStride, art::hero_stride, ramp);
            upload_art(ctx, obj_table_, first + ObjGem, art::gem_quarter, ramp);
            upload_art(ctx, obj_table_, first + ObjGhost, art::ghost_half, ramp);
            upload_art(ctx, obj_table_, first + ObjSlime, art::slime_half, ramp);
            upload_art(ctx, obj_table_, first + ObjSlimeSquash, art::slime_squash_half, ramp);
            upload_art(ctx, obj_table_, first + ObjCoin, art::coin, ramp);
        }
    }

    /* Room for any sub-palette; `video_.colors_per_palette` entries are used. */
    using PaletteColors = std::array<uint8_t, MOJO8_MAX_PALETTE_SIZE>;

    /* Lays out the ramps shown by sub-palette `index`. Entry 0 is never displayed. */
    PaletteColors make_palette(const std::array<Ramp, k_ramp_count>& ramps, size_t index) const {
        PaletteColors colors{};
        const size_t count = packed_ramps_ ? k_ramp_count : 1U;
        for (size_t r = 0; r < count; ++r) {
            const Ramp& ramp = ramps[(index + r) % k_ramp_count];
            std::copy(ramp.begin(), ramp.end(), colors.begin() + static_cast<int>(1U + r * 3U));
        }
        return colors;
    }

    void upload_palettes(mojo8_context_t* ctx) {
        for (uint8_t i = 0; i < video_.bg_palette_count; ++i) {
            const PaletteColors colors = make_palette(theme_->bg, i);
            check(mojo8_video_set_bg_palette(ctx, i, colors.data(), video_.colors_per_palette));
        }
        for (uint8_t i = 0; i < video_.obj_palette_count; ++i) {
            const PaletteColors colors = make_palette(theme_->obj, i);
            check(mojo8_video_set_obj_palette(ctx, i, colors.data(), video_.colors_per_palette));
        }
    }

    /* Stars twinkle by cycling one palette entry; no tile changes are needed. */
    void update_star_color(mojo8_context_t* ctx, uint64_t frame) {
        std::array<Ramp, k_ramp_count> ramps = theme_->bg;
        ramps[RampSky][0] = theme_->twinkle[(frame / 16U) % theme_->twinkle.size()];
        const PaletteColors colors = make_palette(ramps, 0U);
        mojo8_video_set_bg_palette(ctx, 0U, colors.data(), video_.colors_per_palette);
    }

    void build_backdrop_lines() {
        const int bands = static_cast<int>(theme_->sky.size());
        const int span = ground_row_ * k_meta - k_hud_height;
        backdrop_lines_.assign(video_.height, theme_->sky.back());
        for (int y = 0; y < k_hud_height + span; ++y) {
            const int sky_y = std::max(0, y - k_hud_height);
            /* Interleave lines around each boundary to soften it. */
            const int dither = (y % 2 == 0) ? 0 : span / (bands * 4);
            const int band = std::min(bands - 1, (sky_y + dither) * bands / span);
            backdrop_lines_[static_cast<size_t>(y)] = theme_->sky[static_cast<size_t>(band)];
        }
    }

    /* ---- World and nametables ---- */

    static Metatile solid(uint16_t first_tile, uint8_t ramp) {
        const auto at = [first_tile](int i) { return static_cast<uint16_t>(first_tile + i); };
        return {{at(0), at(1), at(2), at(3)}, ramp};
    }

    static int pipe_height(int group) {
        return 2 + group % 2;
    }

    /* Groups that would not fit completely are left out so that the world wraps seamlessly. */
    int group_count() const {
        return world_width_ / (k_group * k_meta);
    }

    Metatile metatile_at(int mx, int my) const {
        if (my == 0) {
            return {{TileHudFill, TileHudFill, TileHudBorder, TileHudBorder}, RampHud};
        }
        if (my > ground_row_) {
            return {{TileGroundFill, TileGroundFill + 1, TileGroundFill, TileGroundFill + 1},
                    RampGround};
        }
        if (my == ground_row_) {
            return {{TileGroundTop, TileGroundTop + 1, TileGroundFill, TileGroundFill + 1},
                    RampGround};
        }

        const int group = mx / k_group;
        const int col = mx % k_group;
        const bool in_group = group < group_count();

        if (my < platform_row_) {
            const int cloud_row = 1 + (group * 3) % (platform_row_ - 1);
            if (in_group && my == cloud_row && (col == 3 || col == 4)) {
                return solid(col == 3 ? TileCloudL : TileCloudR, RampSky);
            }
            const int hash = (mx * 7 + my * 13) % 11;
            if (hash == 0) {
                return {{TileStarBig, TileBlank, TileBlank, TileStarSmall}, RampSky};
            }
            if (hash == 5) {
                return {{TileBlank, TileStarSmall, TileBlank, TileBlank}, RampSky};
            }
            return {};
        }
        if (!in_group) {
            return {};
        }
        if (my == platform_row_ && col < 3) {
            if (col == 1) {
                return solid(TileGemBlock, RampGround);
            }
            return {{TileBrick, TileBrick, TileBrick, TileBrick}, RampGround};
        }
        const int pipe_top_row = ground_row_ - pipe_height(group);
        if (col == k_pipe_col && my >= pipe_top_row) {
            if (my == pipe_top_row) {
                return {{TilePipeTop, TilePipeTop + 1, TilePipeBody, TilePipeBody + 1}, RampGreen};
            }
            return {{TilePipeBody, TilePipeBody + 1, TilePipeBody, TilePipeBody + 1}, RampGreen};
        }
        if (my == ground_row_ - 1 && (col == 1 || col == 2)) {
            return solid(col == 1 ? TileBushL : TileBushR, RampGreen);
        }
        return {};
    }

    void upload_nametable(mojo8_context_t* ctx, uint8_t nametable) {
        uint16_t tile_cols = 0U;
        uint16_t tile_rows = 0U;
        uint16_t block_cols = 0U;
        uint16_t block_rows = 0U;
        check(mojo8_video_get_nametable_size(
            ctx, &tile_cols, &tile_rows, &block_cols, &block_rows
        ));
        const int first_col = nametable * meta_cols_;

        std::vector<uint16_t> tiles;
        for (int y = 0; y < tile_rows; ++y) {
            for (int x = 0; x < tile_cols; ++x) {
                const Metatile meta = metatile_at(first_col + x / 2, y / 2);
                tiles.push_back(meta.tiles[static_cast<size_t>((y % 2) * 2 + x % 2)]);
            }
        }
        check(mojo8_video_write_nametable_tiles(ctx, nametable, tiles.data(), tiles.size()));

        std::vector<uint8_t> blocks;
        for (int y = 0; y < block_rows; ++y) {
            for (int x = 0; x < block_cols; ++x) {
                const Metatile meta = metatile_at(
                    first_col + x * video_.attribute_cell_width / k_meta,
                    y * video_.attribute_cell_height / k_meta
                );
                blocks.push_back(static_cast<uint8_t>(meta.ramp % video_.bg_palette_count));
            }
        }
        check(mojo8_video_write_nametable_blocks(ctx, nametable, blocks.data(), blocks.size()));
    }

    /* ---- HUD ---- */

    static void put_text(mojo8_context_t* ctx, int col, std::string_view text) {
        for (const char c : text) {
            uint16_t tile = TileHudFill;
            for (size_t g = 0; g < art::font.size(); ++g) {
                if (art::font[g].ch == c) {
                    tile = static_cast<uint16_t>(TileFont + g);
                }
            }
            mojo8_video_set_nametable_tile(ctx, 0U, static_cast<uint16_t>(col), 0U, tile);
            ++col;
        }
    }

    void update_hud(mojo8_context_t* ctx, uint64_t frame) {
        /* "OVF" shows the sprite overflow flag latched by the previous frame. */
        mojo8_video_status_t status{};
        mojo8_video_get_status(ctx, &status);

        std::array<char, 6> score{};
        uint64_t value = frame / 4U;
        for (size_t i = score.size(); i-- > 0U; value /= 10U) {
            score[i] = static_cast<char>('0' + value % 10U);
        }

        put_text(ctx, 1, "MOJO-8");
        put_text(ctx, 8, status.sprite_overflow ? "OVF" : "   ");
        put_text(ctx, meta_cols_ * 2 - 7, {score.data(), score.size()});
    }

    /* ---- Sprites ---- */

    /* Appends one 8x8 sprite at a screen position, or drops it if it is off-screen. */
    void put_sprite(mojo8_context_t* ctx, int x, int y, int tile, uint8_t ramp, uint8_t flags = 0) {
        const int oam_x = x - offset_x_;
        const int oam_y = y - offset_y_;
        if (oam_x < 0 || oam_y < 0 || x <= -8 || x >= video_.width || y >= video_.height ||
            next_sprite_ >= video_.max_sprites) {
            return;
        }
        const int bank = packed_ramps_ ? ramp * ObjBankSize : 0;
        const mojo8_sprite_t sprite = {
            .x = static_cast<uint16_t>(oam_x),
            .y = static_cast<uint16_t>(oam_y),
            .tile_index = static_cast<uint16_t>(obj_first_tile_ + bank + tile),
            .palette = static_cast<uint8_t>(ramp % video_.obj_palette_count),
            .flags = flags,
        };
        mojo8_video_set_sprite(ctx, next_sprite_, &sprite);
        ++next_sprite_;
    }

    /* Draws a tile and its horizontal mirror image side by side. */
    void put_mirrored(
        mojo8_context_t* ctx,
        int x,
        int y,
        int tile,
        uint8_t ramp,
        uint8_t flags = 0
    ) {
        const auto flipped = static_cast<uint8_t>(flags | MOJO8_SPRITE_FLAG_FLIP_H);
        put_sprite(ctx, x, y, tile, ramp, flags);
        put_sprite(ctx, x + 8, y, tile, ramp, flipped);
    }

    /* Playfield scroll position within the repeating world. */
    int playfield_scroll() const {
        return static_cast<int>(scroll_x_ % static_cast<uint32_t>(world_width_));
    }

    /* Height of the hero's jump, timed so that every pipe is cleared. */
    int jump_height(int hero_x) const {
        constexpr int k_reach = 44;
        const int world_x = hero_x + playfield_scroll();
        for (int group = 0; group < group_count(); ++group) {
            const int pipe_x = (group * k_group + k_pipe_col) * k_meta;
            const int half = world_width_ / 2;
            const int distance =
                std::abs((world_x - pipe_x + half + world_width_) % world_width_ - half);
            if (distance < k_reach) {
                const int peak = pipe_height(group) * k_meta + 22;
                return peak - peak * distance * distance / (k_reach * k_reach);
            }
        }
        return 0;
    }

    void update_sprites(mojo8_context_t* ctx, int frame) {
        const int width = video_.width;
        const int ground_y = ground_row_ * k_meta;
        next_sprite_ = 0U;
        mojo8_video_clear_sprites(ctx);

        /* Hero: 2x2 sprites in front of the background, first in OAM so that it wins overlaps. */
        const int hero_x = width / 4;
        const int jump = jump_height(hero_x);
        const int hero_y = ground_y - k_meta - jump;
        const bool stride = jump > 0 || (frame / 8) % 2 == 1;
        for (int i = 0; i < 4; ++i) {
            const int tile = (stride && i >= 2) ? ObjHeroStride + i - 2 : ObjHero + i;
            put_sprite(ctx, hero_x + (i % 2) * 8, hero_y + (i / 2) * 8, tile, RampHero);
        }

        /*
         * Coins: four more than fit on a scanline. The last ones in OAM order are dropped by the
         * hardware limit, and rotating the OAM order moves the gap along the row.
         */
        const int coins = video_.max_sprites_per_scanline + 4;
        const int spacing = width / coins;
        const int coin_y = k_hud_height + 6;
        for (int i = 0; i < coins; ++i) {
            const int slot = (i + frame / 8) % coins;
            put_sprite(ctx, slot * spacing + (spacing - 8) / 2, coin_y, ObjCoin, RampGold);
        }

        /* Gem: a single 8x8 tile flipped horizontally and vertically into 16x16. */
        const int gem_x = width - 40;
        const int gem_y = coin_y + 14 + ping_pong(frame / 4, 6);
        put_mirrored(ctx, gem_x, gem_y, ObjGem, RampGold);
        put_mirrored(ctx, gem_x, gem_y + 8, ObjGem, RampGold, MOJO8_SPRITE_FLAG_FLIP_V);

        /* Slimes patrol the brick platforms and scroll with the playfield. */
        const int scroll = playfield_scroll();
        const int slime_tile = (frame / 16) % 2 == 0 ? ObjSlime : ObjSlimeSquash;
        for (int group = 0; group < group_count(); ++group) {
            const int world_x = group * k_group * k_meta + ping_pong(frame / 2, 32);
            const int x = (world_x - scroll + world_width_) % world_width_;
            const int y = platform_row_ * k_meta - 8;
            put_mirrored(ctx, x, y, slime_tile, RampSlime);
            /* Across the world seam, the rest of the slime re-enters at the left edge. */
            if (x > world_width_ - k_meta) {
                put_mirrored(ctx, x - world_width_, y, slime_tile, RampSlime);
            }
        }

        /* Ghost: drawn behind opaque background pixels, so pipes and bushes hide it. */
        const int ghost_x = 8 + ping_pong(frame / 2, width - 32);
        const int ghost_y = ground_y - 26 + ping_pong(frame / 8, 6);
        const uint8_t behind = MOJO8_SPRITE_FLAG_BEHIND_BG;
        put_mirrored(ctx, ghost_x, ghost_y, ObjGhost, RampGhost, behind);
        put_mirrored(ctx, ghost_x, ghost_y + 8, ObjGhost + 1, RampGhost, behind);
    }

    mojo8_video_config_t video_{};
    const Theme* theme_ = &k_console8_theme;
    int offset_x_ = 0;
    int offset_y_ = 0;
    int meta_cols_ = 0;
    int ground_row_ = 0;   /* Metatile row of the ground surface. */
    int platform_row_ = 0; /* Metatile row of the brick platforms; the playfield starts here. */
    int world_width_ = 0;  /* Pixels before the playfield repeats. */
    bool packed_ramps_ = false;
    uint8_t obj_table_ = 0U;
    uint16_t obj_first_tile_ = 0U;
    uint16_t next_sprite_ = 0U;
    uint32_t scroll_x_ = 0U;
    std::vector<uint8_t> backdrop_lines_;
    bool ok_ = true;
};

}  // namespace sandbox
