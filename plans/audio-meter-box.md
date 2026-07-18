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

## Build order (separate session)

1. **Probe** (go/no-go): throwaway CLI — create tap on default output, read 5 s, print
   RMS/peak/corr; validates API + TCC flow + CPU cost. Also probe the zero-permission
   HAL properties (rate/buffer) which need no prompt.
2. **Collector**: `src/osx/audio_tap.cpp`, `Audio::collect` → `audio_info` (vu_l/r,
   peak_l/r, clip counters, lufs_m/s/i deque, corr, gonio sample ring, device/rate/buffer).
   Tap torn down when the box is hidden — zero cost otherwise.
3. **Box**: `vu` namespace via the four-place checklist (config validation, get_min_size,
   calcSizes band, dispatch) + `Audio`/`Studio` presets with graph_symbol keys.
4. **Verify**: pyte + raw-ANSI with `afplay` test tones (sine = corr +1, needle at known
   dBFS; phase-inverted stereo file = corr −1) — deterministic captures.

Open questions for build time: target-band default (−14 vs −23), momentary vs short-term
as headline, whether the goniometer earns its columns at compact widths (drop first),
and whether clip-latch should log a session counter (`3 clips since 09:12`).
