# btop-AS UI/UX Workshop — Design Brief

_Multi-agent design workshop (2 recon auditors + 6 consultant/engineer panelists + synthesis + adversarial feasibility pass), grounded in two real render dumps (`cpu gpu0 mem net` @50×170 and `cpu gpu0 soc docker mem net` @62×170, both under load) and the actual source (`btop_draw.cpp`, `osx/btop_collect.cpp`, `btop_tools.cpp`)._

## North star

> **btop-AS becomes a calm Apple-Silicon SoC instrument cluster, not a generic Linux monitor with watts bolted into the margins.** Every reserved row earns its pixels: power lives in exactly one place (a short, always-on, never-empty SoC strip); per-core work reads as a P/E-clustered heatmap instead of a thicket of 5-char braille traces; history graphs collapse to sparklines when flat and bloom only under load; severity is legible from glyph shape before color ever loads; and one keystroke reshapes the screen to the task in front of you (Docker / Coding / Research / Media). At a half-second glance you read the chip's heartbeat — is anything hot, throttling, pegged, or out of RAM — and at idle the screen is quiet. Crucially, most of this is achieved by **deleting and relocating ANSI we already emit**, riding the engine's existing cached `Meter`, height-1 `Graph`, and auto-scale-hysteresis primitives rather than fighting the box model.

## Six themes

1. **One source of power truth (the SoC strip).** Kill the triple-redundant watt readouts (CPU summary row + SoC box + GPU PWR meter — which already _disagree_, 24W vs 23.2W across cycles). Rebuild `soc` as a short fixed band: four cached component meters (CPU/GPU/ANE/DRAM, each scaled to its own peak), Wall-vs-adapter meter, thermal state, signed battery flow, one height-1 total-power sparkline. CPU strip drops watts when `soc` shown; GPU box defers PWR.
2. **Idle-aware reflow.** cpu/gpu/net/soc reserve big braille canvases that are near-empty at idle (net flat at 5 KiB/s on a 10K scale; SoC trend a single sliver). Collapse to a height-1 sparkline when the window stays flat for N cycles; reclaim rows for whatever is busy; bloom back under load. Structural but risky (touches `calcSizes`); ship staged behind a flag, `soc`+`net` first.
3. **Per-core P/E heatmap.** The fork's killer feature — 20 heterogeneous cores — is jammed into a 4-column list of unreadable 5-char traces each redundantly printing the same 56°C. Replace with one block glyph per core colored by load, laid out to mirror `Cpu::core_clusters` topology (E-band / P-band). Temp once per band. Apple-only path.
4. **Task-oriented named presets.** User has 4 explicit modes but ships generic numbered presets + an opaque `preset *` title. The preset infra (grammar, `apply_preset`, p/P cycle, min-size auto-degrade) already exists — just ship four opinionated defaults, render the active _name_, bind keys.
5. **Vigilance decoupled from layout (global health strip).** No single "is anything wrong?" signal. Add a persistent header strip aggregating worst thermal pressure, unhealthy/stopped container count, memory pressure, wall-vs-adapter into a few colored dots. Pairs with a shared threshold config that also drives in-box alert coloring.
6. **Severity as shape _and_ color.** Thermal state — the most safety-critical signal on a throttling M5 Max — is differentiated only by 4 near-indistinguishable hues (invisible to a deuteranope). Default cpu gradient is green→red (the classic CVD confusion pair) while temp climbs blue→pink in the _same_ box. Add a monotonic glyph-weight ladder (·/▴/▲/⚠, tty fallback), unify on a colorblind-safe severity tri-gradient as semantic theme slots, fix inverted battery colors, reserve escalation for genuine pressure.

(+ a 7th supporting theme: stop drowning secondary panels — disks/docker/mem/net/gpu — in zero-variance canvas.)

## Roadmap

### Quick wins

| Item                                                                                        | Impact | Effort       | Notes                                                                                                                                          |
| ------------------------------------------------------------------------------------------- | ------ | ------------ | ---------------------------------------------------------------------------------------------------------------------------------------------- |
| **Four named task presets** (Docker/Coding/Research/Media) + matching `shown_boxes` default | high   | trivial      | ⚠️ no-op for existing users unless bundled with migration/doc note (presets only seed fresh configs)                                           |
| **Strip watts from CPU row when `soc` shown** (`and not Soc::shown`)                        | high   | trivial      | byte-identical when soc off; keep throttle alert unconditional                                                                                 |
| **Thermal severity glyph ladder + fix inverted battery meter**                              | high   | trivial      | real bug is `Draw::Meter{10,'cpu',true}` at `btop_draw.cpp:733` (invert=true → full battery renders red), _not_ the SoC flow the panel flagged |
| **Battery flow rate (`+18W`/`-12W`) in top banner**                                         | medium | trivial      | data already plumbed; suppress at \|w\|<0.1                                                                                                    |
| **Disks: active-only IO dot + `+N more` clip tail**                                         | high   | small→medium | free-meter already exists; the win is killing the flat IO braille + the missing clip tail                                                      |
| **Mem: full label over redundant sparkline at narrow width**                                | medium | small        | label half only — `graph_height` is box-wide, can't zero per-row                                                                               |

