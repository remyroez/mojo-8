# MOJO-8

**MOJO-8** is a dependency-free **C11** video and audio library designed to power hardware-accurate 8-bit fantasy consoles—including the upcoming **FES (Fantasy Entertainment System)**.

> **Core Concept — "Emulator as Game Engine":**
> Instead of forcing game developers onto a real 8-bit CPU assembly/SDK toolchain (which limits language choice and ergonomics) *or* ignoring authentic retro hardware limits altogether, MOJO-8 faithfully models 8-bit **video (PPU/VDP)** and **audio (APU/PSG)** constraints behind a clean, portable C API.

## Design Goals

* **Pure C11 Core (`mojo8`)**: Zero external dependencies, no hidden global state, deterministic integer timing, and a clean C ABI easy to bind from C++, Rust, Zig, Lua, Go, Python, or WebAssembly.
* **Host-Agnostic Output**: MOJO-8 renders raw framebuffers (`XRGB8888`, `RGBA8888`, `RGB565`) and raw `int16_t` PCM audio buffers. Windowing, input, shaders, and audio device output belong entirely to the host (e.g., **SDL3**, **libretro / RetroArch**, or a custom game engine).
* **Configurable 8-bit Hardware Profiles**: Switch or define authentic constraints—resolution, tile & attribute-cell granularity, master palette, BG/OBJ sub-palettes, OAM & per-scanline sprite limits, and PSG/APU channel layouts. Built-in presets include:
  * `MOJO8_PRESET_FES_NES` — 256×240, 8×8 tiles, 16×16 attribute cells, 64-color master palette, 4 BG + 4 OBJ palettes, 64 sprites (8/scanline), 2 Pulse + Triangle + Noise + DPCM.
  * `MOJO8_PRESET_HANDHELD_8` — 160×144, 4-shade handheld palette, 40 sprites (10/scanline).
  * `MOJO8_PRESET_MASTER_8` — 256×192, 64-color RGB222 palette, 8×8 attribute cells, 64 sprites (8/scanline).

## Repository Layout

```text
mojo-8/
├── include/mojo8/          # Public C11 headers (<mojo8/mojo8.h>)
├── src/                    # Pure C11 core library implementation
├── examples/sdl3_sandbox/  # C++20 + SDL3 host sample application
├── tests/                  # Pure C11 unit tests (CTest)
├── docs/architecture.md    # Hardware constraint architecture & roadmap
├── flake.nix               # Reproducible Nix dev shell (CMake, Ninja, SDL3, clang-tools)
└── CMakePresets.json       # debug / release / sanitize build presets
```

## Quick Start

### With Nix Flakes + direnv (Recommended)

```bash
direnv allow
# Or without direnv:
nix develop

cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

### Without Nix

Ensure you have a C11 compiler, C++20 compiler (for examples), CMake 3.21+, Ninja, and SDL3 installed, then run:

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

To build **only the pure C11 library** without SDL3 or C++:

```bash
cmake -B build/core -DMOJO8_BUILD_EXAMPLES=OFF -DMOJO8_BUILD_TESTS=ON
cmake --build build/core
ctest --test-dir build/core --output-on-failure
```

### Running the SDL3 Sandbox

```bash
./build/debug/examples/sdl3_sandbox/mojo8_sdl3_sandbox
```

Controls:
* `1` — Switch to **FES-NES** profile (`256×240`)
* `2` — Switch to **Handheld-8** profile (`160×144`)
* `3` — Switch to **Master-8** profile (`256×192`)
* `M` — Toggle audio mute
* `Esc` — Quit

## License

Licensed under the [zlib License](LICENSE).
