# MOJO-8 — Agent Instructions

## Project Overview

**MOJO-8** is a hardware-constrained 8-bit video (PPU/VDP) and audio (APU/PSG) library written in pure **C11** for building retro-authentic fantasy consoles.

## Hard Architectural Rules

1. **Core library (`include/mojo8/`, `src/`) must remain pure ISO C11**
   * No C++ constructs, no compiler-specific extensions (`C_EXTENSIONS OFF`), and **zero third-party dependencies** (never include SDL3, libretro, or OS-specific headers in core).
   * Public headers must include `#ifdef __cplusplus extern "C" { #endif` guards and use the `mojo8_` / `MOJO8_` prefix consistently.
   * No hidden mutable global state; all runtime state belongs in `mojo8_context_t`.
2. **Respect hardware constraint fidelity**
   * Video and audio features must be governed by `mojo8_config_t` (palette limits, attribute granularity, per-scanline sprite limits, channel counts, DAC quantization).
   * Built-in presets/profiles, master palettes, and RGB pixel conversion do **not** belong in the core library. Video output is `uint8_t` palette indices; presets and palettes live on the host side (e.g. `examples/common/presets.hpp`, shared by the sample hosts).
3. **Host separation**
   * Windowing, audio devices, and input live exclusively in `examples/` (e.g. `examples/sdl3_sandbox/` in C++20 + SDL3 and `examples/libretro_sandbox/` in C++20 + libretro) or external downstream projects.
   * `examples/common/` holds the presets, demo scene, and demo song that the sample hosts share. Keep it free of SDL3, libretro, and OS-specific headers.
4. **Build & Test Discipline**
   * Use the Nix Flake dev shell (`direnv` / `nix develop`) rather than installing libraries globally via Homebrew.
   * Keep `debug` and `sanitize` (ASan/UBSan) CMake presets passing with `-Werror` and `ctest`.

## Common Commands

```bash
# Configure, build, and test (inside direnv or `nix develop`)
cmake --preset debug
cmake --build --preset debug
ctest --preset debug

# Sanitizer check (ASan + UBSan)
cmake --preset sanitize
cmake --build --preset sanitize
ctest --preset sanitize

# Verify pure C11 core builds without C++ or SDL3
cmake -B build/core-only -G Ninja -DMOJO8_BUILD_EXAMPLES=OFF -DMOJO8_BUILD_TESTS=ON -DMOJO8_WARNINGS_AS_ERRORS=ON
cmake --build build/core-only
ctest --test-dir build/core-only --output-on-failure
```
