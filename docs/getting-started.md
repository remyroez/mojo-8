# Getting Started with MOJO-8

This guide goes from an empty screen to a scrolling background, a moving sprite, and a note that stays in sync with the picture. It follows [`examples/getting_started/main.c`](../examples/getting_started/main.c), a complete C11 program that needs nothing but MOJO-8. The excerpts below leave out its error checks.

Compile and run it from the repository root:

```bash
cc -std=c11 -Iinclude examples/getting_started/main.c src/*.c -o getting_started
./getting_started
```

The program opens no window. It checks the pixels and samples that a real host would show and play, and exits with a nonzero status if they are wrong. To put them on screen and through the speakers, see the [SDL3](../examples/sdl3_sandbox/README.md) and [libretro](../examples/libretro_sandbox/README.md) sandboxes.

## 1. Create a Context

A `mojo8_config_t` describes the machine: screen and tile size, number of palettes and sprites, sound channels, and so on. It is fixed once `mojo8_create()` returns. The sample uses NES-like limits with two nametables and 60000/1001 (about 59.94) frames per second. The frame rate is not part of the config, because the host decides when a frame happens.

Every function that can fail returns a `mojo8_status_t`. A failed call changes nothing, so check the result while you develop: a wrong index otherwise just looks like a missing tile.

## 2. One Tile

A background tile reaches the screen through three pieces of VRAM:

| Piece | What it holds | Function |
| :--- | :--- | :--- |
| Pattern table | The tile's pixels, as colors `0` to `3` of a sub-palette | `mojo8_video_set_pattern_tile()` |
| BG sub-palette | The master palette index for each of those colors | `mojo8_video_set_bg_palette()` |
| Nametable | Which tile goes where | `mojo8_video_set_nametable_tile()` |

```c
mojo8_video_set_pattern_tile(ctx, 0U, TILE_BRICK, k_brick, sizeof(k_brick));
mojo8_video_set_bg_palette(ctx, 0U, palette, 4U);
mojo8_video_set_backdrop_color(ctx, COLOR_SKY);
mojo8_video_set_nametable_tile(ctx, nametable, x, GROUND_ROW, TILE_BRICK);
```

Color `0` is always transparent. Where nothing else is drawn, the backdrop color shows. The rendered frame holds master palette indices, and the host maps them to RGB.

Each attribute cell, 16×16 pixels here, selects one BG sub-palette for all its tiles. Cells start with sub-palette `0`; use `mojo8_video_set_nametable_block()` to change one.

## 3. One Sprite

Sprites use the same kind of pattern tile, but have their own sub-palettes. Load both once, then write the sprite's entry whenever it moves:

```c
const mojo8_sprite_t ball = {
    .x = (uint16_t)x, .y = BALL_Y,
    .tile_index = TILE_BALL,
    .palette = 0U,
};
mojo8_video_set_sprite(ctx, 0U, &ball);
```

All sprites start hidden. To hide one again, set its `y` to `MOJO8_SPRITE_HIDDEN_Y`. If more sprites share a scanline than `max_sprites_per_scanline` allows, those with the highest indices are not drawn on that line, as on real hardware.

