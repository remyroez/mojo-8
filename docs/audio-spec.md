# MOJO-8 Audio APU Specification

This document specifies the behavior of the MOJO-8 audio processing unit (APU). The C API is declared in [`include/mojo8/audio.h`](../include/mojo8/audio.h). For the overall design, see [`architecture.md`](architecture.md).

## 1. Goals

1. **NES first**: reproduce the sound of the Ricoh 2A03: pulse, triangle, noise, and DMC channels, the frame counter, the nonlinear mixer, and the output filters.
2. **Extensible**: any number of each channel type, a configurable clock, per-channel panning, and a selectable mixer, so that other 8-bit consoles fit the same model.

The APU is accurate to one APU clock cycle and uses only integer math. The same calls produce bit-identical PCM on every platform, however the host divides its render calls.

It does not model the 2A03's register addresses, CPU timing, or DMC memory fetches.

Terms used below:

| Term | Meaning |
| :--- | :--- |
| Cycle | One period of `clock_hz`. |
| PCM frame | One output sample per output channel. |
| Bus | One output channel: left, right, or the single mono output. |
| Level | A channel's DAC input: `0..15` for pulse, triangle, and noise; `0..127` for DMC. |
| Quarter / half frame | The two clocks produced by the frame sequencer (section 5). |

## 2. Configuration

`mojo8_audio_config_t` is fixed for the lifetime of a context. `mojo8_config_validate()` returns `MOJO8_ERR_INVALID_CONFIG` if a rule is broken.

| Field | Rule |
| :--- | :--- |
| `sample_rate` | `8000..192000` |
| `clock_hz` | `sample_rate..50000000` |
| `output_channels` | `1` (mono) or `2` (interleaved stereo) |
| `pulse_channels`, `triangle_channels`, `noise_channels`, `dmc_channels` | `0..255` each, in any combination |
| `dmc_memory_bytes` | Any value; `0` leaves only direct level loads for the DMC channels |
| `mixer` | `MOJO8_AUDIO_MIXER_NES_NONLINEAR` or `MOJO8_AUDIO_MIXER_LINEAR` |
| `frame_seq_mode` | `MOJO8_AUDIO_FRAME_SEQ_OFF`, `_4_STEP`, or `_5_STEP` |
| `enable_filter` | `true` for filtered bipolar output, `false` for the raw mix (section 10) |
| `on_dmc_finish`, `callback_user_data` | Optional. `on_dmc_finish` is called only when a non-looping DMC sample is started with `irq_enabled = true`; it does not fire for every DMC completion (section 6.4). |

The combined size of all audio allocations, and the size of the [serialized state](state-spec.md), must also fit in `size_t`.

When loading untrusted content, limit DMC RAM, the APU clock and channel counts to the host's memory and CPU budgets before calling `mojo8_create()`. A successful `mojo8_config_validate()` does not guarantee enough memory or real-time rendering. If video is enabled, apply [video limits](video-spec.md#2-configuration) as well.

### 2.1 Memory

`mojo8_create()` allocates one array per channel type and the DMC sample RAM through the configured `mojo8_allocator_t`; anything with a size of 0 is skipped. `mojo8_destroy()` frees them. If any allocation fails, `mojo8_create()` frees the earlier ones and returns `MOJO8_ERR_OUT_OF_MEMORY`. Rendering never allocates.

For video-only use, zero-initialize `config.audio`, then set `sample_rate` and `clock_hz` to `8000` and `output_channels` to `1`. With all four channel counts and `dmc_memory_bytes` at zero, no audio buffers are allocated and the host can skip `mojo8_audio_render()`.

### 2.2 Reset State

`mojo8_create()` and `mojo8_reset()` set:

* Every channel to disabled, with all parameters and counters `0` and panning `CENTER`.
* Triangle sequencers to step 16, so that a new context outputs `0`. (The 2A03 starts at level 15.)
* Every noise LFSR to `1`.
* DMC levels and the DMC sample RAM to `0`.
* The frame sequencer, sample clock, and filter history to their initial state.
* Mute to off.

