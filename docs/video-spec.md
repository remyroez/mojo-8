# MOJO-8 Video PPU Specification

This document specifies the behavior of the MOJO-8 picture processing unit (PPU). The C API is declared in [`include/mojo8/video.h`](../include/mojo8/video.h). For the overall design, see [`architecture.md`](architecture.md).

## 1. Goals

1. **NES first**: reproduce the visible behavior of the Ricoh 2C02, including its sprite limit, sprite priority quirks, and sprite 0 hit.
2. **Extensible**: describe the hardware with plain, configurable data structures so that other 8-bit consoles (DMG/GBC, Master System, and similar) fit the same model.

The PPU is accurate per scanline, not per clock cycle. It does not model CPU timing, VRAM access windows, or the 2C02's internal address registers.

Terms used below:

| Term | Meaning |
| :--- | :--- |
| Master palette index | A `uint8_t` in `[0, palette_size - 1]`. This is the PPU's only output; the host maps it to RGB. |
| Local color index | A pattern pixel value in `[0, colors_per_palette - 1]`, resolved through a sub-palette. |
| Opaque | A pixel whose local color index is not `0`. |
| Block | One attribute cell: the area that shares a BG sub-palette. |

## 2. Configuration

`mojo8_video_config_t` is fixed for the lifetime of a context. `mojo8_config_validate()` returns `MOJO8_ERR_INVALID_CONFIG` if a rule is broken.

| Field | Rule |
| :--- | :--- |
| `width`, `height` | `1..1024`, and a multiple of the tile size |
| `tile_width`, `tile_height` | `>= 1` |
| `attribute_cell_width`, `attribute_cell_height` | `>= 1`; need not divide the screen size |
| `palette_size` | `1..256` |
| `colors_per_palette` | `1..min(255, palette_size)` (including the transparent entry 0) |
| `bg_palette_count` | `>= 1` |
| `pattern_table_count`, `tiles_per_pattern_table` | `>= 1` |
| `nametable_count` | `1..4` |
| `max_sprites` | Any value; `0` disables the sprite plane |
| `obj_palette_count`, `max_sprites_per_scanline` | `>= 1` unless `max_sprites` is `0` |
| `on_scanline`, `on_sprite0_hit`, `callback_user_data` | Optional |

Every VRAM size computed from these fields, and the size of the [serialized state](state-spec.md), must also fit in `size_t`.

When loading untrusted content, limit screen and tile dimensions, the total number of tiles across all pattern tables, and sprite counts to the host's memory and CPU budgets before calling `mojo8_create()`. A successful `mojo8_config_validate()` does not guarantee enough memory or real-time rendering. Apply [audio limits](audio-spec.md#2-configuration) as well.

### 2.1 Audio-Only Contexts

Tools that only need sound, such as trackers and sound previews, can turn the PPU off. Video is disabled if and only if **every** field of `mojo8_video_config_t` is `0` or `NULL`, including the callbacks and `callback_user_data`. A zero-initialized `config.video` is enough:

```c
mojo8_config_t config = {0}; /* Leaves config.video disabled. */
config.audio.sample_rate = 48000;
/* ... the rest of config.audio ... */
```

If any field is set, all rules in the table above apply. For example, a config whose `width` and `height` are `0` but whose `palette_size` is not is rejected with `MOJO8_ERR_INVALID_CONFIG`, so an incomplete video config never turns into an audio-only context by accident.

The choice is fixed for the lifetime of the context. `mojo8_video_is_enabled()` reports it, and also returns `false` for `NULL`. In an audio-only context:

