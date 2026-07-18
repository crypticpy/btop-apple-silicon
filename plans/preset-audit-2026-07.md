# Preset layout audit & redesign — 2026-07

Baseline: PTY captures of preset0 / daily / Docker / Coding / Research / Media at 48×158 and
44×120 (harness rebuilt per CLAUDE.md; Docker daemon was down, so the Docker table's populated
layout is assessed from `plans/docker-box.md` + source, and the daemon-down state from capture).
Cross-checked against `plans/preset-design-review.md` (rejected findings honored) and
`plans/objectives-and-roadmap.md` §6 settled decisions.

## Audit findings (what the captures show)

Reminder from the review doc: graphs fill right-to-left with history — sparse left regions in
short captures are NOT dead space. The findings below survive that filter.

1. **gpu0 is the lowest-density box on three pages** (Coding / Research / Media). A full-width
   9–11-row band whose stats live in a nested ~65-col sub-frame: GPU meter row, PWR row, then a
   hand-drawn `vram` sub-box that — with Apple's single usable vram row — renders a permanently
   blank interior row and splits Total/Used/% across three insets (review #18, unfixable inside
   the sub-box). Two levels of nested borders inside an already-bordered box.
2. **SoC box right panel carries redundant text and idle rows** (Research / Media). "Now N.NW
   compute" duplicates the hero header 4 rows above it; the peak readout is printed twice
   ("↑20.8W" header + "peak 20.8W" panel); one interior row is entirely unused below
   Batt/Thermal. Meanwhile the page's biggest telemetry gap goes unserved:
3. **Research has zero memory signal.** The profile's workload (long ML runs — a 12 GiB python
   process was live in the baseline) is exactly the one where unified-memory pressure kills you,
   and the page shows nothing. Roadmap item 2 ("mem-pressure headline") lands here.
4. **Coding spends a full-width band on gpu0 that one line already covers.** When gpu0 is
   hidden, the CPU box folds a GPU brief into the M5 Max frame (util% + spark + vram + temp + W —
   verified live on the Docker capture). Dropping gpu0 from the preset hands ~9 rows to proc/mem,
   the boxes a coding session actually reads.
5. **Docker daemon-down state is a bare message in an 11-row void.** Fine as a state, but it
   answers nothing ("is this btop's fault? do I start Docker?").
6. Minor, noted-not-fixed: Docker-page mem box leaves ~2 blank rows (stock remainder sizing);
   net box auto-selected `lo0` in the sandbox (real machine picks the active interface; `net_iface`
   can pin it). Populated Docker table not re-audited (E2 shipped it; daemon was down).

## Redesign (approved direction: boxes aren't sacred, new modules allowed)

- **U1 — Coding preset drops gpu0** → `Coding@cpu:0:default,mem:0:default,proc:0:default`.
  GPU stays visible via the folded CPU-box brief. Proc/mem absorb the band.
- **U2 — SoC right panel: replace redundancy with a memory cluster.** Drop "Now … compute"
  (duplicate of hero), keep Wall in the header-adjacent line only if room, keep Headroom/Batt.
  When `not Mem::shown` (Research), the freed rows show `Mem` used/total meter + `Press N%`
  — fed by a new lightweight osx sampler (host_statistics64 wired+compressed, same formula as
  `Mem::collect`) exported as `Cpu::` globals, sampled only when the SoC box is shown. Media
  (mem box present) keeps the panel deduped per the fork's existing power-row precedent.
- **U3 — Apple GPU dashboard (interior-only V1, roadmap item 3).** Gate an Apple branch in
  `Gpu::draw` + skip the nested sub-frame `createBox` under `__APPLE__`. Mirror the SoC box's
  design language: left instrument cluster (GPU util meter + temp, PWR, VRAM used/total meter —
  all on the SoC bar-cap idiom), right trend panel (util history + peak). Kills the vram
  sub-box (and with it the settled #18/#19 geometry traps — they apply to the sub-box being
  removed, not to this). No height/geometry change: same band, denser interior. Generic
  NVIDIA/Intel path untouched.
- **U4 — Docker daemon-down hint**: one dim line under the message ("start Docker Desktop /
  check DOCKER_HOST — the panel populates automatically").

Explicitly not done: idle-aware reflow (roadmap #4, high risk), SoC height cut Phase 2 (height
contract refactor is a prerequisite), fan RPM (separate probe-first spike), mem compact-layout
remainder rows (stock sizing, low value).

## Verification

Wide + compact recaptures per touched preset; ctest; raw-ANSI spot-check for the new meters'
gradients; real-terminal eyeball list at the end.

## Status: shipped 2026-07-15

All four units committed and verified (12 pyte captures: 6 presets × wide/compact; ctest green;
raw-ANSI confirms used/temp/cached gradients on the new meters):

- U1 `a75a231` — Coding preset drops gpu0; proc gains ~9 rows; folded GPU brief covers the loss.
- U2 `ee7c8cb` — SoC trend panel: "Now …" line removed; Mem used/total + Press meters when the
  mem box is hidden (Research), taller graph when it isn't (Media). Sampler in osx Cpu::collect
  (`Cpu::mem_used_bytes` / `Cpu::mem_pressure_pct`, -1 = unsampled).
- U3 `bc27a67` — Apple GPU dashboard replaces the nested sub-frame + vram sub-box: hero + spark
  + MHz header, Util/Power/VRAM/Temp instrument rows, chip-named trend panel with window peak.
  `__APPLE__`-gated; generic path untouched.
- U4 `24d6199` — Docker daemon-down hint line.

Eyeball items for a real terminal (mono captures can't verify color/fill magnitude): U2 Mem
("used" gradient) and Press ("temp" gradient) meter fills at real load; U3 meter fills and the
temp gradient on the Temp row; trend-panel graph color vs the SoC box.

Install note: compiled preset defaults only seed fresh configs — the live
`~/.config/btop/btop.conf` presets line needs the Coding entry migrated by hand (drop `gpu0:0:default`)
when installing. Docker populated-table layout remains unaudited (daemon was down all session).

Post-ship refinements (user feedback rounds): U5 `7a6cc99` — proportional cluster/panel split
past ~160 cols, inline peak readouts, gpu power-history strip. U6 — readability: fork-added
secondary text moved inactive_fg→graph_text (peak/MHz/suffixes/Headroom/docker image+status/
CPU-box ANE+wall caps), proc command column on proc_misc accent; dusklight retuned
(inactive_fg #2D5A85, graph_text #8FB6CC, proc_misc yellow #E0C464, gradient ends on
free/cached/available/used meters). Theme file must be re-installed to
share/btop/themes/ alongside the binary.

U7 `4e29dff` — Apple unified-memory composition layout (segmented used/cached/free bar +
Pressure hero w/ history + SoC-idiom metric rows that scale with box height; stock path
kept for Linux/narrow) + Storage preset (cpu + full-height mem/disks) added to compiled
defaults AND the live config presets line. Audio meter box scoped in
plans/audio-meter-box.md (Core Audio process tap, probe-first; not yet implemented).
