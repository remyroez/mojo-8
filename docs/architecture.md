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
| **Config-Driven Constraints** | Every limit (resolution, tile size, attribute granularity, palette layout, OAM & scanline sprite limits, audio clock, channels, mixer) is configured via `mojo8_config_t`. The core bundles no presets. |

## 3. Hardware Configuration

`mojo8_config_t` groups the constraints a host chooses, and `mojo8_config_validate()` checks them:

| Member | Constraints |
| :--- | :--- |
| `video` (`mojo8_video_config_t`) | Resolution, tile size, attribute cell size, palette size (up to 256), BG/OBJ sub-palettes, pattern tables, nametables (1–4), sprites total / per scanline, optional raster callbacks |
| `audio` (`mojo8_audio_config_t`) | Sample rate, APU clock, output channels, pulse / triangle / noise / DMC channel counts, DMC sample RAM, mixer, frame sequencer mode, output filter, optional DMC finish callback |
| `allocator` (`mojo8_allocator_t`) | Optional custom allocator (set both callbacks or neither) |

Hardware presets and master palettes live in hosts and samples, not in the core. [`examples/common/presets.hpp`](../examples/common/presets.hpp) defines three sample presets, [compared in the SDL3 sandbox README](../examples/sdl3_sandbox/README.md#preset-specifications).

## 4. Video Pipeline

The PPU renders one scanline at a time from VRAM owned by the context: pattern tables, nametables (tile and block tables), BG/OBJ palettes, and OAM. All VRAM is allocated in `mojo8_create()`; nothing is allocated per frame. Hosts write VRAM and registers through `mojo8_video_*` functions, including from the `on_scanline` callback for raster effects such as split-screen scrolling.

[`docs/video-spec.md`](video-spec.md) is the authoritative specification of the data model, rendering rules, and status flags.

## 5. Audio Pipeline

The APU simulates every channel cycle by cycle from the configured clock, averages the levels over each PCM frame, and mixes them per output bus. The frame sequencer clocks envelopes, sweeps, and length / linear counters. Channel state and DMC sample RAM are allocated in `mojo8_create()`, and the whole path uses integer math only. Hosts write channel parameters through `mojo8_audio_*` functions, including from the `on_dmc_finish` callback to chain samples.

[`docs/audio-spec.md`](audio-spec.md) is the authoritative specification of the channels, mixers, filter, and timing.

## 6. State Serialization

`mojo8_state_save()` and `mojo8_state_load()` convert the complete runtime state of a context to and from a portable, versioned byte format. The size is constant for a given config, neither function allocates, and a failed load leaves the context unchanged, which makes them suitable for save states, rewind, and rollback. Callbacks, the allocator, and mute stay under the host's control and are not part of a state.

[`docs/state-spec.md`](state-spec.md) is the authoritative specification of the format and its validation rules.

## 7. Host Integration Model

Both sample hosts run the same presets, demo scene, and demo song from `examples/common/`, which depends on neither SDL3 nor libretro.

### SDL3 Host (`examples/sdl3_sandbox/`)
1. Fill a `mojo8_config_t` (the sandbox uses its own presets) and create a `mojo8_context_t` with `mojo8_create()`.
2. Allocate a `uint8_t` index buffer and an `XRGB8888` `SDL_Texture` (`SDL_TEXTUREACCESS_STREAMING`, `SDL_SCALEMODE_NEAREST`) matching `mojo8_video_get_size()`.
3. Upload pattern tiles, palettes, nametables, and DMC samples, and set registers such as mirroring and the sprite offset.
4. Open an `SDL_AudioStream` (`SDL_AUDIO_S16`) matching `config.audio.sample_rate` and `config.audio.output_channels`.
5. Each frame: `mojo8_step_frame()` → update game/engine state → write MOJO-8 registers, VRAM, and OAM → `mojo8_video_render()` → convert indices to `XRGB8888` with the host master palette → `mojo8_audio_render()` until enough PCM is queued.

### libretro Core (`examples/libretro_sandbox/`)
* `retro_get_system_av_info`: `width`, `height`, and `sample_rate` come from `mojo8_config_t`; the frame rate comes from the host.
* `retro_run`: steps game logic + `mojo8_step_frame()`, renders palette indices, converts them with the host master palette (to `XRGB8888` or `RGB565`) for `video_cb`, renders PCM to `audio_batch_cb`.
* `retro_serialize_size` / `retro_serialize` / `retro_unserialize`: map to `mojo8_state_size()`, `mojo8_state_save()`, and `mojo8_state_load()`. The core adds its own game state: the sandbox stores the preset and song position in front of the MOJO-8 state. See the [state serialization specification](state-spec.md#22-libretro).

See [`examples/libretro_sandbox/README.md`](../examples/libretro_sandbox/README.md) for how to build it and run it in RetroArch.

## 8. Development Roadmap

1. **Phase 0 — Foundation (Done)**
   * Pure C11 build, Nix Flake reproducibility, `mojo8_config_t` validation, palette-index output, deterministic integer pulse synthesizer, SDL3 sandbox, CTest suite.
2. **Phase 1 — Authentic Tile & Sprite Video Pipeline (Done)**
   * Uncompressed pattern tables, nametables with four mirroring modes and hardware scrolling, block (attribute) tables, BG/OBJ palettes with transparent index 0, OAM evaluation with per-scanline limit and overflow flag, 8×8 / 8×16 sprites, sprite 0 hit, and scanline callbacks. See the [video specification](video-spec.md).
3. **Phase 2 — Authentic 8-bit Audio Pipeline (APU/PSG, Done)**
   * Any number of Pulse (duty, envelope, sweep, length counter), Triangle (32-step, linear counter), Noise (15-bit LFSR with long and short modes), and DMC (1-bit DPCM) channels, 4-step / 5-step frame sequencer, NES nonlinear and linear mixers, per-channel panning, and high-pass / low-pass filtering. See the [audio specification](audio-spec.md).
4. **Phase 3 — Ecosystem & Integration (Done)**
   * State serialization API for save states, rewind, and rollback. See the [state serialization specification](state-spec.md).
   * libretro reference core sharing its demo with the SDL3 sandbox through `examples/common/`. See the [libretro sandbox](../examples/libretro_sandbox/README.md).
   * Deterministic [single-header distribution](../README.md#single-header) for C11 and C++11 or later, generated by `scripts/amalgamate.py`.
   * Packaging as an installable CMake package, a pkg-config module, and Nix flake packages, checked by a downstream consumer project in CI.
   * C ABI checks: shared libraries export only the `MOJO8_API` functions listed in [`abi/symbols.txt`](../abi/symbols.txt). `scripts/check_abi.py` compares the manifest with the public headers and with the built `.so`, `.dylib`, and `.dll` in CI. Before 1.0 the `SOVERSION` is `major.minor`, because minor versions may break the ABI.

### Next (`v0.2` Candidates)

* Rename `on_dmc_finish`, which is called only for samples started with `irq_enabled` ([#2](https://github.com/remyroez/mojo-8/issues/2)).
* Add a `CHANGELOG.md`, because `v0.2` may be the first version to break the ABI.
* Consider more inspection and bulk-transfer functions where a real host needs them, such as reading back DMC sample RAM or writing one nametable column.

### Later (Before 1.0 or on Demand)

* **To decide before `v1.0` fixes the ABI**: nametable extensions for the GBC and Master System, such as per-tile flip and priority bits. They would affect both the API and the state format.
* **On demand**: other features the specifications list as [not yet modeled](video-spec.md#13-mapping-to-real-consoles), such as the SN76489's logarithmic volume and the DMG window layer and wave channel.
* **Quality**: split the unit tests by subsystem, and fuzz `mojo8_state_load()`.

### Non-Goals

* CPU emulation.
* Built-in hardware presets or master palettes.
* Windows, input, and audio device I/O.
* A game loop, camera, or large-map manager in the core. Hosts can stream large maps through the nametables, as the [getting started guide](getting-started.md#screens-larger-than-22-nametables) outlines.
* A cycle-accurate PPU, including register changes in the middle of a scanline.