* `mojo8_create()` allocates no VRAM.
* `mojo8_video_get_size()` and `mojo8_video_get_nametable_size()` succeed and report `0` for every dimension.
* `mojo8_video_get_mask()` and `mojo8_video_get_status()` succeed and report `false` for every field.
* `mojo8_video_get_registers()` succeeds and reports the [reset values](#32-reset-state): `mirroring` is `MOJO8_MIRROR_SINGLE`, `sprite_mode` is `MOJO8_SPRITE_MODE_8X8`, and every other field is `0`.
* The [inspection functions](#11-inspection) that read VRAM, palettes, or sprites return `MOJO8_ERR_INVALID_CONFIG` and leave their output untouched.
* `mojo8_video_render()` and every function that changes video state return `MOJO8_ERR_INVALID_CONFIG` and change nothing.
* Wherever `MOJO8_ERR_INVALID_CONFIG` applies, a `NULL` `ctx` or required pointer is still reported first, as `MOJO8_ERR_INVALID_ARG`; all other argument checks come after.
* The audio API, `mojo8_reset()`, `mojo8_step_frame()`, and [save states](state-spec.md) work as usual.

## 3. VRAM

All VRAM belongs to `mojo8_context_t`. `mojo8_create()` allocates it through the configured `mojo8_allocator_t`, and `mojo8_destroy()` frees it. If any allocation fails, `mojo8_create()` frees the earlier ones and returns `MOJO8_ERR_OUT_OF_MEMORY`. Rendering never allocates.

| Memory | Layout | Element |
| :--- | :--- | :--- |
| Pattern tables | `pattern_table_count × tiles_per_pattern_table × (tile_width × tile_height)` | `uint8_t` local color index |
| Tile tables | `nametable_count × (tile_cols × tile_rows)` | `uint16_t` tile index |
| Block tables | `nametable_count × (block_cols × block_rows)` | `uint8_t` BG sub-palette index |
| BG palettes | `bg_palette_count × colors_per_palette` | `uint8_t` master palette index |
| OBJ palettes | `obj_palette_count × colors_per_palette` | `uint8_t` master palette index |
| OAM | `max_sprites` | `mojo8_sprite_t` |

All tables are row-major. Patterns are stored uncompressed, one byte per pixel, rather than as bitplanes.

### 3.1 Writing Pattern Tables

| Function | Writes |
| :--- | :--- |
| `mojo8_video_set_pattern_tile()` | One tile. `pixel_count` must be `tile_width * tile_height`. |
| `mojo8_video_write_pattern_tiles()` | `tile_count` consecutive tiles of one table, from `start_tile` on. |

Both read row-major local color indices. The bulk function expects `tile_count * tile_width * tile_height` of them, one tile after the other. It validates and copies all tiles in one call, which makes it the better choice for replacing a whole bank of tiles, for example from `on_scanline` in the middle of a frame.

* The tiles must lie within the table: `start_tile + tile_count <= tiles_per_pattern_table`. A write never continues into the next table.
* A `tile_count` of `0` succeeds and changes nothing. `pixels` may then be `NULL`, and `start_tile` may equal `tiles_per_pattern_table`.
* The write is atomic. If any pixel is out of range, no tile changes.

### 3.2 Reset State

`mojo8_create()` and `mojo8_reset()` set:

* All VRAM, the backdrop color, both pattern table selections, the BG scroll, and the sprite offset to `0`.
* Every sprite to `y = MOJO8_SPRITE_HIDDEN_Y` with all other fields `0`.
* Mirroring to `HORIZONTAL` if `nametable_count >= 2`, otherwise `SINGLE`.
* Sprite mode to `8X8`.
* The mask to both planes shown and no clipping.
* Both status flags to `false`.

An [audio-only context](#21-audio-only-contexts) has no VRAM or sprites. Its registers get the same values, with mirroring `SINGLE`, except that every mask field is `false`.

## 4. Background Plane

### 4.1 Nametables

Each nametable covers exactly one screen and has two parts:

* **Tile table**: `tile_cols = width / tile_width` by `tile_rows = height / tile_height` tile indices.
* **Block table** (the attribute table): `block_cols = ceil(width / attribute_cell_width)` by `block_rows = ceil(height / attribute_cell_height)` palette indices. It uses one byte per block instead of the NES's packed 2-bit fields.

`mojo8_video_get_nametable_size()` reports these dimensions. Any of its output pointers may be `NULL`.

### 4.2 Mirroring

The logical background is a 2×2 grid of nametables, `2 * width` by `2 * height` pixels. The mirroring mode maps each quadrant to a physical nametable:

| Mode | Top-left, top-right | Bottom-left, bottom-right | Needs `nametable_count` | Typical use |
| :--- | :--- | :--- | :--- | :--- |
| `MOJO8_MIRROR_HORIZONTAL` | 0, 0 | 1, 1 | `>= 2` | Vertical scrolling |
| `MOJO8_MIRROR_VERTICAL` | 0, 1 | 0, 1 | `>= 2` | Horizontal scrolling |
| `MOJO8_MIRROR_SINGLE` | 0, 0 | 0, 0 | `>= 1` | Single screen |
| `MOJO8_MIRROR_FOUR_SCREEN` | 0, 1 | 2, 3 | `>= 4` | Scrolling in both directions |

### 4.3 Pixel Fetch

`bg_scroll_x` and `bg_scroll_y` are unsigned 32-bit values, and every value is valid. For screen pixel `(x, y)`:

```text
world_x   = (bg_scroll_x + x) mod (2 * width)      (computed without 32-bit wraparound)
world_y   = (bg_scroll_y + y) mod (2 * height)
nametable = mirroring[world_y / height][world_x / width]
local     = (world_x mod width, world_y mod height)

tile      = tile_table[nametable][local_y / tile_height][local_x / tile_width]
pixel     = pattern[bg_pattern_table][tile][local_y mod tile_height][local_x mod tile_width]
palette   = block_table[nametable][local_y / attribute_cell_height][local_x / attribute_cell_width]
color     = bg_palettes[palette][pixel]            (only if pixel != 0)
```

Scroll applies to the scanline's screen position, as in the formula above. Changing `bg_scroll_y` in the middle of a frame therefore takes effect on the next rendered scanline, unlike the 2C02, which reloads vertical scroll once per frame.

## 5. Sprite Plane

### 5.1 OAM

Each `mojo8_sprite_t` holds `x`, `y`, `tile_index`, `palette`, and `flags`:

| Flag | Value | Effect |
| :--- | :--- | :--- |
| `MOJO8_SPRITE_FLAG_BEHIND_BG` | `0x01` | Opaque background pixels cover the sprite |
| `MOJO8_SPRITE_FLAG_FLIP_H` | `0x02` | Mirror horizontally |
| `MOJO8_SPRITE_FLAG_FLIP_V` | `0x04` | Mirror vertically |

### 5.2 Position

The sprite plane has one signed 32-bit offset:

```text
screen_x = sprite.x + sprite_offset_x
screen_y = sprite.y + sprite_offset_y
```

The sum is computed in 64 bits and never wraps. It reproduces each console's OAM coordinate convention:

| Console | Offset | Reason |
| :--- | :--- | :--- |
| NES, Master System | `(0, +1)` | Sprites appear one line below their OAM Y |
| DMG | `(-8, -16)` | OAM coordinates allow sprites partly off the top and left edges |

Sprites are clipped at the screen edges. `MOJO8_SPRITE_HIDDEN_Y` (`UINT16_MAX`) is not a special case in the renderer. It is simply far below the screen, so it hides a sprite with any practical offset.

### 5.3 Sprite Modes

The mode applies to all sprites.

* **`MOJO8_SPRITE_MODE_8X8`**: one tile, `tile_height` lines tall, from `obj_pattern_table`.
* **`MOJO8_SPRITE_MODE_8X16`**: two stacked tiles, `2 * tile_height` lines tall, following the 2C02 rule:
  * Pattern table: `tile_index & 1` if `pattern_table_count > 1`, otherwise `0`. `obj_pattern_table` is ignored.
  * Top tile: `tile_index & ~1`. Bottom tile: `(tile_index & ~1) + 1`.
  * `FLIP_V` flips the full height: the two tiles swap places and each is flipped.
  * If the table has an odd number of tiles, a bottom tile past its end is transparent.

The names refer to the common 8-pixel tile size; actual dimensions follow `tile_width` and `tile_height`.

### 5.4 Evaluation and Overflow

For each scanline `y`, OAM is scanned from index `0` upward. A sprite is selected when `screen_y <= y < screen_y + sprite_height`.

* At most `max_sprites_per_scanline` sprites are selected.
* If one more sprite matches, the scan stops and `sprite_overflow` is set. That sprite and all later ones are not drawn on this line.

Only the vertical position matters: sprites that are transparent or horizontally off-screen still use a slot. Evaluation also runs while planes are masked. The 2C02's faulty overflow scan (its diagonal OAM read) is not reproduced.

## 6. Palettes and Backdrop

BG and OBJ sub-palettes are separate, and each entry is a master palette index. Pattern value `0` is always transparent, so entry `0` of a sub-palette is stored but never displayed.

`backdrop_color` is a master palette index shown wherever both planes are transparent.

## 7. Display Mask

| Field | Effect |
| :--- | :--- |
| `show_bg`, `show_sprites` | When `false`, the whole plane is transparent |
| `clip_bg_left`, `clip_sprites_left` | When `true`, the plane is transparent for `x < tile_width` |

## 8. Pixel Priority

MOJO-8 uses the 2C02 multiplexer, which works in two steps:

1. Among the sprites selected for the line, take the first **in OAM order** with an opaque pixel at `x`. Its `BEHIND_BG` flag is not considered yet.
2. Combine that sprite pixel with the background pixel:

| BG pixel | Sprite pixel | Output |
| :--- | :--- | :--- |
| Transparent | Transparent | Backdrop |
| Transparent | Opaque | Sprite |
| Opaque | Transparent | BG |
| Opaque | Opaque | BG if `BEHIND_BG` is set, otherwise sprite |

As on real hardware, a `BEHIND_BG` sprite with a low OAM index can therefore hide a front sprite with a higher index: it wins step 1 and then loses to the background in step 2.

## 9. Sprite 0 Hit

`sprite_0_hit` is set at the first pixel, in scan order, that meets all of these conditions:

* The flag is not already set in this frame.
* `show_bg` and `show_sprites` are both `true`.
* The pixel is not in the leftmost `tile_width` columns while either clip flag is set.
* `x < width - 1`. The last column never hits.
* The BG pixel and the pixel of sprite 0 (OAM index 0) are both opaque.

`BEHIND_BG` does not matter. Because sprite 0 is always evaluated first, the scanline limit never drops it.

## 10. Frame Rendering and Callbacks

`mojo8_video_render()` renders one frame:

```text
clear sprite_0_hit and sprite_overflow
for y in 0 .. height - 1:
    call on_scanline(ctx, y, user_data)
    evaluate sprites (may set sprite_overflow)
    fetch and combine BG and sprite pixels (may set sprite_0_hit)
    write `width` bytes to the output row
    if sprite 0 hit on this line: call on_sprite0_hit(ctx, x, y, user_data)
```

* **`on_scanline`** runs before anything on the line is evaluated, so its changes affect line `y` and all later lines. Use it for split-screen scrolling, palette changes, and similar raster effects.
* **`on_sprite0_hit`** runs at most once per frame. It receives the position of the hit but runs after that scanline is complete, so its changes affect line `y + 1` and later.
* Changes made by callbacks persist after the frame. A split-screen effect must restore its first setting, typically at `y == 0`.
* Callbacks may call any `mojo8_video_*` setter or getter.
* During `mojo8_video_render()`, calling `mojo8_reset()`, `mojo8_state_save()`, `mojo8_state_load()`, or a nested `mojo8_video_render()` on the same context returns `MOJO8_ERR_INVALID_ARG` and changes nothing.
* Both callbacks must return normally. A C++ exception or `longjmp` that escapes a callback skips the step that clears the PPU's rendering flag. The context may then be unusable.
* Never call `mojo8_destroy()` from a callback. Record any error or request to destroy the context in host data and handle it after `mojo8_video_render()` returns.
* The status flags stay readable through `mojo8_video_get_status()` until the next render or reset.
* `mojo8_video_render()` does not advance the frame counter; that is the job of `mojo8_step_frame()`.

### 10.1 Output

The output is one master palette index per pixel. `out_stride_bytes` must be at least `width`; the buffer must hold `out_stride_bytes * (height - 1) + width` bytes. Bytes between `width` and the stride are never written.

## 11. Inspection

Debuggers and tools can read back everything the host has written, without keeping shadow copies or parsing save states:

| Function | Reads |
| :--- | :--- |
| `mojo8_video_get_registers()` | All registers except the mask and status flags (see below) |
| `mojo8_video_get_pattern_tile()` | One tile, as `tile_width * tile_height` local color indices |
| `mojo8_video_get_bg_palette()`, `mojo8_video_get_obj_palette()` | One sub-palette, as `colors_per_palette` master palette indices |
| `mojo8_video_get_nametable_tile()` | One tile index |
| `mojo8_video_get_nametable_block()` | The BG sub-palette index of one block |
| `mojo8_video_read_nametable_tiles()` | One whole tile table, as `tile_cols * tile_rows` tile indices |
| `mojo8_video_read_nametable_blocks()` | One whole block table, as `block_cols * block_rows` sub-palette indices |
| `mojo8_video_get_sprite()` | One OAM entry |
| `mojo8_video_get_mask()`, `mojo8_video_get_status()` | The display mask; the sprite 0 hit and overflow flags |

`mojo8_video_registers_t` holds:

| Field | Value |
| :--- | :--- |
| `bg_scroll_x`, `bg_scroll_y` | BG scroll as written, before wrapping (section 4.3) |
| `sprite_offset_x`, `sprite_offset_y` | Sprite plane offset (section 5.2) |
| `mirroring` | Mirroring mode (section 4.2) |
| `sprite_mode` | Sprite mode (section 5.3) |
| `backdrop_color` | Backdrop, as a master palette index (section 6) |
| `bg_pattern_table`, `obj_pattern_table` | Selected pattern tables |

* All of these functions take a `const` context, copy into memory owned by the caller, and never allocate.
* Values are returned as stored: entry `0` of a sub-palette is included, sprites do not include the sprite offset, and nametable indices are physical, so mirroring does not apply.
* Buffer sizes must match the configured element count exactly, as for the matching setters. `mojo8_video_get_nametable_size()` reports the table dimensions.
* Callbacks may call them during rendering. They then return the current values, including every change made earlier in the frame.
* In an [audio-only context](#21-audio-only-contexts), `mojo8_video_get_registers()`, `mojo8_video_get_mask()`, and `mojo8_video_get_status()` return `MOJO8_OK` with the reset values. The other eight functions in the first table return `MOJO8_ERR_INVALID_CONFIG`, whatever the indices and element counts; only a `NULL` pointer is reported first, as `MOJO8_ERR_INVALID_ARG`. The two rules below apply only if video is enabled.
* If `obj_palette_count` is `0`, `mojo8_video_get_obj_palette()` returns `MOJO8_ERR_OUT_OF_RANGE` for every index. This does not depend on `max_sprites`: with `max_sprites == 0` and `obj_palette_count > 0`, OBJ palettes can still be read. BG palette reads are not affected by either field.
* If `max_sprites` is `0`, `mojo8_video_get_sprite()` returns `MOJO8_ERR_OUT_OF_RANGE` for every index.

## 12. Error Handling

Every function except `mojo8_video_is_enabled()` returns a `mojo8_status_t`. A failed setter changes nothing: bulk writes check every element before storing any. A failed getter leaves its output untouched.

| Status | Cause |
| :--- | :--- |
| `MOJO8_ERR_INVALID_ARG` | Required pointer is `NULL` (optional ones are noted with their function), wrong element count, unknown enum value or sprite flag, or a reset or nested render during rendering |
| `MOJO8_ERR_OUT_OF_RANGE` | Index, coordinate, tile, palette, or color beyond its configured limit; mirroring mode that needs more nametables |
| `MOJO8_ERR_BUFFER_TOO_SMALL` | `out_stride_bytes < width` |
| `MOJO8_ERR_INVALID_CONFIG` | A setter, `mojo8_video_render()`, or a getter that reads VRAM, palettes, or sprites was called on an [audio-only context](#21-audio-only-contexts) |

## 13. Mapping to Real Consoles

| Feature | NES (2C02) | DMG | Master System |
| :--- | :--- | :--- | :--- |
| Pattern tables × tiles | 2 × 256 | 1 × 256 | 1 × 512 |
| Attribute cell | 16 × 16 | 8 × 8 | 8 × 8 |
| BG / OBJ sub-palettes × colors | 4 / 4 × 4 | 1 / 2 × 4 | 1 / 1 × 16 |
| Sprites total / per line | 64 / 8 | 40 / 10 | 64 / 8 |
| Sprite offset | `(0, +1)` | `(-8, -16)` | `(0, +1)` |

These are approximations within the current model. Not yet modeled: backgrounds larger than one screen per nametable (DMG 256×256, Master System 256×224), the DMG window layer and its X-based sprite priority, per-tile flip and priority bits (GBC, Master System), and selecting among several BG palettes on the Master System. The [SDL3 sandbox](../examples/sdl3_sandbox/README.md) contains complete example configurations.
