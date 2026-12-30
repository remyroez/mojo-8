# MOJO-8 State Serialization Specification

This document specifies how MOJO-8 saves and restores the state of a context, and the binary format it uses. The C API is declared in [`include/mojo8/mojo8.h`](../include/mojo8/mojo8.h). For the overall design, see [`architecture.md`](architecture.md).

## 1. Goals

1. **Deterministic**: after a load, the same calls produce the same video and PCM, bit for bit, as they did after the save. The same state always serializes to the same bytes.
2. **Portable**: the format does not depend on byte order, struct layout, or the size of `size_t` and enums. A state saved on one platform loads on any other.
3. **Safe for rewind and rollback**: saving and loading never allocate memory, and the size never changes.
4. **Robust**: a load either succeeds completely or changes nothing, whatever the input contains.

## 2. API

| Function | Behavior |
| :--- | :--- |
| `mojo8_state_size(ctx)` | Returns the exact size in bytes. Depends only on the config, so it is constant for the lifetime of `ctx`. Returns `0` for `NULL`. |
| `mojo8_state_save(ctx, out_data, out_size, out_written)` | Writes exactly `mojo8_state_size(ctx)` bytes and reports that size through `out_written` if it is not `NULL`. |
| `mojo8_state_load(ctx, data, size)` | Validates the state and restores it. Bytes after the end of the state are ignored. |

```c
const size_t size = mojo8_state_size(ctx);
uint8_t* buffer = malloc(size); /* Allocate once, reuse for every save. */

mojo8_state_save(ctx, buffer, size, NULL);
/* ... */
if (mojo8_state_load(ctx, buffer, size) != MOJO8_OK) {
    /* `ctx` is unchanged. */
}
```

### 2.1 Render Callbacks

Saving and loading are rejected with `MOJO8_ERR_INVALID_ARG` from `on_scanline`, `on_sprite0_hit`, and `on_dmc_finish`. In the middle of a render, the renderer holds state on the stack that a snapshot could not capture. Save and load between render calls instead.

### 2.2 libretro

| libretro | MOJO-8 |
| :--- | :--- |
| `retro_serialize_size()` | `mojo8_state_size(ctx)` plus the size of the host's own state |
| `retro_serialize(data, size)` | `mojo8_state_save(ctx, data, size, NULL) == MOJO8_OK` |
| `retro_unserialize(data, size)` | `mojo8_state_load(ctx, data, size) == MOJO8_OK` |

The constant size and the ignored trailing bytes match libretro's rules. A core with game state of its own can store it after the MOJO-8 state, starting at offset `mojo8_state_size(ctx)`. The CRC does not cover those bytes. Validate the game state before calling `mojo8_state_load()`, so that a bad file leaves both unchanged.

## 3. What Is Saved

| Saved | Not saved |
| :--- | :--- |
| The config, without pointers, to check that the state fits | Callbacks and their `callback_user_data` |
| `frame_count` | The allocator |
| All video registers, mask, and status flags | `audio.muted` |
| All VRAM: patterns, nametables, blocks, palettes, OAM | Values derived from the config, such as filter coefficients |
| All channel parameters, counters, timers, and phases | |
| Frame sequencer, sample clock, and filter history | |
| DMC sample RAM | |

A load keeps the current value of everything in the right column. Mute is a host setting rather than hardware state: loading a state never turns the sound back on for a player who muted it. (`mojo8_reset()`, in contrast, does turn mute off.)

Game logic, the host's music sequencer, and PCM already queued for playback belong to the host. It must save the first two itself, and should clear queued audio after a load. The [SDL3 sandbox](../examples/sdl3_sandbox/README.md#how-save-and-load-work) shows both.

## 4. Binary Format

All integers are little-endian. Signed integers use two's complement. Fields follow each other without padding. `bool` is one byte, `0` or `1`. Enums are one byte with the value of the C constant.

| Section | Size in bytes |
| :--- | :--- |
| Header | 24 |
| Config | 44 |
| Frame count | 8 |
| Video registers | 27 |
| VRAM | Depends on the config (section 4.4) |
| Audio globals | 73 |
| Audio channels | `30 * pulse + 19 * triangle + 22 * noise + 39 * dmc` |
| DMC sample RAM | `dmc_memory_bytes` |

