# MOJO-8 SDL3 Sandbox

A small C++20 + SDL3 host that shows how to put MOJO-8 on screen and through the speakers. The core library only knows about hardware constraints, palette indices, and PCM samples. This host supplies the rest:

* **Configuration**: fills a `mojo8_config_t` from one of its own presets and passes it to `mojo8_create()`.
* **Presets and master palettes**: defined in [`presets.hpp`](presets.hpp), along with the target frame rate. They are samples to copy and adapt, not part of the MOJO-8 API.
* **Video**: the demo scene writes VRAM and registers, then `mojo8_video_render()` writes a `uint8_t` palette-index framebuffer. The host looks up each index in its master palette and uploads the result as an `XRGB8888` SDL texture.
* **Audio**: `mojo8_audio_render()` writes `int16_t` PCM, which the host queues on an `SDL_AudioStream`. On every display refresh, the host tops the queue up to four 1/60 s ticks (about 67 ms), rendering at most four ticks at a time. This absorbs refresh rates somewhat below 60 Hz and short hitches, but the sound gaps if a refresh takes longer than the queued audio lasts.

## The Demo Scene

Every pixel comes from the real MOJO-8 PPU. The scene in [`demo_scene.hpp`](demo_scene.hpp) only writes pattern tables, palettes, nametables, OAM, and scroll registers; the host never draws into the framebuffer. It shows:

* **Tiles and nametables**: 8×8 pattern tiles arranged in 16×16 metatiles. Console-8 scrolls seamlessly across two nametables with vertical mirroring; the other presets wrap a single nametable.
* **Attribute blocks**: Console-8 picks one of four BG sub-palettes per 16×16 cell. Handheld-8 and Master-8 have a single BG palette, so Master-8 gets its variety from 16-color tiles instead.
* **Split-screen scrolling**: the `on_scanline` callback keeps the status bar fixed, scrolls the sky at quarter speed, and scrolls the playfield at full speed. It also changes the backdrop color per line for the sky gradient (Handheld-8 keeps a single shade).
* **Palette animation**: stars twinkle by rewriting one palette entry (Console-8 and Master-8).
* **Sprites**: the robot runs in front of the background, the ghost passes behind pipes and bushes (`BEHIND_BG`), and the ghost, slimes, and gem are built from mirrored tiles (`FLIP_H` / `FLIP_V`).
* **Per-scanline sprite limit**: the coin row has four more sprites than fit on a line, so some always drop out. The OAM order rotates, which moves the gap along the row. `OVF` in the status bar shows the sprite overflow flag.

## The Demo Song

The sequencer in [`demo_audio.hpp`](demo_audio.hpp) only writes APU registers and DMC sample RAM. It advances with the audio it renders, so the tempo does not depend on the display's refresh rate. One eight-bar song adapts to each preset:

| Part | Console-8 | Handheld-8 | Master-8 |
| :--- | :--- | :--- | :--- |
| Melody | Pulse 0, hardware envelope | Pulse 0, hardware envelope | Pulse 0, volume written every tick |
| Harmony | Pulse 1 | Pulse 1, moving between left and right | Pulse 2, fast chord arpeggio |
| Bass | Triangle, gated by the linear counter | None | Pulse 1 |
| Snare and hi-hat | Noise, long and short mode | Noise, long and short mode | Noise, long and short mode |
| Kick and tom | DMC samples | Low-pitched noise | Low-pitched noise |

The host synthesizes the kick and tom at startup, encodes them as 1-bit DPCM, and uploads them to the DMC RAM.

## Build & Run

From the repository root, inside the Nix dev shell (`direnv allow` or `nix develop`):

```bash
cmake --preset debug
cmake --build --preset debug --target mojo8_sdl3_sandbox
./build/debug/examples/sdl3_sandbox/mojo8_sdl3_sandbox
```

See the [root README](../../README.md#quick-start) for building without Nix.

## Controls

| Key | Action |
| :--- | :--- |
| `1` | Switch to **Console-8** |
| `2` | Switch to **Handheld-8** |
| `3` | Switch to **Master-8** |
| `M` | Toggle audio mute |
| `F5` | Save the current state (one slot, kept in memory) |
| `F8` | Load the saved state |
| `Esc` | Quit |

Switching presets clears the save slot, because a state only loads into a context with the same config. Mute is a host setting, so loading a state does not change it.

### How Save and Load Work

`F5` calls `mojo8_state_save()` and copies the song sequencer from [`demo_audio.hpp`](demo_audio.hpp), whose position lives in the host rather than in MOJO-8. The demo scene derives everything from `mojo8_get_frame_count()`, so it needs no copy of its own.

`F8` calls `mojo8_state_load()`, restores the sequencer, and clears the SDL audio stream so that audio queued before the load is not heard. See the [state serialization specification](../../docs/state-spec.md).

## Preset Specifications

| Parameter | Console-8 | Handheld-8 | Master-8 |
| :--- | :--- | :--- | :--- |
| Resolution | `256 × 240` | `160 × 144` | `256 × 192` |
| Tile Size | `8 × 8` | `8 × 8` | `8 × 8` |
| Attribute Cell | `16 × 16` | `8 × 8` | `8 × 8` |
| Pattern Tables | 2 × 256 tiles (BG / OBJ) | 1 × 256 tiles (shared) | 1 × 512 tiles (shared) |
| Nametables | 2 (vertical mirroring) | 1 (single-screen) | 1 (single-screen) |
| Master Palette | 64 colors (2C02-inspired) | 4 olive-green shades (DMG-inspired) | 64 colors (RGB222) |
| Sub-Palettes | 4 BG × 4 + 4 OBJ × 4 colors | 1 BG × 4 + 2 OBJ × 4 colors | 1 BG × 16 + 1 OBJ × 16 colors |
| Sprites (Total / Line) | `64 / 8` | `40 / 10` | `64 / 8` |
| Sprite Offset (X, Y) | `(0, +1)` | `(-8, -16)` | `(0, +1)` |
| Target FPS | 60 | 60 | 60 |
| APU Clock | 1789773 Hz | 4194304 Hz | 3579545 Hz |
| Audio Channels | 2 Pulse, 1 Triangle, 1 Noise, 1 DMC | 2 Pulse, 1 Noise | 3 Pulse, 1 Noise |
| DMC RAM | 4096 bytes | None | None |
| Mixer | NES nonlinear | Linear | Linear |
| Frame Sequencer | 4-step (240 Hz) | 4-step (240 Hz) | Off |
| Output Filter | On | On | On |
| Audio Output | 44100 Hz stereo | 44100 Hz stereo | 44100 Hz stereo |

The sprite offset and mirroring mode are registers rather than `mojo8_config_t` fields, so the host applies them after `mojo8_create()`. See the [video specification](../../docs/video-spec.md) and the [audio specification](../../docs/audio-spec.md) for what each parameter does.
