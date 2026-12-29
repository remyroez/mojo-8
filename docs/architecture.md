# MOJO-8 Architecture & Design

## 1. Vision: Emulator as Game Engine

Many modern fantasy consoles and retro-styled engines either:
1. Emulate an actual historical CPU, forcing developers into restrictive legacy SDKs or assembly; or
2. Provide a freeform 2D pixel canvas that ignores the real visual and sonic rules of 8-bit hardware (per-cell palette attributes, separate BG/OBJ sub-palettes, per-scanline sprite limits, hardware PSG/APU channel and DAC constraints).

**MOJO-8** separates **game logic** from **8-bit audio/video hardware emulation**:
* Game engines (such as **FES — Fantasy Entertainment System**) and games can be written in any language with C FFI support.
* All visual and audio output passes through MOJO-8's authentic 8-bit video (PPU/VDP) and audio (APU/PSG) pipeline, enforcing the chosen hardware profile's physical limits.
* Actual presentation to displays and speakers is delegated to the host (**SDL3**, **libretro**, WebAssembly canvas/AudioWorklet, etc.).

## 2. Core Principles

| Principle | Concrete Rule |
| :--- | :--- |
| **Pure C11 Core** | `include/mojo8/` and `src/` compile strictly as ISO C11 (`-std=c11`, no GNU extensions) with zero third-party dependencies and no `libm` requirement in the core synthesis loop. |
| **No Hidden Global State** | All mutable hardware state lives inside an opaque `mojo8_context_t`. Multiple independent instances can coexist safely (essential for unit tests, split-screen, and deterministic rollback/serialization). |
| **Host-Agnostic I/O** | MOJO-8 never touches windows, OS audio devices, filesystems, or threads. Callers pull rendered pixels (`XRGB8888`, `RGBA8888`, `RGB565`) and `int16_t` PCM frames. |
| **Deterministic Timing** | Frame stepping and audio phase accumulation use deterministic integer math so libretro cores, replays, and automated tests produce bit-identical results across platforms. |
| **Profile-Driven Constraints** | Every limit (resolution, tile size, attribute granularity, palette layout, OAM & scanline sprite limits, audio channels) is configured via `mojo8_profile_t`. |

## 3. Target Hardware Profile Matrix

| Parameter | `MOJO8_PRESET_FES_NES` (FES Baseline) | `MOJO8_PRESET_HANDHELD_8` | `MOJO8_PRESET_MASTER_8` |
| :--- | :--- | :--- | :--- |
| Resolution | `256 × 240` | `160 × 144` | `256 × 192` |
| Tile Size | `8 × 8` | `8 × 8` | `8 × 8` |
| Attribute Cell | `16 × 16` | `8 × 8` | `8 × 8` |
| Master Palette | 64 colors (2C02-class) | 4 shades (DMG-class) | 64 colors (RGB222) |
| Sub-Palettes | 4 BG × 4 + 4 OBJ × 4 | 1 BG × 4 + 2 OBJ × 4 | 1 BG × 16 + 1 OBJ × 16 |
| Sprites (Total / Line) | `64 / 8` | `40 / 10` | `64 / 8` |
| Audio Channels | 2 Pulse, 1 Tri, 1 Noise, 1 DPCM | 2 Pulse, 1 Wave, 1 Noise | 3 Square, 1 Noise |
| Channel DAC | 4-bit | 4-bit | 4-bit |

## 4. Host Integration Model

### SDL3 Host (`examples/sdl3_sandbox/`)
1. Create `mojo8_context_t` with a preset or custom `mojo8_profile_t`.
2. Allocate an `SDL_Texture` (`SDL_TEXTUREACCESS_STREAMING`, `SDL_SCALEMODE_NEAREST`) matching `mojo8_video_get_size()`.
3. Open an `SDL_AudioStream` (`SDL_AUDIO_S16`) matching `profile->audio.sample_rate` and `output_channels`.
4. Each frame: update game/engine state → write MOJO-8 registers/VRAM → `mojo8_step_frame()` → `mojo8_video_render()` → `mojo8_audio_render()`.

### libretro Core (Planned Host)
* `retro_get_system_av_info`: directly populated from `mojo8_profile_t` (`width`, `height`, `target_fps_num / target_fps_den`, `sample_rate`).
* `retro_run`: steps game logic + `mojo8_step_frame()`, renders framebuffer (`XRGB8888` or `RGB565`) to `video_cb`, renders PCM to `audio_batch_cb`.
* `retro_serialize` / `retro_unserialize`: clean snapshot of `mojo8_context_t` state (no internal pointers inside serialized hardware RAM).

## 5. Development Roadmap

1. **Phase 0 — Foundation (Current)**
   * Pure C11 build, Nix Flake reproducibility, `mojo8_profile_t` validation & presets, pixel format output, deterministic integer pulse synthesizer, SDL3 sandbox, CTest suite.
2. **Phase 1 — Authentic Tile & Sprite Video Pipeline (PPU/VDP)**
   * CHR pattern tables (2bpp / 4bpp planar tiles), nametables with hardware scrolling, attribute tables (per-16×16 or per-8×8 cell palette rules), BG/OBJ palette RAM with transparent index 0, OAM sprite evaluation with per-scanline sprite limit & overflow flag, scanline raster callback (for HBlank raster effects / split-screen scrolling!).
3. **Phase 2 — Authentic 8-bit Audio Pipeline (APU/PSG)**
   * Pulse (duty, envelope, sweep, length counter), Triangle (4-bit 32-step waveform), Noise (15-bit LFSR with metallic/short mode), Wave table / DPCM channels, authentic non-linear hardware mixer curve & low-pass/high-pass filtering.
4. **Phase 3 — FES Integration & Ecosystem**
   * State serialization API (save states / rewind), C ABI stability checks, libretro reference sample, and integration as the AV core for **FES (Fantasy Entertainment System)**.
