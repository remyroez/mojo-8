# MOJO-8 libretro Sandbox

A libretro core that runs the MOJO-8 demo in [RetroArch](https://www.retroarch.com/) and other libretro frontends. It needs no content: load the core and start it.

It shows the same presets, scene, and song as the [SDL3 sandbox](../sdl3_sandbox/README.md), from the same files in [`examples/common/`](../common/). Only the host differs. MOJO-8 produces palette indices and PCM without knowing where they go, so [`main.cpp`](main.cpp) just connects them to the libretro API:

| libretro | What the core does |
| :--- | :--- |
| `retro_load_game` | Creates a MOJO-8 context for each preset and picks a pixel format (`XRGB8888`, or `RGB565` if the frontend refuses it) |
| `retro_run` | Reads input, advances one frame, converts the palette indices to RGB, and submits the picture and 735 stereo PCM frames (1/60 s at 44100 Hz) |
| `retro_reset` | Restarts the active preset. Mute stays as it was |
| `retro_serialize` / `retro_unserialize` | Saves and loads the preset, the song position, and the MOJO-8 state |

[`libretro.h`](libretro.h) is an unmodified copy of the upstream API header (MIT license) from [libretro-common](https://github.com/libretro/libretro-common) at commit `0dba3604873f41c37cd166dfb700a335743cc343`.

## Build

From the repository root, inside the Nix dev shell (`direnv allow` or `nix develop`):

```bash
cmake --preset debug
cmake --build --preset debug --target mojo8_sandbox_libretro
```

Use `release` instead of `debug` for an optimized build. The core is written to `build/<preset>/examples/libretro_sandbox/`:

| Platform | File |
| :--- | :--- |
| macOS | `mojo8_sandbox_libretro.dylib` |
| Linux | `mojo8_sandbox_libretro.so` |
| Windows | `mojo8_sandbox_libretro.dll` |

The core itself does not use SDL3. The presets also build the SDL3 sandbox, which does; to build only this core, configure with `-DMOJO8_BUILD_EXAMPLES=ON -DMOJO8_BUILD_SDL3_SANDBOX=OFF`. The web build leaves this core out. See the [root README](../../README.md#quick-start) for building without Nix.

## Run in RetroArch

### Command Line

```bash
# macOS
/Applications/RetroArch.app/Contents/MacOS/RetroArch \
  -L ./build/debug/examples/libretro_sandbox/mojo8_sandbox_libretro.dylib

# Linux
retroarch -L ./build/debug/examples/libretro_sandbox/mojo8_sandbox_libretro.so
```

```bat
:: Windows, from the RetroArch folder
retroarch.exe -L C:\path\to\mojo-8\build\debug\examples\libretro_sandbox\mojo8_sandbox_libretro.dll
```

### Menu

1. Copy the core to RetroArch's `cores` folder.
2. Optionally, copy [`mojo8_sandbox_libretro.info`](mojo8_sandbox_libretro.info) to the `info` folder. RetroArch then shows the core's proper name and knows that it supports save states and rewind.
3. Choose **Load Core → MOJO-8 Sandbox**, then **Start Core**.

These are the usual locations. **Settings → Directory** shows the ones in use.

| Platform | Cores | Core info |
| :--- | :--- | :--- |
| macOS | `~/Library/Application Support/RetroArch/cores` | `~/Library/Application Support/RetroArch/info` |
| Linux | `~/.config/retroarch/cores` | `~/.config/retroarch/info` |
| Windows | `cores` in the RetroArch folder | `info` in the RetroArch folder |

## Controls

| RetroPad | Action |
| :--- | :--- |
| `L` | Previous preset |
| `R` or `Select` | Next preset |
| `Start` | Toggle mute |

**Quick Menu → Core Options → Hardware Preset** selects Console-8, Handheld-8, or Master-8. The option also decides which preset the core starts with. Switching with the RetroPad does not change the option, so the menu may show a different preset from the one running.

Switching presets restarts the demo. The [SDL3 sandbox README](../sdl3_sandbox/README.md#preset-specifications) lists what each preset can do.

## Save States and Rewind

RetroArch's save states and rewind work, including across a preset switch: loading a state also returns to the preset it was saved with. To rewind, turn on **Settings → Frame Throttle → Rewind → Rewind Support**.

Three rules from libretro shape the implementation:

* **The state size must not grow.** The three presets need different amounts of space, so `retro_serialize_size()` always returns enough for the largest and the core fills the rest with zeros.
* **Rewind saves a state every few frames.** Saving and loading therefore allocate no memory.
* **`RETRO_ENVIRONMENT_SET_GEOMETRY` is only allowed inside `retro_run()`.** After loading a state of another preset, the core reports the new size at the start of the next frame.

A state that is truncated, corrupted, or otherwise invalid is rejected and changes nothing. A checksum covers the preset and song position, the MOJO-8 state has its own, and the padding must be all zeros. Because every preset keeps its own context, a state is loaded into the context of its preset, which becomes active only once the load has succeeded. Mute is the player's setting, so states do not include it.

All integers are little-endian:

| Bytes | Content |
| :--- | :--- |
| 4 | Magic `M8LR` |
| 4 | Wrapper version, `1` |
| 1 | Preset: `0` Console-8, `1` Handheld-8, `2` Master-8 |
| 3 | Reserved, `0` |
| 8 | Size of the checksum and the MOJO-8 state together |
| 26 | Song position (`ChiptunePlayer::Snapshot` in [`demo_audio.hpp`](../common/demo_audio.hpp)) |
| 4 | CRC-32 (IEEE 802.3) of the 46 bytes above |
| Varies | MOJO-8 state, see the [state serialization specification](../../docs/state-spec.md) |
| Rest | Zeros |
