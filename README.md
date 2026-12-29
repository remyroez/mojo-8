# MOJO-8

**MOJO-8** is a dependency-free **C11** video and audio library designed to power hardware-accurate 8-bit fantasy consoles.

> **Core Concept — "Emulator as Game Engine":**
> Instead of forcing game developers onto a real 8-bit CPU assembly/SDK toolchain (which limits language choice and ergonomics) *or* ignoring authentic retro hardware limits altogether, MOJO-8 faithfully models 8-bit **video (PPU/VDP)** and **audio (APU/PSG)** constraints behind a clean, portable C API.

**[▶ Live Demo](https://remyroez.github.io/mojo-8/)**: the SDL3 sandbox running in your browser through WebAssembly.

## Design Goals

* **Pure C11 Core (`mojo8`)**: Zero external dependencies, no hidden global state, deterministic integer timing, and a clean C ABI easy to bind from C++, Rust, Zig, Lua, Go, Python, or WebAssembly.
* **Host-Agnostic Output**: MOJO-8 renders raw **8-bit palette-index framebuffers (`uint8_t`)** and raw `int16_t` PCM audio buffers. Master palettes, RGB pixel conversion, windowing, input, shaders, and audio devices belong entirely to the host (e.g., **SDL3**, **libretro / RetroArch**, or a custom game engine).
* **Save States Built In**: The complete video and audio state serializes to a portable, validated byte format without any allocation, ready for save states, rewind, and rollback. See the [state specification](docs/state-spec.md).
* **Configurable 8-bit Constraints**: Hosts define authentic limits through `mojo8_config_t`: resolution, tile & attribute-cell granularity, palette size, BG/OBJ sub-palettes, OAM & per-scanline sprite limits, and APU/PSG clock, channel layout, and mixer.
* **No Bundled Hardware Presets**: MOJO-8 does not include built-in hardware profiles, presets, or master palettes. See the [SDL3 sandbox](examples/sdl3_sandbox/README.md) for sample presets you can copy and adapt.

## Repository Layout

```text
mojo-8/
├── include/mojo8/          # Public C11 headers (<mojo8/mojo8.h>)
├── src/                    # Pure C11 core library implementation
├── examples/sdl3_sandbox/  # C++20 + SDL3 host sample (native and web): presets, master palettes, README.md
├── tests/                  # Pure C11 unit tests (CTest)
├── docs/architecture.md    # Hardware constraint architecture & roadmap
├── docs/video-spec.md      # Video PPU specification
├── docs/audio-spec.md      # Audio APU specification
├── docs/state-spec.md      # Save state format specification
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

See [`examples/sdl3_sandbox/README.md`](examples/sdl3_sandbox/README.md) for its keyboard controls, sample presets, and web build, or open the [live demo](https://remyroez.github.io/mojo-8/).

## License

Licensed under the [zlib License](LICENSE).