## 3. Timing

Each PCM frame covers a whole number of cycles, chosen with an integer accumulator so that the average is exact and never drifts:

```text
accum  += clock_hz
cycles  = accum / sample_rate
accum   = accum mod sample_rate
```

At 1789773 Hz and 44100 Hz, a frame is 40 or 41 cycles long.

Every channel is simulated cycle by cycle, and its level is averaged over the frame (a box filter). This suppresses much of the aliasing that sampling the level once per frame would cause.

Within a frame, the APU stops at each cycle where the frame sequencer steps or a finished DMC sample raises a callback. Their effects start on the next cycle. If both fall on the same cycle, the sequencer steps first. Callbacks then run in channel order.

### 3.1 Dividers

Each channel divides the clock with a timer. A new timer period takes effect when the current step ends, as on the 2A03. Changing the pitch therefore never cuts a step short.

## 4. Channel Parameters

`mojo8_audio_set_pulse()`, `_set_triangle()`, and `_set_noise()` replace all parameters of one channel. Two kinds of fields behave differently:

* **Values** (period, volume, duty, pan, and so on) always apply.
* **Triggers** (`restart`, `reload`, `reload_length`, `reload_linear`, `reset_phase`) act once when `true`. When `false`, they leave the running unit alone.

Set the triggers when a note starts. Leave them `false` when changing a note that is already playing, so that its envelope and length counter continue. `timer_period` is a value: writing it also replaces a period that the sweep unit has changed.

`enabled = false` clears the length counter, like the 2A03's `$4015`. A disabled pulse or noise channel outputs `0`; a disabled triangle halts and holds its last level (section 6.2). While disabled, `reload_length` has no effect.

### 4.1 Panning

| Pan | Stereo | Mono |
| :--- | :--- | :--- |
| `MOJO8_PAN_CENTER` | Left and right, each at full level | Audible |
| `MOJO8_PAN_LEFT` | Left only | Audible |
| `MOJO8_PAN_RIGHT` | Right only | Audible |
| `MOJO8_PAN_OFF` | Silent | Silent |

Channels keep running while panned `OFF`.

## 5. Frame Sequencer

The frame sequencer steps at 240 Hz. The first step comes 1/240 s after a reset.

| Mode | Quarter frames on steps | Half frames on steps | Average rates |
| :--- | :--- | :--- | :--- |
| `4_STEP` | 0, 1, 2, 3 | 1, 3 | 240 Hz / 120 Hz |
| `5_STEP` | 0, 1, 2, 4 | 1, 4 | 192 Hz / 96 Hz |
| `OFF` | None | None | None |

Quarter frames clock envelopes and linear counters. Half frames clock length counters and sweep units.

With `OFF`, the frame sequencer never clocks any of these units:

* **Envelope**: the decay level stays at its reset value, `0`, and `restart` has no visible effect. A channel without `constant_volume` is therefore silent.
* **Length counter**: `reload_length` still loads it, but it never decreases. With `length_enabled`, a nonzero counter keeps the channel playing indefinitely, and a counter of `0` stops it.
* **Linear counter**: it stays at its reset value, `0`, because `reload_linear` waits for a quarter frame. A triangle with `linear_enabled` therefore never starts.
* **Sweep**: the period never changes, but the overflow mute of an enabled sweep still applies (section 5.3).

In this mode, use `constant_volume = true` and `linear_enabled = false`, and shape notes by writing new parameters.

### 5.1 Envelope (Pulse, Noise)

With `constant_volume`, the volume is `volume_or_period`. Otherwise it is the decay level. Both units keep running either way. On each quarter frame:

```text
if start flag:           clear it; decay = 15; divider = volume_or_period
else if divider > 0:     divider -= 1
else:                    divider = volume_or_period
                         if decay > 0:  decay -= 1
                         else if loop:  decay = 15
```

`restart` sets the start flag. The decay level drops every `volume_or_period + 1` quarter frames.

