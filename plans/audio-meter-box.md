# Audio for btop — feasibility + creative design (2026-07)

Two deliverables, one collector. Both ride on the same Core Audio data; they differ in
what they put on screen.

1. **`Studio` preset** — system tuning for audio/video workflows (existing boxes, re-aimed).
2. **`vu` box + `Audio` preset** — the sound visualizer: analog-VU aesthetic, correlation,
   LUFS over time, in full btop dress.

## Feasibility: yes, no-sudo, probe-first

- **Capture**: Core Audio **process taps** (`AudioHardwareCreateProcessTap` +
  `CATapDescription`, macOS 14.4+) tap the system output mix — no sudo, no kext, no
  loopback driver. One-time TCC audio-capture prompt for the terminal app. Same API class
  Audio Hijack uses on modern macOS. Fallback: aggregate device over BlackHole (rejected
  as default: driver install).
- **Zero-permission siblings** (work today, no tap needed): default output device name,
  sample rate, and **IO buffer size** via HAL properties; `coreaudiod` CPU% from the proc
  table; thermal pressure + P-core load from existing collectors. The Studio preset needs
  only these.
- **DSP** (cheap, in the tap IO proc → ring buffer → per-tick reduction):
  - K-weighted loudness (two biquads, ITU BS.1770-4): momentary 400ms + short-term 3s LUFS.
  - Sample peak + true-ish peak (4x linear interp), per channel, with clip-latch counters.
  - **VU ballistics**: 300 ms RC integrator per channel — the authentic needle lag.
  - Correlation: Pearson r over ~300 ms L/R window.
  - Optional: 32-band FFT (vDSP, one 2048-pt transform per tick) for a spectrum strip;
    raw L/R sample pairs decimated for a goniometer.

## The `vu` box (sound visualizer) — design language

Layout at ~48×230, height band ~12 rows (mirrors the SoC box structure: left instrument
cluster, right trend panel):

```
╭┐⁷audio┌─ Mix Bus: BlackHole 2ch  48.0kHz/512 ───────────────────────────────────────╮
│      -20  -10  -7  -5  -3  -1  0  +1  +3        LUFS trend      -14 target ┄┄┄┄┄┄┄  │
│  L  ╭─╌──╌───╌───╌───╌───╌──╮·╮ ● clip           ▂▃▅▆▅▃▂▁▂▃▄▆▇▆▄▃▂▁▁▂▃▄▅▆▅▄▂        │
│     ╰────────────╱──────────╯                    (short-term LUFS, target band       │
│  R  ╭─╌──╌───╌───╌───╌───╌──╮·╮ ○                 shaded, 8-min window)              │
│     ╰──────────╱────────────╯                                                        │
│  M -14.2 LUFS  S -13.1 LUFS  I -13.8             ⣿ goniometer ⣿   (braille L/R      │
│  corr  -1 ────────●──── +1   0.82                 lissajous, stereo image at         │
│  L -6.3 dBFS ████████████░░░░ peak -1.2 ▌         a glance)                          │
│  R -6.1 dBFS ████████████░░░░ peak -1.4 ▌                                            │
╰──────────────────────────────────────────────────────────────────────────────────────╯
```

Element notes, in btop dress:

- **Analog VU needles**: per channel, a 2-row arc. Tick scale row (-20…+3, red zone
  past 0 in `temp` gradient) shared between both meters; the needle is a bright ray
  (`╱`/`│`/`╲` + a `●` pivot) whose column comes from the VU integrator, with ~24
  precomputed needle rasters so drawing is a table lookup. Needle color rides the
  `cpu` gradient (blue→yellow→orange as it swings hot). Peak `●` LED latches red for
  2 s on clip, decays to `○`.
- **Correlation bar**: fixed −1…+1 rail with center detent, `●` marker, numeric readout.
  Below +0.3 the marker and number go `temp`-hot (mono-compatibility warning) — that's
  the MWTM-style at-a-glance read.
- **dBFS bars with peak-hold**: meter idiom straight from the SoC cluster, `▌` peak-hold
  tick that decays.