Coordinates are unsigned, so by default a sprite cannot be partly off the left or top edge. [`mojo8_video_set_sprite_offset()`](video-spec.md#52-position) shifts all sprites to make that possible.

## 4. Scrolling

```c
mojo8_video_set_bg_scroll(ctx, scroll_x, 0U);
```

Scrolling moves the background only; sprites stay in screen coordinates. Any value is valid, because the position wraps around an area of 2×2 screens. The [mirroring mode](video-spec.md#42-mirroring) decides which nametable fills each quarter of that area. The sample puts its two nametables side by side with `MOJO8_MIRROR_VERTICAL`, which suits horizontal scrolling.

To keep a status bar still while the rest scrolls, change the scroll position from the [`on_scanline` callback](video-spec.md#10-frame-rendering-and-callbacks).

## 5. Keeping Picture and Sound in Sync

MOJO-8 has no clock that drives both video and audio. Three separate functions each do one job:

| Function | What it advances |
| :--- | :--- |
| `mojo8_step_frame()` | The frame counter, and nothing else |
| `mojo8_video_render()` | Nothing; it draws one picture from the current VRAM and registers |
| `mojo8_audio_render()` | The APU, by exactly the number of PCM frames you ask for |

Your loop ties them together. For each video frame, render one picture and one video frame's worth of sound:

```c
mojo8_step_frame(ctx);

/* Game logic: write registers, VRAM, and OAM. */

mojo8_video_render(ctx, s_frame, WIDTH);

pcm_remainder += SAMPLE_RATE * FPS_DEN;
const uint32_t pcm_frames = pcm_remainder / FPS_NUM;
pcm_remainder %= FPS_NUM;
mojo8_audio_render(ctx, s_pcm, pcm_frames);
```

The remainder matters when a video frame is not a whole number of PCM frames. At 44100 Hz and 59.94 fps it is 735.735, so the loop renders sometimes 735 and sometimes 736. Always rendering 735 would lose about 44 PCM frames per second, one second of sound in about 17 minutes. At exactly 60 fps, the result is always 735.

If you save states, save `pcm_remainder` with them. It belongs to the host, not to MOJO-8.

Two practical notes:

* **The sandboxes differ.** The [libretro sandbox](../examples/libretro_sandbox/README.md) works as described here, one frame of sound per frame of video. The [SDL3 sandbox](../examples/sdl3_sandbox/README.md) renders sound whenever its queue runs low, up to about 67 ms ahead, and its song advances with the sound instead of the picture. That suits background music, but a sound effect triggered by game logic would not line up with a fixed video frame.
* **Real devices drift.** A display and a sound card never run at exactly the same speed, so the audio queue slowly grows or shrinks. Adjust the playback speed very slightly to keep the queue near a target length. Do not change how much MOJO-8 renders per frame, or replays will no longer match.

## 6. Changing a Note Without Restarting It

`mojo8_audio_set_pulse()` replaces all parameters of a channel, so keep the struct and modify it. Most fields are plain values. A few are one-shot triggers, which start something each time they are written as `true`:

| Trigger | Effect |
| :--- | :--- |
| `envelope.restart` | Restarts the volume fade from full volume |
| `reset_phase` | Restarts the waveform |
| `reload_length` | Reloads the length counter |
| `sweep.reload` | Restarts the sweep's timing |

Set the triggers you need when a note starts, and clear them right after the call:

```c
pulse->envelope.restart = true;
pulse->reset_phase = true;
mojo8_audio_set_pulse(ctx, 0U, pulse);
pulse->envelope.restart = false;
pulse->reset_phase = false;
```

The note can then change pitch without starting over:

```c
pulse->timer_period = mojo8_audio_mhz_to_pulse_period(CLOCK_HZ, 660000U); /* 660 Hz */
mojo8_audio_set_pulse(ctx, 0U, pulse);
```

If `envelope.restart` were still `true` here, the fade would jump back to full volume and the slide would sound like a second note. The triangle and noise channels have triggers too; see [Channel Parameters](audio-spec.md#4-channel-parameters).

Envelopes need a frame sequencer. With `MOJO8_AUDIO_FRAME_SEQ_OFF`, set `envelope.constant_volume` to `true` and write the volume yourself.

## Screens Larger than 2×2 Nametables

The nametables can hold at most 2×2 screens, but a map can be any size. As on real consoles, the host keeps the map and writes each new column or row just before it scrolls into view:

* Use at least two nametables to scroll along one axis (`MOJO8_MIRROR_VERTICAL` for horizontal scrolling, `MOJO8_MIRROR_HORIZONTAL` for vertical) and four with `MOJO8_MIRROR_FOUR_SCREEN` to scroll along both. A single nametable has no off-screen space to write to.
* With two nametables side by side, map column `c` belongs in nametable `(c / tile_cols) % 2`, at column `c % tile_cols`. Rows work the same way.
* Work in whole attribute cells, 2×2 tiles here, and write their sub-palettes along with the tiles.

[Super FES Bros.](https://github.com/remyroez/fes/tree/main/examples/carts/super_fes_bros), a sample game for the fantasy console [FES](https://github.com/remyroez/fes), scrolls its stages this way. See [Background Plane](video-spec.md#4-background-plane) for the exact rules.

## Where to Go Next

* [Video specification](video-spec.md): priority, sprite limits, raster effects, and sprite 0 hit
* [Audio specification](audio-spec.md): every channel, the mixers, and the output filter
* [State specification](state-spec.md): save states, rewind, and rollback
* [`presets.hpp`](../examples/common/presets.hpp): three sample machines and master palettes to copy and adapt