### Core rework

| Item                                                               | Impact         | Effort | Depends on                                                                                                                                                                       |
| ------------------------------------------------------------------ | -------------- | ------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **SoC box → fixed 3-4 row power strip**                            | transformative | medium | strip-CPU-watts. Phase 1 = interior rebuild in existing 11-row band (zero geometry risk); Phase 2 = lower `Soc::min_height`/`total_height` + sync `get_min_size` to reclaim rows |
| **GPU box → 3-row correlated dashboard, kill nested sub-boxes**    | high           | medium | SoC strip. V1 = delete hand-drawn `vram` border (1195-1201), VRAM as Used/128GiB meter; defer row-count cut                                                                      |
| **Docker: sort-by-trouble + health-tinted rows + inline mem bars** | high           | medium | sort in collector, not draw, so all consumers agree                                                                                                                              |
| **Persistent global health strip in header**                       | high           | medium | no free header real-estate — V1 = 3-dot segment left of clock in cpu border                                                                                                      |
| **Colorblind-safe semantic severity theme slots**                  | high           | medium | add NEW slots, repoint only temp/pressure/wall/thermal; leave load/util on perceptual ramp (`cpu` gradient is reused for load/gpu%/container%/battery)                           |
| **Threshold-driven alert config (shared)**                         | medium         | medium | health strip. Docker rows first; bold+color not blink                                                                                                                            |

### Big bets

| Item                                                             | Impact         | Effort | Notes                                                                                                                                                                              |
| ---------------------------------------------------------------- | -------------- | ------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Idle-aware reflow engine**                                     | transformative | large  | most in tension with the monolithic `calcSizes`; any height change forces full-screen relayout + oscillation risk. Prove on `net` only behind `adaptive_idle_height` (default off) |
| **Unified-memory pressure headline + segmented composition bar** | high           | large  | full Mem-box rewrite; segmented bar is a new primitive. V1 = pressure headline only, no row removal                                                                                |
| **Net compact mode (combined sparkline at idle)**                | medium         | medium | only yields rows if idle-reflow exists; draw-only version delivers little                                                                                                          |

## Conflicts the facilitator resolved

- **Fixed band vs adaptive SoC height** → do both, sequenced: fixed short strip first (removes ~67% waste, low risk), adaptive collapse later.
- **Reflow scope** → `soc`+`net` only first, behind a default-off flag; `calcSizes` is the riskiest code in the file.
- **CPU-strip power when soc hidden** → keep today's behavior exactly; suppress only when soc shown (no default-view regression).
- **Replace vs add named presets** → replace default _contents_, keep grammar backward-compatible; only fresh configs change + migration note.
- **Heatmap vs exact per-core temps** → heatmap default with cluster-band max temps; full list becomes an expand keybind; Apple-only.
- **A11y refactor scope** → repoint only Default + TTY themes; ship CVD themes as additive opt-in files (don't break the 37 existing themes).

## Panel blind spots (caught by the feasibility pass)

- **Keymap audit is a prerequisite.** `'d'` already toggles disks (`input.cpp:539`, fires whenever Mem shown); digit slots exhausted. Reserve uppercase or a `b` box-submenu before any single-key item. **Defer s/d toggles.**
- **The actually-inverted battery meter** is `btop_draw.cpp:733`, not the SoC flow — a present shipping glanceability bug, one line.
- **Cheaper dead-canvas win:** ship compact graph _defaults_ (`cpu_single_graph`, idle sparklines via existing `graph_height` knobs) before building the large reflow engine — captures most of brief #1 for far less.
- **Sort docker trouble-first in the collector** (`osx ~1788`), not in draw, so box + future health strip agree.
- **Verify `mem_utilization`/`encoder` support flags on Apple** before designing GPU rows around them (`mem_utilization_percent` defaults `{0}`).
- **No golden-output regression harness.** A tiny snapshot test (capture `draw()` at fixed Term sizes, diff) would de-risk every "byte-identical when off" claim. _(We have the PTY+pyte capture harness already — could formalize it.)_
- **The fixed-band height contract** (`total_height = min_height+3`, mirrored in `get_min_size`) is the hidden constraint behind 4 items — document/refactor it once, centrally, first.

## Recommended first PR

**Four named task presets + matching `shown_boxes` default, bundled with the migration/doc note** (otherwise a literal no-op for existing configs), **paired with the one-line top-banner battery-color fix** (`btop_draw.cpp:733`). Highest UX-leverage-per-line, genuinely "ready" with no box-model fight, and unblocks the dependency chain. **Defer s/d toggles** pending a keymap audit.