### 5.2 Length Counter (Pulse, Triangle, Noise)

With `length_enabled`, the counter decreases by 1 on each half frame. While it is `0`, a pulse or noise channel outputs `0`, and a triangle halts and holds its last level (section 6.2). `envelope.loop` (`control_flag` on the triangle) halts it. `reload_length` loads the counter with `length_counter`, a direct count of half frames rather than an index into the 2A03's length table.

Without `length_enabled`, the counter is ignored and does not change.

### 5.3 Sweep (Pulse)

The sweep unit computes a target period at all times:

```text
delta  = timer_period >> shift
target = timer_period + delta              if not negate
target = timer_period - delta              if negate
target = timer_period - delta - 1          if negate and ones_complement
```

A negative target becomes `0`. On each half frame:

```text
if divider == 0 and enabled and shift > 0 and the period is not muted:
    timer_period = target
if divider == 0 or reload flag:    divider = period; clear the reload flag
else:                              divider -= 1
```

A target above 2047 mutes the channel while the sweep is `enabled`, even if `shift` is `0`.

> **Difference from the 2A03**: hardware applies this mute even when the sweep is disabled, which silences any period of 1024 or more unless `negate` is set. MOJO-8 ignores a disabled sweep, so zero-initialized parameters can play low notes. To get the hardware behavior, set `enabled = true` with `shift = 0`.

### 5.4 Linear Counter (Triangle)

With `linear_enabled`, the triangle halts and holds its last level while the counter is `0` (section 6.2). On each quarter frame:

```text
if reload flag:          counter = linear_reload
else if counter > 0:     counter -= 1
if not control_flag:     clear the reload flag
```

`reload_linear` sets the reload flag. The counter is clocked even while `linear_enabled` is `false`.

## 6. Oscillators

### 6.1 Pulse

The timer clocks an 8-step duty sequencer every `2 * (timer_period + 1)` cycles:

```text
f = clock_hz / (16 * (timer_period + 1))
```

| Duty | Sequence |
| :--- | :--- |
| `MOJO8_DUTY_12_5` | `0 1 0 0 0 0 0 0` |
| `MOJO8_DUTY_25` | `0 1 1 0 0 0 0 0` |
| `MOJO8_DUTY_50` | `0 1 1 1 1 0 0 0` |
| `MOJO8_DUTY_75` | `1 0 0 1 1 1 1 1` |

The level is the envelope volume on `1` steps and `0` on `0` steps. A `timer_period` below 8 mutes the channel. The sequencer keeps running while the channel is silent. `reset_phase` returns it to step 0 without restarting the timer.

### 6.2 Triangle

The timer clocks a 32-step sequencer every `timer_period + 1` cycles:

```text
f = clock_hz / (32 * (timer_period + 1))
levels: 15 14 13 ... 1 0 0 1 ... 13 14 15
```

The triangle has no volume control. The timer and sequencer halt while any of these is true:

* `enabled` is `false`.
* `length_enabled` is `true` and the length counter is `0`.
* `linear_enabled` is `true` and the linear counter is `0`.
* `timer_period` is below 2 (an ultrasonic pitch).

A halted channel **holds its last level** instead of dropping to `0`, as on the 2A03, which avoids a click. The held level is a constant offset in the raw mix, and the output filter removes it.

### 6.3 Noise

Every `timer_period` cycles, a 15-bit shift register advances:

```text
feedback = bit 0 XOR bit 1        (MOJO8_NOISE_LONG:  32767 steps)
feedback = bit 0 XOR bit 6        (MOJO8_NOISE_SHORT: 93 or 31 steps, depending on its state)
lfsr     = (lfsr >> 1) | (feedback << 14)
```

The level is `0` while bit 0 is set and the envelope volume otherwise. The register keeps shifting while the channel is silent, and it never becomes `0`. It does not shift between a reset and the first `mojo8_audio_set_noise()`.

`timer_period` is a direct cycle count (`1..65535`). The 2A03's NTSC table holds 16 fixed values: 4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, and 4068.

