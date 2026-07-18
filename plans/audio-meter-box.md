# Audio meter box — feasibility & design (2026-07)

Requested: a content-creation panel in the spirit of the MWTM "dB" plugin — loudness,
stereo correlation, output level — as a btop box for the Media preset (or its own preset).

## Feasibility: yes, no-sudo, probe-first

- **Capture**: Core Audio **process taps** (`AudioHardwareCreateProcessTap` +
  `CATapDescription`, macOS 14.4+) can tap the system output mix (or a specific app's
  output) without sudo and without a kernel extension — same class of API Audio Hijack
  and modern loopback tools use on Sequoia. First use triggers a one-time TCC
  **audio-capture permission prompt** for the terminal app. Fallback if the tap API
  disappoints: aggregate device over a loopback driver (BlackHole) — rejected as default
  because it requires installing a driver.
- **DSP** (all cheap, in the collector thread at ~48 kHz stereo):
  - **Loudness**: EBU R128 / ITU-R BS.1770-4 K-weighting (two biquads) → momentary
    (400 ms) and short-term (3 s) LUFS; integrated LUFS with gating if a "session"
    concept is added later.
  - **True/sample peak**: per-channel max with decay; clip counter.
  - **Correlation**: Pearson r over a ~300 ms window of L/R (+1 mono … 0 wide … −1
    phase trouble) — the MWTM-style meter.
- **Rendering**: fits the fork's instrument-cluster idiom — L/R peak meters, a LUFS
  meter with target band (e.g. −14 LUFS streaming), a correlation bar centered at 0,
  and a loudness history graph in the right trend panel.

## Plan (separate session; ~probe first per repo discipline)

1. **Probe**: throwaway CLI (`plans/probes/`) that creates a process tap on the default
   output device, reads 5 s of samples, prints RMS/peak/correlation. Validates: API
   availability on this OS build, TCC prompt behavior, CPU cost. Go/no-go gate.
2. **Collector**: `src/osx/audio_tap.cpp` (`Audio::collect`) with the DSP above; ring
   buffer written by the tap IO proc, reduced to an `audio_info` struct per tick.
   Sampling only while the box is shown (tap torn down otherwise — zero cost).
3. **Box**: new `audio` namespace (shared.hpp externs, config validation, get_min_size,
   calcSizes band, draw) — the four-place checklist in CLAUDE.md applies. Add to a
   `Music@cpu,audio,soc` (or extend Media) preset with `graph_symbol` keys.
4. Verify: pyte capture with a test tone (`afplay` sine) for deterministic values.

Open questions for the user at build time: which loudness target band (streaming −14 /
broadcast −23), momentary vs short-term as the headline number, and whether the tap
should follow the default output device when it changes (AirPods ↔ interface).