- **LUFS trend panel** (right half): short-term LUFS history on the fixed −36…0 scale,
  the target band (−14 streaming / −23 broadcast, config key) drawn as a dim shaded
  lane; peak-session readout inline with the title, matching the SoC/GPU panels.
- **Goniometer**: 12×24 braille canvas plotting decimated L/R pairs (45°-rotated) —
  vertical line = mono, wide cloud = wide, tilted = channel imbalance. Very btop, very
  cheap (plot into a bool grid, emit braille).
- **Header**: current output device + rate/buffer, so a device flip (AirPods ↔ interface)
  is immediately visible. Tap follows the default device on change.

**Cadence**: needles at 2000 ms are dead — the box wants 150–250 ms. Plan: while the
`vu` box is shown, the Runner uses `min(update_ms, audio_update_ms)` (new config key,
default 200); DSP runs in the tap callback regardless, so faster ticks only redraw.
Other boxes redraw on their own unchanged cadence (they already tolerate fast ticks —
same trick the menus use).

## The `Studio` preset (system tuning for AV work) — existing boxes, re-aimed

`Studio@cpu:0:default,soc:0:default,mem:0:default,proc:0:default` — no new box needed,
plus three cheap collector additions surfaced in existing frames:

- **CPU box**: the P/E heatmap is already the right instrument (audio workgroup threads
  pin to P-cores; one pegged P-core = one starving plugin chain, visible per-core since
  U8). Add the HAL line to the M5 frame footer when available: `48.0kHz/512 ≈ 10.7ms`
  — buffer latency is the number engineers juggle.
- **SoC box**: thermal row already carries the throttle state = dropout-risk light.
- **Mem box**: pressure hero already the sample-library canary.
- **Proc box**: seed `proc_filter` suggestion in docs (coreaudiod, AUHostingService,
  Logic/Live/Resolve) rather than code.

## Engineering (verified against source, 2026-07-18)

**Capture chain** (the tap alone yields no audio — it must live inside an aggregate):
1. `CATapDescription` via **objc runtime from C++** (`initStereoGlobalTapButExcludeProcesses:`
   with an empty NSArray, `setPrivate:YES`) — the Makefile has no `.mm` support; the repo
   pattern is `apple_silicon_gpu.cpp`'s `objc_msgSend` thermalState reader.
2. `AudioHardwareCreateProcessTap(desc) → tapID`; read `kAudioTapPropertyUID` off it.
3. `AudioHardwareCreateAggregateDevice` with a CFDictionary: private + auto-start-tap,
   sub-device list = default output device UID, `kAudioAggregateDeviceTapListKey` =
   `[{kAudioSubTapUIDKey: tapUID, drift comp: 1}]`.
4. `AudioDeviceCreateIOProcID` (plain C fn ptr, not the block variant) + `AudioDeviceStart`;
   tap audio arrives as the aggregate's *input* buffers (Float32 stereo at device rate).
5. Teardown in reverse (`AudioHardwareDestroyAggregateDevice` / `DestroyProcessTap`) when
   the box is hidden and in `clean_quit`. Device-change handling: `collect()` polls the
   default output device ID (cheap, no permission) and rebuilds the chain when it moves.
6. Link: add `-framework CoreAudio` to the macos `ADDFLAGS` line (Makefile:125).