### 6.4 DMC

`mojo8_audio_dmc_set_level()` loads the 7-bit level directly. `mojo8_audio_dmc_start()` plays 1-bit delta samples from the sample RAM, one bit every `timer_period` cycles, **least significant bit first**:

* `1`: `level += 2`, unless that would exceed 127.
* `0`: `level -= 2`, unless that would fall below 0.

A step that would leave the range is skipped, as on the 2A03: level 126 stays at 126 rather than rising to 127.

Behavior in detail:

* A sample starts from the current level. The first bit applies after one full `timer_period`.
* Starting a sample replaces one that is already playing.
* `loop` restarts at `sample_offset` without a gap and never raises a callback.
* A finished or stopped channel holds its level.
* Each byte is read when its first bit is due, so the RAM can be rewritten during playback.
* `mojo8_audio_dmc_is_active()` stays `true` until the last bit has been applied.

The held level matters: in the nonlinear mixer, a high DMC level makes triangle and noise quieter, just as it does on the NES.

#### Finish Callback

> **Note:** `on_dmc_finish` does **not** fire on every non-looping DMC sample completion. It fires **only** when the sample was started with `mojo8_dmc_play_t.irq_enabled = true` and `loop = false`. A sample started with `irq_enabled = false` completes silently, and a looping sample never calls it.

When a non-looping sample started with `irq_enabled` applies its last bit, the APU calls `on_dmc_finish(ctx, channel_index, user_data)` at that exact cycle. (The 2A03 raises its interrupt slightly earlier, when it fetches the last byte.) The channel is already inactive, so a callback that starts another sample continues without a gap.

* Callbacks may call any other `mojo8_audio_*` function. Channel changes apply from the next cycle. `mojo8_audio_set_muted()` applies from the next PCM frame, so the frame in progress is still written as it was.
* During `mojo8_audio_render()`, calling `mojo8_reset()`, `mojo8_state_save()`, `mojo8_state_load()`, or a nested `mojo8_audio_render()` on the same context returns `MOJO8_ERR_INVALID_ARG` and changes nothing.
* The callback must return normally. A C++ exception or `longjmp` that escapes the callback skips the step that clears the APU's rendering flag. The context may then be unusable.
* Never call `mojo8_destroy()` from the callback. Record any error or request to destroy the context in host data and handle it after `mojo8_audio_render()` returns.
* `mojo8_audio_dmc_stop()` never raises the callback. If several samples end on the same cycle, stopping or restarting one from an earlier callback cancels its pending call.

## 7. Frequency Helpers

The helpers round to the nearest period and clamp to the valid range. `mhz` means millihertz: 440 Hz is `440000`.

| Function | Result before clamping | Range |
| :--- | :--- | :--- |
| `mojo8_audio_mhz_to_pulse_period` | `round(clock_hz * 1000 / (16 * freq_mhz)) - 1` | `0..2047` |
| `mojo8_audio_mhz_to_triangle_period` | `round(clock_hz * 1000 / (32 * freq_mhz)) - 1` | `0..2047` |
| `mojo8_audio_hz_to_noise_period` | `round(clock_hz / rate_hz)` | `1..65535` |
| `mojo8_audio_hz_to_dmc_period` | `round(clock_hz / rate_hz)` | `1..65535` |

A frequency of `0` returns the top of the range. To silence a channel, disable it instead.

An 11-bit period limits the lowest pitch: a pulse channel reaches 54.6 Hz at 1789773 Hz, but only 128 Hz at 4194304 Hz.

## 8. Mixers

Each bus is mixed separately. Let `p`, `t`, `n`, and `d` be the sums of the averaged pulse, triangle, noise, and DMC levels that feed the bus. The result is an integer in `0..32767`, rounded to nearest, where silence is `0`.

### 8.1 NES Nonlinear

This is the NesDev approximation of the 2A03's resistor network, with each sum extended to any number of channels:

