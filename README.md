# MOJO-8

[![CI](https://github.com/remyroez/mojo-8/actions/workflows/ci.yml/badge.svg)](https://github.com/remyroez/mojo-8/actions/workflows/ci.yml)

[日本語](README.ja.md)

**MOJO-8** is a dependency-free **C11** video and audio library designed to power hardware-accurate 8-bit fantasy consoles.

> **Core Concept — "Emulator as Game Engine":**
> Instead of forcing game developers onto a real 8-bit CPU assembly/SDK toolchain (which limits language choice and ergonomics) *or* ignoring authentic retro hardware limits altogether, MOJO-8 faithfully models 8-bit **video (PPU/VDP)** and **audio (APU/PSG)** constraints behind a clean, portable C API.

The MOJO-8 core is the PPU and APU only. Input, game logic, assets, windows, and audio devices belong to the host program. It is for developers who want to embed authentic retro constraints in their own process; it is not a complete game engine or a ready-to-play fantasy console.

**[▶ Live Demo](https://remyroez.github.io/mojo-8/)**: the SDL3 sandbox running in your browser through WebAssembly.

The same demo scene on the three [sample presets](examples/sdl3_sandbox/README.md#preset-specifications), at the same frame:

| Console-8 | Handheld-8 | Master-8 |
| :---: | :---: | :---: |
| ![Side-scrolling scene with a robot, a ghost, and green pipes under a blue gradient sky](docs/images/preset-console8.png) | ![The same scene on a smaller screen in four olive-green shades](docs/images/preset-handheld8.png) | ![The same scene in more saturated colors under a darker sky](docs/images/preset-master8.png) |
| 256 × 240, four 4-color BG palettes | 160 × 144, four shades | 256 × 192, one 16-color BG palette |

## Built with MOJO-8

* **[FES (Fantasy Entertainment System)](https://github.com/remyroez/fes)**: an NES-inspired fantasy console by the author of MOJO-8, with built-in editors and a three-stage side-scrolling game. It uses MOJO-8 unmodified for all video and audio, and adds the parts that MOJO-8 leaves to the host. **[▶ Play it in your browser](https://remyroez.github.io/fes/)**.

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
├── abi/symbols.txt         # Every function that the shared library exports
├── scripts/amalgamate.py   # Generates single_header/mojo8.h from include/ and src/
├── scripts/check_abi.py    # Checks headers and built libraries against abi/symbols.txt
├── examples/
│   ├── getting_started/    # Pure C11 program that docs/getting-started.md explains
│   ├── common/             # Shared by the hosts: presets, master palettes, demo scene, demo song
│   ├── sdl3_sandbox/       # C++20 + SDL3 host sample (native and web)
│   └── libretro_sandbox/   # C++20 libretro core sample for RetroArch
├── tests/                  # Pure C11 unit tests (CTest)
│   └── consumer/           # Standalone downstream project that checks the packaging
├── cmake/                  # Templates for the installed CMake package and mojo8.pc
├── docs/getting-started.md # Guide: a tile, a sprite, scrolling, and sound
├── docs/architecture.md    # Hardware constraint architecture & roadmap
├── docs/video-spec.md      # Video PPU specification
├── docs/audio-spec.md      # Audio APU specification
├── docs/state-spec.md      # Save state format specification
├── flake.nix               # Nix packages, overlay, and dev shell
└── CMakePresets.json       # debug / release / sanitize build presets
```

New to MOJO-8? Start with the [minimal example](#minimal-example), then follow the [getting started guide](docs/getting-started.md).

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

## Using MOJO-8 in Your Project

Pick whichever fits your build. Every option except the single header gives you `#include <mojo8/mojo8.h>`.

### Single Header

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

### CMake: `FetchContent` or `add_subdirectory`

```cmake
include(FetchContent)
FetchContent_Declare(
  mojo8
  GIT_REPOSITORY https://github.com/remyroez/mojo-8.git
  GIT_TAG v0.1.1 # Replace with the latest release tag.
)
FetchContent_MakeAvailable(mojo8)

target_link_libraries(my_console PRIVATE mojo8::mojo8)
```

With a vendored copy or a Git submodule, replace the `FetchContent` part with:

```cmake
add_subdirectory(third_party/mojo-8)
```

The examples, tests, and install rules are off by default in a subproject. Set `MOJO8_BUILD_SHARED` to `ON` for a shared library.

### CMake: Installed Package

Install the library, without SDL3 or a C++ compiler:

```bash
cmake -B build/install -DCMAKE_BUILD_TYPE=Release -DMOJO8_BUILD_EXAMPLES=OFF -DMOJO8_BUILD_TESTS=OFF
cmake --build build/install --config Release
cmake --install build/install --config Release --prefix "$HOME/.local"
```

Then find it from your project, adding `-DCMAKE_PREFIX_PATH="$HOME/.local"` if the prefix is not a system one:

```cmake
find_package(mojo8 0.1 CONFIG REQUIRED)
target_link_libraries(my_console PRIVATE mojo8::mojo8)
```

### pkg-config

The same installation provides `mojo8.pc`:

```bash
export PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig"
cc -std=c11 main.c $(pkg-config --cflags --libs mojo8) -o my_console
```

The directory is `lib64` instead of `lib` on some Linux distributions.

### Nix Flakes

The flake provides `packages.${system}.default` (static), `packages.${system}.mojo8-shared`, and `overlays.default`, which adds `pkgs.mojo8`. Both CMake and pkg-config find the package when it is in `buildInputs`:

```nix
{
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  inputs.mojo-8.url = "github:remyroez/mojo-8";

  outputs = { nixpkgs, mojo-8, ... }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs {
        inherit system;
        overlays = [ mojo-8.overlays.default ];
      };
    in
    {
      packages.${system}.default = pkgs.stdenv.mkDerivation {
        name = "my-console";
        src = ./.;
        nativeBuildInputs = [ pkgs.cmake pkgs.pkg-config ];
        buildInputs = [ pkgs.mojo8 ]; # Or, without the overlay: mojo-8.packages.${system}.default
      };
    };
}
```

### Minimal Example

One frame of video and audio in C11. With the single header, include `"mojo8.h"` as shown above instead. In C++, store the pulse parameters in a local variable and pass its address, because C++ does not allow taking the address of a compound literal; the designated initializers need C++20.

```c
#include <mojo8/mojo8.h>

#include <stdio.h>

static uint8_t frame[256 * 240]; /* Master palette indices; the host maps them to colors. */
static int16_t pcm[44100 / 60];  /* One 60 fps frame of mono audio. */

int main(void) {
    const mojo8_config_t config = {
        .video = {
            .width = 256, .height = 240,
            .tile_width = 8, .tile_height = 8,
            .attribute_cell_width = 16, .attribute_cell_height = 16,
            .palette_size = 64, .bg_palette_count = 4, .colors_per_palette = 4,
            .pattern_table_count = 1, .tiles_per_pattern_table = 256,
            .nametable_count = 1,
        },
        .audio = {
            .sample_rate = 44100, .clock_hz = 1789773,
            .output_channels = 1, .pulse_channels = 2,
        },
    };

    mojo8_context_t* ctx = NULL;
    if (mojo8_create(&config, &ctx) != MOJO8_OK) {
        return 1;
    }

    mojo8_video_set_backdrop_color(ctx, 33);
    mojo8_audio_set_pulse(ctx, 0, &(mojo8_pulse_params_t){
        .enabled = true,
        .timer_period = mojo8_audio_mhz_to_pulse_period(config.audio.clock_hz, 440000), /* 440 Hz */
        .duty = MOJO8_DUTY_50,
        .envelope = {.constant_volume = true, .volume_or_period = 15},
    });

    /* Once per frame: */
    mojo8_step_frame(ctx);
    mojo8_video_render(ctx, frame, 256);
    mojo8_audio_render(ctx, pcm, sizeof(pcm) / sizeof(pcm[0]));

    printf("MOJO-8 %s: pixel %d, sample %d\n", mojo8_version_string(), frame[0], pcm[50]);
    mojo8_destroy(ctx);
    return 0;
}
```

### Next Steps

* [`docs/getting-started.md`](docs/getting-started.md) builds on this example with a tile, a sprite, scrolling, and sound that stays in sync. Its complete program is [`examples/getting_started/main.c`](examples/getting_started/main.c).
* [`tests/consumer/main.c`](tests/consumer/main.c) is another short C11 program. It also saves a state and replays from it.
* The [video](docs/video-spec.md), [audio](docs/audio-spec.md), and [state](docs/state-spec.md) specifications define the exact behavior.

## License

Licensed under the [zlib License](LICENSE).

[`examples/libretro_sandbox/libretro.h`](examples/libretro_sandbox/libretro.h) comes from libretro-common and is under the MIT license, whose full text is at the top of that file.
It is not part of the core library or of the single header, `single_header/mojo8.h`.
