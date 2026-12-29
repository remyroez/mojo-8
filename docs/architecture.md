# MOJO-8 Architecture & Design

## 1. Vision: Emulator as Game Engine

Many modern fantasy consoles and retro-styled engines either:
1. Emulate an actual historical CPU, forcing developers into restrictive legacy SDKs or assembly; or
2. Provide a freeform 2D pixel canvas that ignores the real visual and sonic rules of 8-bit hardware (per-cell palette attributes, separate BG/OBJ sub-palettes, per-scanline sprite limits, hardware PSG/APU channel and DAC constraints).

**MOJO-8** separates **game logic** from **8-bit audio/video hardware emulation**:
* Game engines and games can be written in any language with C FFI support.
* All visual and audio output passes through MOJO-8's authentic 8-bit video (PPU/VDP) and audio (APU/PSG) pipeline, enforcing the physical limits the host configures.
* Actual presentation to displays and speakers is delegated to the host (**SDL3**, **libretro**, WebAssembly canvas/AudioWorklet, etc.).

## 2. Core Principles

| Principle | Concrete Rule |
| :--- | :--- |
| **Pure C11 Core** | `include/mojo8/` and `src/` compile strictly as ISO C11 (`-std=c11`, no GNU extensions) with zero third-party dependencies and no `libm` requirement in the core synthesis loop. |
| **No Hidden Global State** | All mutable hardware state lives inside an opaque `mojo8_context_t`. Multiple independent instances can coexist safely (essential for unit tests, split-screen, and deterministic rollback/serialization). |
| **Host-Agnostic I/O** | MOJO-8 never touches windows, OS audio devices, filesystems, or threads. Callers pull 8-bit palette indices (`uint8_t`) and `int16_t` PCM frames. Master palettes, RGB conversion, and frame pacing belong to the host. |
| **Deterministic Timing** | Frame stepping and audio phase accumulation use deterministic integer math so libretro cores, replays, and automated tests produce bit-identical results across platforms. |
| **Config-Driven Constraints** | Every limit (resolution, tile size, attribute granularity, palette layout, OAM & scanline sprite limits, audio channels) is configured via `mojo8_config_t`. The core bundles no presets. |

## 3. Hardware Configuration

`mojo8_config_t` groups the constraints a host chooses, and `mojo8_config_validate()` checks them:

| Member | Constraints |
| :--- | :--- |
| `video` (`mojo8_video_config_t`) | Resolution, tile size, attribute cell size, palette size (up to 256), BG/OBJ sub-palettes, sprites total / per scanline |
| `audio` (`mojo8_audio_config_t`) | Sample rate, output channels, pulse / triangle / noise / wave / DPCM channel counts, DAC bits |
| `allocator` (`mojo8_allocator_t`) | Optional custom allocator (set both callbacks or neither) |

Hardware presets and master palettes live in hosts and samples, not in the core. See [`examples/sdl3_sandbox/README.md`](../examples/sdl3_sandbox/README.md) for three sample presets.

## 4. Host Integration Model

### SDL3 Host (`examples/sdl3_sandbox/`)
1. Fill a `mojo8_config_t` (the sandbox uses its own presets) and create a `mojo8_context_t` with `mojo8_create()`.
2. Allocate a `uint8_t` index buffer and an `XRGB8888` `SDL_Texture` (`SDL_TEXTUREACCESS_STREAMING`, `SDL_SCALEMODE_NEAREST`) matching `mojo8_video_get_size()`.
3. Open an `SDL_AudioStream` (`SDL_AUDIO_S16`) matching `config.audio.sample_rate` and `config.audio.output_channels`.
4. Each frame: update game/engine state → write MOJO-8 registers/VRAM → `mojo8_step_frame()` → `mojo8_video_render()` → convert indices to `XRGB8888` with the host master palette → `mojo8_audio_render()`.

### libretro Core (Planned Host)
* `retro_get_system_av_info`: `width`, `height`, and `sample_rate` come from `mojo8_config_t`; the frame rate comes from the host.
* `retro_run`: steps game logic + `mojo8_step_frame()`, renders palette indices, converts them with the host master palette (to `XRGB8888` or `RGB565`) for `video_cb`, renders PCM to `audio_batch_cb`.
* `retro_serialize` / `retro_unserialize`: clean snapshot of `mojo8_context_t` state (no internal pointers inside serialized hardware RAM).

## 5. Development Roadmap

1. **Phase 0 — Foundation (Current)**
   * Pure C11 build, Nix Flake reproducibility, `mojo8_config_t` validation, palette-index output, deterministic integer pulse synthesizer, SDL3 sandbox, CTest suite.
2. **Phase 1 — Authentic Tile & Sprite Video Pipeline (PPU/VDP)**
   * CHR pattern tables (2bpp / 4bpp planar tiles), nametables with hardware scrolling, attribute tables (per-16×16 or per-8×8 cell palette rules), BG/OBJ palette RAM with transparent index 0, OAM sprite evaluation with per-scanline sprite limit & overflow flag, scanline raster callback (for HBlank raster effects / split-screen scrolling!).
3. **Phase 2 — Authentic 8-bit Audio Pipeline (APU/PSG)**
   * Pulse (duty, envelope, sweep, length counter), Triangle (4-bit 32-step waveform), Noise (15-bit LFSR with metallic/short mode), Wave table / DPCM channels, authentic non-linear hardware mixer curve & low-pass/high-pass filtering.
4. **Phase 3 — Ecosystem & Integration**
   * State serialization API (save states / rewind), C ABI stability checks, libretro reference sample.