```text
pulse = 95.88  / (8128 / p + 100)                                     (0 if p = 0)
tnd   = 159.79 / (1 / (t / 8227 + n / 12241 + d / 22638) + 100)       (0 if t = n = d = 0)
out   = 32767 * (pulse + tnd) / max(1, peak)
```

`peak` is `pulse + tnd` with every configured channel at its maximum level. For the NES layout (2 pulse, 1 triangle, 1 noise, 1 DMC) and anything smaller, the divisor is 1 and the curve is exact. Larger layouts keep the same curve and are scaled down just enough never to clip.

The implementation multiplies out the fractions and works in 64-bit integers. With `P`, `T`, `N`, and `D` as the level sums over all `c` cycles of a frame, and `/` as integer division:

```text
pulse_q20 = (9588 * P * 2^20) / (100 * (8128 * c + 100 * P))
x_q28     = T * 2^28 / (8227 * c) + N * 2^28 / (12241 * c) + D * 2^28 / (22638 * c)
tnd_q20   = (15979 * x_q28 * 2^20) / (100 * 2^28 + 10000 * x_q28)
out       = round(32767 * (pulse_q20 + tnd_q20) / max(2^20, peak_q20))
```

No step overflows with 255 channels of each type and 6250 cycles per frame, the largest possible values.

### 8.2 Linear

Every configured channel has equal weight at its maximum level:

```text
out = round(32767 * ((p + t + n) / 15 + d / 127) / channels)
```

`channels` is the total number of configured channels, whether or not they are playing or feed this bus. A channel's loudness therefore never depends on the others, and the mix cannot clip.

## 9. Output Filter

With `enable_filter`, each bus passes through two first-order filters: a DC-blocking high-pass at 90 Hz, then a low-pass at 14 kHz. The output becomes bipolar, centered on 0.

Coefficients come from the bilinear transform with prewarping, so the -3 dB points stay accurate at every sample rate:

```text
K         = tan(pi * cutoff / sample_rate)
pole      = (1 - K) / (1 + K)
high-pass:  y = (x - x_prev) / (1 + K) + pole * y_prev
low-pass:   y = (x + x_prev) * K / (1 + K) + pole * y_prev
```

* Coefficients are 28-bit fixed-point integers computed once in `mojo8_create()`. `tan` uses the continued fraction `x / (1 - x² / (3 - x² / (5 - x² / 7)))`.
* The low-pass cutoff is limited to 45% of the sample rate, which matters below 31112 Hz.
* The history has 16 fractional bits. Divisions round toward zero, so a constant input decays to exactly `0`.
* The output saturates to `-32768..32767`. Normal signals do not reach these limits.

## 10. Rendering

`mojo8_audio_render()` writes `frame_count * output_channels` samples as interleaved `int16_t`.

| `enable_filter` | Output range | Silence |
| :--- | :--- | :--- |
| `true` | `-32768..32767` | Decays to `0` |
| `false` | `0..32767` (raw mix) | `0`, plus any held triangle or DMC level |

* **Muting**: `mojo8_audio_set_muted()` replaces the output with zeros, but the APU keeps running. Envelopes, samples, and callbacks stay in sync with the game, and sound resumes where it would have been.
* **Empty renders**: `frame_count == 0` succeeds without changing anything, and `out_pcm` may be `NULL`.
* Rendering is independent of `mojo8_step_frame()` and of the video frame rate.

## 11. Inspection

Debuggers and tools can read the live state of every channel. `mojo8_audio_get_pulse_status()`, `_get_triangle_status()`, `_get_noise_status()`, and `_get_dmc_status()` each fill one status struct. They take a `const` context, never allocate, and do not disturb playback.

The values describe the channel at the current cycle: between render calls, that is the end of the last PCM frame. Inside `on_dmc_finish`, it is the exact cycle at which the sample ended. Changes made by the setters are visible at once.

Levels are the DAC inputs from section 6. They ignore panning and `mojo8_audio_set_muted()`; use `pan` and `mojo8_audio_is_muted()` to find out whether a channel reaches the output.

### 11.1 Pulse and Noise

