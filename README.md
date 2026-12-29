# MOJO-8

[![CI](https://github.com/remyroez/mojo-8/actions/workflows/ci.yml/badge.svg)](https://github.com/remyroez/mojo-8/actions/workflows/ci.yml)

**MOJO-8** is a dependency-free **C11** video and audio library designed to power hardware-accurate 8-bit fantasy consoles.

> **Core Concept — "Emulator as Game Engine":**
> Instead of forcing game developers onto a real 8-bit CPU assembly/SDK toolchain (which limits language choice and ergonomics) *or* ignoring authentic retro hardware limits altogether, MOJO-8 faithfully models 8-bit **video (PPU/VDP)** and **audio (APU/PSG)** constraints behind a clean, portable C API.

**[▶ Live Demo](https://remyroez.github.io/mojo-8/)**: the SDL3 sandbox running in your browser through WebAssembly.

## Design Goals

* **Pure C11 Core (`mojo8`)**: Zero external dependencies, no hidden global state, deterministic integer timing, and a clean C ABI easy to bind from C++, Rust, Zig, Lua, Go, Python, or WebAssembly.
* **Host-Agnostic Output**: MOJO-8 renders raw **8-bit palette-index framebuffers (`uint8_t`)** and raw `int16_t` PCM audio buffers. Master palettes, RGB pixel conversion, windowing, input, shaders, and audio devices belong entirely to the host (e.g., **SDL3**, **libretro / RetroArch**, or a custom game engine).
* **Save States Built In**: The complete video and audio state serializes to a portable, validated byte format without any allocation, ready for save states, rewind, and rollback. See the [state specification](docs/state-spec.md).
* **Configurable 8-bit Constraints**: Hosts define authentic limits through `mojo8_config_t`: resolution, tile & attribute-cell granularity, palette size, BG/OBJ sub-palettes, OAM & per-scanline sprite limits, and APU/PSG clock, channel layout, and mixer.
* **No Bundled Hardware Presets**: MOJO-8 does not include built-in hardware profiles, presets, or master palettes. See [`examples/common/presets.hpp`](examples/common/presets.hpp) for sample presets you can copy and adapt.

## Repository Layout

```text
mojo-8/
├── include/mojo8/          # Public C11 headers (<mojo8/mojo8.h>)
├── src/                    # Pure C11 core library implementation
├── single_header/mojo8.h   # Generated single-header distribution (do not edit)
├── scripts/amalgamate.py   # Generates single_header/mojo8.h from include/ and src/
├── examples/
│   ├── common/             # Shared by the hosts: presets, master palettes, demo scene, demo song
│   ├── sdl3_sandbox/       # C++20 + SDL3 host sample (native and web)
│   └── libretro_sandbox/   # C++20 libretro core sample for RetroArch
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

### Running the libretro Core in RetroArch

```bash
# macOS; the core is a .so on Linux and a .dll on Windows
/Applications/RetroArch.app/Contents/MacOS/RetroArch \
  -L ./build/debug/examples/libretro_sandbox/mojo8_sandbox_libretro.dylib
```

See [`examples/libretro_sandbox/README.md`](examples/libretro_sandbox/README.md) for other platforms, installation, controls, and save states.

## Single-Header Distribution

[`single_header/mojo8.h`](single_header/mojo8.h) contains the whole library, license included. Copy it into any C11 or C++11 (or later) project, include it wherever you need the API, and define `MOJO8_IMPLEMENTATION` in exactly **one** `.c` or `.cpp` file:

```c
#define MOJO8_IMPLEMENTATION
#include "mojo8.h"
```

To keep every function private to that file, also define `MOJO8_STATIC` there, before the first include of `mojo8.h`:

```c
#define MOJO8_STATIC
#define MOJO8_IMPLEMENTATION
#include "mojo8.h"
```

The file is generated. After changing `include/mojo8/` or `src/`, regenerate it with Python 3 (no packages needed):

```bash
python3 scripts/amalgamate.py          # Write single_header/mojo8.h
python3 scripts/amalgamate.py --check  # Exit with 1 if it is out of date (also run by CI)
```

## License

Licensed under the [zlib License](LICENSE).