The Console-8, Handheld-8, and Master-8 presets of the SDL3 sandbox need 42044, 18054, and 35904 bytes.

### 4.1 Header

| Offset | Type | Field |
| :--- | :--- | :--- |
| 0 | `u8[8]` | Magic: `'M' 'O' 'J' 'O' '8' 'S' 'T' '\0'` |
| 8 | `u32` | Format version: `1` |
| 12 | `u64` | Total size, including the header |
| 20 | `u32` | CRC-32 |

The CRC is the standard IEEE 802.3 CRC-32: reflected polynomial `0xEDB88320`, initial value and final XOR `0xFFFFFFFF`. The CRC of the ASCII string `123456789` is `0xCBF43926`. It covers bytes `0..19` followed by bytes `24..total_size - 1`, which is everything except the CRC field itself.

The version changes whenever the layout or the meaning of a field changes. A version other than `1` is rejected; there is no migration between versions.

### 4.2 Config

A state loads only into a context whose config has the same values in all of these fields.

| Offset | Type | Field | Offset | Type | Field |
| :--- | :--- | :--- | :--- | :--- | :--- |
| 24 | `u16` | `width` | 43 | `u8` | `max_sprites_per_scanline` |
| 26 | `u16` | `height` | 44 | `u32` | `sample_rate` |
| 28 | `u8` | `tile_width` | 48 | `u32` | `clock_hz` |
| 29 | `u8` | `tile_height` | 52 | `u8` | `output_channels` |
| 30 | `u8` | `attribute_cell_width` | 53 | `u8` | `pulse_channels` |
| 31 | `u8` | `attribute_cell_height` | 54 | `u8` | `triangle_channels` |
| 32 | `u16` | `palette_size` | 55 | `u8` | `noise_channels` |
| 34 | `u8` | `bg_palette_count` | 56 | `u8` | `dmc_channels` |
| 35 | `u8` | `obj_palette_count` | 57 | `u64` | `dmc_memory_bytes` |
| 36 | `u8` | `colors_per_palette` | 65 | enum | `mixer` |
| 37 | `u8` | `pattern_table_count` | 66 | enum | `frame_seq_mode` |
| 38 | `u16` | `tiles_per_pattern_table` | 67 | `bool` | `enable_filter` |
| 40 | `u8` | `nametable_count` | | | |
| 41 | `u16` | `max_sprites` | | | |

### 4.3 Frame Count and Video Registers

| Offset | Type | Field | Valid values |
| :--- | :--- | :--- | :--- |
| 68 | `u64` | `frame_count` | Any |
| 76 | `u32` | `bg_scroll_x` | Any |
| 80 | `u32` | `bg_scroll_y` | Any |
| 84 | `i32` | `sprite_offset_x` | Any |
| 88 | `i32` | `sprite_offset_y` | Any |
| 92 | enum | `mirroring` | A mode that `nametable_count` supports |
| 93 | enum | `sprite_mode` | `0..1` |
| 94 | `u8` | `backdrop_color` | Below `palette_size` |
| 95 | `u8` | `bg_pattern_table` | Below `pattern_table_count` |
| 96 | `u8` | `obj_pattern_table` | Below `pattern_table_count` |
| 97 | `bool[4]` | `mask`: `show_bg`, `show_sprites`, `clip_bg_left`, `clip_sprites_left` | |
| 101 | `bool[2]` | `status`: `sprite_0_hit`, `sprite_overflow` | |

#### Audio-Only Contexts