`mojo8_pulse_status_t` and `mojo8_noise_status_t` share most fields:

| Field | Channel | Value |
| :--- | :--- | :--- |
| `enabled`, `pan` | Both | As written |
| `audible` | Both | `true` if the channel is enabled, not stopped by its length counter, not muted by its period (pulse only), and `volume` is not `0`. It does not flicker with the waveform. |
| `period_muted` | Pulse | `true` if `timer_period` is below 8 or an enabled sweep has a target above 2047 (section 5.3), even if the channel is disabled |
| `timer_period` | Both | Current period, including changes made by the sweep unit. For noise, `0` until the first `mojo8_audio_set_noise()` after a reset. |
| `duty` | Pulse | As written |
| `mode` | Noise | As written |
| `volume` | Both | `volume_or_period` with `constant_volume`, otherwise the decay level (section 5.1). Not affected by whether the channel is audible. |
| `envelope_decay` | Both | Decay level `0..15`, which keeps running with `constant_volume` |
| `length_remaining` | Both | Length counter in half frames (section 5.2) |
| `current_level` | Both | Level at the current duty step or LFSR state: `volume` or `0`; always `0` while not `audible` |

### 11.2 Triangle

| Field of `mojo8_triangle_status_t` | Value |
| :--- | :--- |
| `enabled`, `timer_period`, `pan` | As written |
| `running` | `false` while any halt condition of section 6.2 is true |
| `length_remaining` | Length counter in half frames |
| `linear_remaining` | Linear counter in quarter frames (section 5.4) |
| `current_level` | Level at the current sequencer step, which a halted channel holds |

The length and linear counters are reported even if `length_enabled` or `linear_enabled` is `false`, in which case they do not affect the channel.

### 11.3 DMC

| Field of `mojo8_dmc_status_t` | Value |
| :--- | :--- |
| `active` | Same as `mojo8_audio_dmc_is_active()` |
| `loop`, `irq_enabled`, `timer_period`, `sample_offset`, `sample_length` | From the last `mojo8_audio_dmc_start()`, kept after the sample ends; `0` or `false` if none was started since a reset |
| `pan` | Current panning, including changes by `mojo8_audio_dmc_set_pan()` |
| `level` | Current 7-bit level, held while inactive |
| `bytes_remaining` | Bytes that are not completely played, including the current one; `0` while inactive |

## 12. Error Handling

Setters return a `mojo8_status_t` and check every field before storing any, so a failed call changes nothing. A failed status getter leaves its output untouched.

| Status | Cause |
| :--- | :--- |
| `MOJO8_ERR_INVALID_ARG` | `NULL` pointer, unknown enum value, or a reset or nested render during rendering |
| `MOJO8_ERR_OUT_OF_RANGE` | Channel index, period, volume, sweep, linear reload, or DMC level beyond its limit; noise or DMC period of `0`; empty sample; sample or memory write that does not fit in the DMC RAM |

`mojo8_audio_dmc_is_active()` returns `false` and `mojo8_audio_is_muted()` returns `true` for a `NULL` context.

## 13. Mapping to Real Consoles

| Feature | NES (2A03) | DMG | Master System (SN76489) |
| :--- | :--- | :--- | :--- |
| `clock_hz` | 1789773 (NTSC), 1662607 (PAL) | 4194304 | 3579545 |
| Pulse / triangle / noise / DMC | 2 / 1 / 1 / 1 | 2 / 0 / 1 / 0 | 3 / 0 / 1 / 0 |
| Mixer | Nonlinear | Linear | Linear |
| Frame sequencer | 4-step or 5-step | 4-step | Off |

These are approximations within the current model. Not yet modeled: the DMG wave channel, its rising envelopes, and its 64 Hz envelope and 256 Hz length clocks; the SN76489's logarithmic volume, 10-bit tone periods, and 16-bit noise register; and the 2A03's frame interrupt. The [SDL3 sandbox](../examples/sdl3_sandbox/README.md) contains complete example configurations.