**Threading**: DSP runs block-wise inside the IOProc (biquads + accumulators — a few
mults/sample, RT-safe, no allocation/locks after setup). Results publish through
`std::atomic` scalars; the goniometer ring is a plain float array + atomic index where
torn reads are acceptable (it's a scatter cloud). `Vu::collect()` on the Runner thread
snapshots scalars and appends the LUFS history deque. DSP state is owned exclusively by
the IO thread.

**DSP module** = header-only `src/osx/audio_dsp.hpp`, pure (no CoreAudio includes), so
gtest can hit it: BS.1770-4 K-weight biquads (coefficients recomputed for the actual
device rate via the published parametric formulas), 400 ms / 3 s mean-square windows,
`-0.691 + 10·log10(Σ zᵢ)` LUFS, 300 ms RC VU integrator (0 VU = −14 dBFS default),
uncentered Pearson correlation over 300 ms, sample peak + 4x-interp true-ish peak with
clip latch. Unit tests with known answers: full-scale 997 Hz sine ≈ −3.7 LUFS/channel
(±0.3), identical channels → corr +1, phase-inverted → −1, VU step response vs τ.

**Box integration** (exact sites, from the soc/docker precedent):
- `btop_shared.hpp`: `namespace Vu` under `#ifdef __APPLE__` — geometry externs,
  `vu_info`, `collect(bool) -> vu_info&`, `draw(...)`. Box name = `vu`.
- `btop_config.hpp:46 valid_boxes`: add `"vu"` in the `__APPLE__` block.
- `btop_config.cpp:487` preset box-name `is_in(...)`: add `"vu"` (list is unconditional —
  soc/docker already are). Preset limits checked: ≤4 boxes/preset, ≤9 presets — both new
  presets fit (`Audio` = 3 boxes, `Studio` = 4; total presets 7). `apply_preset` already
  skips absent `graph_symbol_<box>` keys, so no new key needed.
- `btop_tools.cpp:119 get_min_size`: `vu` adds `Vu::min_height + 3` like soc/docker.
- `btop_draw.cpp calcSizes`: third fixed band — fold `Vu::total_height` into
  `bands_height` (line ~3112) and stack the box below docker (y = 1 + gpu + soc + docker
  + cpu-on-top heights); mem/net/proc then absorb it automatically.
- `btop.cpp` Runner dispatch (~line 624, next to docker): collect+draw when shown, else a
  no-op `Vu::teardown()`. Collect never throws on tap failure — `available=false` and the
  draw shows a "grant System Audio Recording permission" hint (docker daemon-down pattern).
- Cadence: new int config `vu_update_ms` (default 200, range 50–2000); the two
  `update_ms` reads in the main loop (btop.cpp:1216, 1224-26) become
  `min(update_ms, vu shown ? vu_update_ms : ∞)`. Whole-frame ticks at 200 ms only while
  the vu box is on screen — that's the Audio preset's deal, and it's no heavier than a
  user-set `update_ms 200`.
- No number-key toggle (0–9 are all claimed; soc/docker set the precedent): preset-only.

**TCC**: one system prompt ("record system audio"), attributed to the terminal app.
Tap creation before grant returns an OSStatus error → box shows the hint; no crash, no
re-prompt loop. Sandboxed shells will likely be denied — verify on a real terminal.

## Build order

1. **Probe** (go/no-go): throwaway CLI exercising the full chain above for 5 s against an
   `afplay` test tone — prints device/rate/format, RMS/peak/corr, and every OSStatus.
   Validates API, TCC flow, and CPU cost before any box code. Also reads the
   zero-permission HAL props (device name, rate, buffer frames) for the Studio preset.
2. **DSP header + tests**: `audio_dsp.hpp` + gtest cases (pure math, no hardware).
3. **Collector**: `src/osx/audio_tap.cpp` implementing the chain + `Vu::collect`.
4. **Box**: draw code + the integration sites above + `Audio`/`Studio` presets.
5. **Verify**: pyte + raw-ANSI captures with `afplay` sine (corr +1, needle at known
   dBFS) and a phase-inverted stereo file (corr −1) — deterministic.

Decisions taken (were open questions): 0 VU / target band = −14 (streaming; −23 later
via config if wanted), headline = momentary with short-term beside it, goniometer drops
first at compact widths, clip counter shows session total.

## Status (2026-07-18) — shipped on branch audio-vu

All five build-order steps done. Probe validated the chain (tap-only aggregate; the
sub-device variant leaked the interface's live mic/line input — never include one).
DSP anchors pass (997 Hz 0 dBFS one-channel = −3.01 LKFS ± 0.15 at 48k and 44.1k);
10/10 gtests green. Capture-verified: corr +1.00 on in-phase tone, −1.00 on inverted,
goniometer collapses to a vertical line on mono, Audio and Studio presets both apply
via `p` cycling at 230×48 and 120×44. One fix beyond plan: an availability flip
(tap starts delivering after an unavailable frame) must force `redraw`, else the
graph/meter objects stay default-constructed and `graph_symbols.at("_up")` throws.
Levels are post-system-volume (documented probe finding). Color pass still needs a
real-terminal eyeball.