A context whose [video is disabled](video-spec.md#21-audio-only-contexts) uses the same format. All video fields of the config block are `0`, the VRAM section is empty, and the audio globals follow directly at offset 103. The video registers are still present, but nothing can change them, so each must have its reset value: `mirroring` is `2` (`MOJO8_MIRROR_SINGLE`) and all other bytes at offsets `76..102` are `0`. These rules replace the valid values in the table above.

Because the config must match exactly, a state from an audio-only context never loads into a context with video, or the other way around.

### 4.4 VRAM

Starts at offset 103, and is empty for an audio-only context. `cols`, `rows`, `block_cols`, and `block_rows` are the nametable dimensions from the [video specification](video-spec.md).

| Table | Entries | Entry | Valid values |
| :--- | :--- | :--- | :--- |
| Patterns | `pattern_table_count * tiles_per_pattern_table * tile_height * tile_width` | `u8` | Below `colors_per_palette` |
| Nametable tiles | `nametable_count * rows * cols` | `u16` | Below `tiles_per_pattern_table` |
| Nametable blocks | `nametable_count * block_rows * block_cols` | `u8` | Below `bg_palette_count` |
| BG palettes | `bg_palette_count * colors_per_palette` | `u8` | Below `palette_size` |
| OBJ palettes | `obj_palette_count * colors_per_palette` | `u8` | Below `palette_size` |
| Sprites | `max_sprites` | 8 bytes, see below | |

Each table is row-major, with the leftmost factor varying slowest. A sprite consists of:

| Type | Field | Valid values |
| :--- | :--- | :--- |
| `u16` | `x` | Any |
| `u16` | `y` | Any |
| `u16` | `tile_index` | Below `tiles_per_pattern_table` |
| `u8` | `palette` | Below `obj_palette_count` |
| `u8` | `flags` | `0..7` |

### 4.5 Audio Globals

| Type | Field | Valid values |
| :--- | :--- | :--- |
| `u32` | `cycle_accum` | Below `sample_rate` |
| `u32` | `frame_accum` | Below `clock_hz`; `0` if the frame sequencer is `OFF` |
| `u8` | `frame_step` | `0..3` for `4_STEP`, `0..4` for `5_STEP`, `0` for `OFF` |
| `i64[4]` | `filter[0]`: `hp_in`, `hp_out`, `lp_in`, `lp_out` | See below |
| `i64[4]` | `filter[1]`: the same fields | See below |

Both filter blocks are always present. A block is unused if `enable_filter` is `false`, or if it is `filter[1]` with mono output; all its fields must then be `0`. A block that is used must satisfy the filter invariant.

#### Filter Invariant

Let `one = 2^28` and `peak = 32767 * 65536`. `hp_gain`, `hp_pole`, `lp_gain`, and `lp_pole` are the coefficients from section 9 of the [audio specification](audio-spec.md) as integers scaled by `one`; they follow from `sample_rate` and are not serialized. All of these conditions must hold, computed exactly in integers:

1. `hp_in` is a multiple of 65536 in `0..peak`.
2. `hp_out` is in `-peak..peak`.
3. `-hp_gain * peak <= one * hp_out - hp_gain * hp_in <= 0`.
4. `lp_in` equals `hp_out`.
5. `lp_out` is in `-2 * peak..2 * peak`.
6. `|one * lp_out - lp_gain * lp_in| <= max(lp_gain, one - lp_gain) * peak`.

Conditions 2 and 5 follow from the others. They come first in the implementation so that the products in 3 and 6 fit in 64 bits.

The invariant is **closed**: it holds after a reset, and running the filter on any mixer output (`0..32767`) preserves it. A state that loads can therefore run for any time, be saved, and load again, and the filter arithmetic never overflows. Separate ranges for each field would not be enough: `hp_in = peak` with `hp_out = -peak` is within range, but a single silent sample would push `hp_out` to almost `-2 * peak`.

*High-pass.* Let `x` be the old input, `x'` the new one, and `U = one * hp_out - hp_gain * x`. Without rounding, a step gives

```text
U' = (hp_pole / one) * U - (1 - hp_pole / one) * hp_gain * x
```

This is a weighted average of `U` and `-hp_gain * x`, because `0 < hp_pole < one`. Both lie in `-hp_gain * peak..0`, so `U'` does too. Rounding toward zero cannot leave the range either. It raises `U'` only when the new `hp_out` is at most `0`, where `U' <= -hp_gain * x' <= 0`. It lowers `U'` only when the new `hp_out` is at least `0`, where `U' >= -hp_gain * x' >= -hp_gain * peak`.

*Low-pass.* Let `y` be the old input, `y'` the new one, both in `-peak..peak`, and `W = one * lp_out - lp_gain * y`. Without rounding,

```text
W' = (lp_pole / one) * W + (1 + lp_pole / one) * lp_gain * y
```

With `L = max(lp_gain, one - lp_gain) * peak`, `|W| <= L` implies `|W'| <= L`:

* If `lp_pole < 0`, this is because `|W'| <= (|lp_pole| / one) * L + (1 - |lp_pole| / one) * lp_gain * peak`, and `lp_gain * peak <= L`.
* If `lp_pole >= 0`, it follows from `2 * lp_gain + lp_pole <= one`.

Rounding toward zero is harmless for the same reason as above, since `lp_gain * peak <= L`.

`lp_out` can exceed `peak`: below a sample rate of 56000 Hz, `lp_pole` is negative and the low-pass overshoots. A full-volume pulse channel at 44100 Hz already exceeds `peak` by 6%, and the invariant allows up to 21% there and 73% at the lowest rates. Limiting `lp_out` to `-peak..peak` would reject states that the APU really produces.

### 4.6 Audio Channels

All pulse channels come first, then triangle, noise, and DMC, each in channel order. The `params` and `play` fields hold the last values the host wrote, including one-shot triggers, and have the same limits as in the setters (see the [audio specification](audio-spec.md)). The one exception is the pulse `params.timer_period`: it is the channel's live period, which the sweep unit also updates, so it can differ from the last value the host wrote.

Timers are always below the period they were loaded with. For pulse, triangle, and noise, that can be more than the current period, which may have changed since.

**Envelope** (part of pulse and noise)

| Type | Field | Valid values |
| :--- | :--- | :--- |
| `bool` | `start` | |
| `u8` | `divider` | `0..15` |
| `u8` | `decay` | `0..15` |

**Pulse** (30 bytes)

| Type | Field | Valid values |
| :--- | :--- | :--- |
| `bool` | `params.enabled` | |
| `u16` | `params.timer_period` (live, includes sweep changes) | `0..2047` |
| enum | `params.duty` | `0..3` |
| enum | `params.pan` | `0..3` |
| `bool`, `bool`, `u8`, `bool` | `params.envelope`: `constant_volume`, `loop`, `volume_or_period`, `restart` | `volume_or_period`: `0..15` |
| `bool`, `u8`, `bool`, `u8`, `bool`, `bool` | `params.sweep`: `enabled`, `period`, `negate`, `shift`, `ones_complement`, `reload` | `period`, `shift`: `0..7` |
| `bool`, `u8`, `bool` | `params`: `length_enabled`, `length_counter`, `reload_length` | |
| `bool` | `params.reset_phase` | |
| 3 bytes | `envelope` | See above |
| `u32` | `timer` | `0..4095` |
| `u8` | `step` | `0..7` |
| `u8` | `length` | `0` if not `enabled` |
| `u8` | `sweep_divider` | `0..7` |
| `bool` | `sweep_reload` | |

**Triangle** (19 bytes)

| Type | Field | Valid values |
| :--- | :--- | :--- |
| `bool` | `params.enabled` | |
| `u16` | `params.timer_period` | `0..2047` |
| enum | `params.pan` | `0..3` |
| `bool`, `bool`, `u8`, `bool` | `params`: `linear_enabled`, `control_flag`, `linear_reload`, `reload_linear` | `linear_reload`: `0..127` |
| `bool`, `u8`, `bool` | `params`: `length_enabled`, `length_counter`, `reload_length` | |
| `u32` | `timer` | `0..2047` |
| `u8` | `step` | `0..31` |
| `u8` | `length` | `0` if not `enabled` |
| `u8` | `linear` | `0..127` |
| `bool` | `linear_reload_flag` | |

**Noise** (22 bytes)

| Type | Field | Valid values |
| :--- | :--- | :--- |
| `bool` | `params.enabled` | |
| `u16` | `params.timer_period` | `0..65535`; see below for `0` |
| enum | `params.mode` | `0..1` |
| enum | `params.pan` | `0..3` |
| `bool`, `bool`, `u8`, `bool` | `params.envelope`, as for pulse | `volume_or_period`: `0..15` |
| `bool`, `u8`, `bool` | `params`: `length_enabled`, `length_counter`, `reload_length` | |
| 3 bytes | `envelope` | See above |
| `u32` | `timer` | `0..65534` |
| `u16` | `lfsr` | `1..32767` |
| `u8` | `length` | `0` if not `enabled` |

A `timer_period` of `0` means that the channel has not been written since the last reset. Every other field must then have its reset value: `lfsr` is `1` and the rest are `0`.

**DMC** (39 bytes)

| Type | Field | Valid values |
| :--- | :--- | :--- |
| `u16` | `play.timer_period` | `0..65535`; see below for `0` |
| `u64` | `play.sample_offset` | The sample must lie within the DMC RAM |
| `u64` | `play.sample_length` | At least `1` |
| `bool` | `play.loop` | |
| `bool` | `play.irq_enabled` | |
| enum | `play.pan` | `0..3` |
| enum | `pan` (current panning) | `0..3` |
| `u32` | `timer` | Below `play.timer_period` |
| `u64` | `position` | Below `play.sample_length` |
| `u8` | `bit` | `0..7` |
| `u8` | `shift` | Any |
| `u8` | `level` | `0..127` |
| `bool` | `active` | |
| `bool` | `finish_pending` | Always `0`: a render never returns before calling every due callback |

A `play.timer_period` of `0` means that no sample has been started since the last reset. All other fields except `pan` and `level` must then be `0`.

### 4.7 DMC Sample RAM

The last `dmc_memory_bytes` bytes of the state. Any content is valid.

## 5. Validation

### 5.1 Saving

Checks run in this order. On failure, neither `out_data` nor `out_written` is written.

| Check | Status on failure |
| :--- | :--- |
| `ctx` and `out_data` are not `NULL`; `ctx` is not rendering | `MOJO8_ERR_INVALID_ARG` |
| `out_size >= mojo8_state_size(ctx)` | `MOJO8_ERR_BUFFER_TOO_SMALL` |

### 5.2 Loading

Checks run in this order, and the first failure decides the status.

| Check | Status on failure |
| :--- | :--- |
| `ctx` and `data` are not `NULL`; `ctx` is not rendering | `MOJO8_ERR_INVALID_ARG` |
| At least the 8 magic bytes are present | `MOJO8_ERR_BUFFER_TOO_SMALL` |
| The magic is correct | `MOJO8_ERR_INVALID_STATE` |
| The whole header is present | `MOJO8_ERR_BUFFER_TOO_SMALL` |
| The version is `1` | `MOJO8_ERR_UNSUPPORTED_VERSION` |
| The total size is at least 24 | `MOJO8_ERR_INVALID_STATE` |
| `size` is at least the total size | `MOJO8_ERR_BUFFER_TOO_SMALL` |
| The CRC is correct | `MOJO8_ERR_INVALID_STATE` |
| The total size equals `mojo8_state_size(ctx)`, and the config block matches | `MOJO8_ERR_CONFIG_MISMATCH` |
| Every payload field has a valid value (section 4) | `MOJO8_ERR_INVALID_STATE` |

The CRC detects accidental damage only; anyone can compute a valid CRC for a manipulated file. The field checks therefore do not rely on it. A state that passes them is always safe to render, but a crafted one may describe a situation that the API cannot produce.

### 5.3 Atomicity

A load reads the payload twice with the same code. The first pass checks every field and writes nothing to the context. Only if it finds no error does the second pass store the values. A failed load therefore leaves the context exactly as it was, and no temporary copy of the state is needed.

The caller must not change `data` during the call.

## 6. Memory and Cost

* Saving and loading call neither the configured allocator nor `malloc`. They use a small, fixed amount of stack.
* `mojo8_config_validate()` rejects a config with `MOJO8_ERR_INVALID_CONFIG` if its serialized state would not fit in `size_t`. `mojo8_state_size()` therefore never overflows for an existing context.
* The time grows linearly with the state size. The CRC is computed four bits at a time from a constant 16-entry table.
