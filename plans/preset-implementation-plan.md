---
title: Preset Pages — Implementation Plan
date: 2026-06-06
status: ready to implement
source: plans/preset-design-review.md (35 validated findings), ground-truthed against src/ on 2026-06-06
scope: turn the consultant design brief into sequenced, code-anchored work with a baked-in design strategy
verify: PTY captures in /tmp/preset_review + build + Cellar-swap install; colorless-capture caveat applies to color items
---

# Preset Pages — Implementation Plan

This plan operationalizes `plans/preset-design-review.md`. Every line number below was re-verified against the
working tree on 2026-06-06 (the brief's anchors proved exact). Items are grouped into **commit-sized milestones
(E1–E6)** ordered by impact-per-risk, each with a design rationale, exact edit anchors, a before→after sketch for
the high-leverage changes, risk, and a verification recipe.

---

## 0. Design strategy (the "next level" target)

The four pages are already correct; they read as _unfinished_ because they violate five principles. Every tactical
fix below serves one of these. This is the spec to design against, not just a bug list.

1. **Bar length must carry information.** btop meters backfill the unused remainder with `meter_bg` ■, so a meter is
   a constant-length solid run whose _only_ signal is color. Today the SoC box stacks five ~156-col meters that all
   look identical. Rule: cap meter width to a readable size **and** make length agree with the number beside it
   (shared scale). A glance must rank CPU vs GPU vs ANE vs DRAM power without reading a single digit.
2. **Numbers form columns.** Every value a user re-reads each tick (watts, %, MEM) must land on a fixed inset with a
   shared right edge, built by `rjust`/`ljust` on _plain_ text and colored once. No value may jitter frame-to-frame
   or stair-step row-to-row.
3. **One title tier.** Real box titles (`cpu`, `soc`, `docker`, …) are the navigation landmarks. Static device names
   (`M5 Max`, `Apple M5 Max GPU`, `upload`/`download`) currently use the _same_ `Fx::b + title` styling and compete
   for that role. Demote them to quiet `main_fg`.
4. **Color is redundant, never sole — and never wrong-signed.** Meters encode magnitude only in color, which fails
   for ~8% of male users (CVD) and in any mono glance. Back color with length/glyph, and make gradient direction
   match meaning (hot=red, healthy-high≠amber-caution).
5. **Reclaim, then spend.** Cutting a dead gutter is half the job; the reclaimed columns must be filled with
   task-relevant data (a magnitude cue, a STATUS column, full names), not merely shrunk to whitespace elsewhere.

**Cross-cutting constraint:** every change must hold at **both** captured sizes (wide 50×180, compact 44×120), in
**TTY mode** (`force_tty`/16-color, ascii glyph fallbacks), and across **every preset that shows the box** (cpu is on
all four; gpu0 on three; soc/mem/net on subsets). A change that improves Research's SoC box must not break Media's.

---

## 1. Milestone map (sequencing & rationale)

| Milestone | Theme                          | Items                                     | Why this order                                                                                                                                                                             |
| --------- | ------------------------------ | ----------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| **E1**    | SoC instrument cluster v2      | #1 #2 #3 #14 #22 #23 + battery-flow color | Biggest finding cluster (10), the _hero_ box of Research/Media, almost all low-risk. Highest impact-per-risk.                                                                              |
| **E2**    | Docker table v2                | #8 #9 #13 then **#15 OR #16** + #17       | Least-finished page, second-biggest cluster (9). #8/#9/#13 are pure quick wins; the reclaim step (#15/#16/#17) is one design choice.                                                       |
| **E3**    | Global color & title semantics | #5 #4 (#21 gated)                         | #5 (temp gradient) fixes 6 widgets in one edit and changes how E1/E2/E5 temp colors read — **land before** visually judging those boxes. #4 is global. #21 is user-visible → needs opt-in. |
| **E4**    | CPU heatmap alignment          | #6 #7                                     | Touches all four pages (cpu everywhere); self-contained Apple-only block; low risk.                                                                                                        |
| **E5**    | GPU box polish                 | #10 #12 #11 then #18/#19                  | #10/#12/#11 are quick; #18/#19 are the dense vram work — sequence last and behind a spike.                                                                                                 |
| **E6**    | Mem big-layout tightening      | #20                                       | Touches **stock-shared** code → highest regression surface; isolate as its own commit, do last.                                                                                            |

Total: 22 of 35 findings carried into milestones. The remaining 13 are either already-correct (the brief's
"Considered & Rejected") or deferred low-severity polish (disk-percent centering, slash-spacing) — listed in §8.

---

## 2. E1 — SoC instrument cluster v2 _(box: soc; presets: Research, Media)_

**File:** `src/btop_draw.cpp`, `namespace Soc` (1345–1485). All anchors verified.

**Design target:** a compact instrument cluster. One bold **hero** total (`SoC 22.6W`) on top with a tidy trend
spark and a peak readout; below it, four component bars of _capped_ width whose length is comparable on one shared
scale, each with a right-aligned watt column sharing one inset; then a Wall row aligned to that same column; then a
status line with a real glyph. No element wider than ~60 cols of interior.

| #   | Change                                    | Anchor                                                    | Before → After                                                                                                                                                                                                                                                                 | Risk                                                                                        |
| --- | ----------------------------------------- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------- |
| 1   | Cap component meters                      | `comp_meter_w` @1407                                      | `max(10, inner_w - 22)` → `clamp(inner_w - 22, 10, 46)`                                                                                                                                                                                                                        | Low                                                                                         |
| 3a  | Cap + align Wall meter to component width | `wall_meter_w` @1408                                      | `max(10, inner_w - 24)` → **same as comp**: `clamp(inner_w - 22, 10, 46)`                                                                                                                                                                                                      | Low                                                                                         |
| 3b  | Right-align Wall watt value               | wall row @1451                                            | `wfmt(Cpu::wall_power_watts)` → `Theme::c("title") + rjust(wfmt(...), 5) + Theme::c("main_fg") + "W"` so it shares the comp column inset                                                                                                                                       | Low                                                                                         |
| 2   | One shared component scale                | `autoscale` lambda @1388-1392 + comp_row calls @1438-1441 | Replace per-peak autoscale with a shared full-scale: `shared_peak = max({peak_cpu... , 10.0})` computed once per draw; `pct = clamp(w*100/shared_peak, 0, 100)`. ANE 0.0W reads empty, CPU 21.7W reads long — length now agrees with watts.                                    | **Med** (intentional behavior change; idle components read short — verify that's desirable) |
| 22  | Promote SoC total to hero                 | header @1424-1425                                         | Two-weight number (`W` in `main_fg`, value bold); optional 1-row `div_line` rule below the total when `ry < bottom`, separating hero from components                                                                                                                           | Low                                                                                         |
| 23  | Compact header spark + peak readout       | `spark_w` @1406, draw @1424-1425                          | `spark_w = clamp(inner_w - soc_lbl.size() - 14, 12, 28)`, dock after label; append right-aligned peak `graph_max/10.0` aligned to the component value column                                                                                                                   | Low                                                                                         |
| 14  | Real nominal-thermal glyph                | @1470                                                     | `tgly = tty ? "." : "·"` → `tty ? "v" : "▿"` (joins the ▴/▲/⚠ family)                                                                                                                                                                                                          | Very low                                                                                    |
| bat | Fix battery-flow color sign               | @1463                                                     | `Theme::g(chg ? "used" : "temp").at(chg ? 30 : 70)` → `Theme::g(chg ? "free" : "available").at(chg ? 60 : 60)` (charging=green, draining=amber). **Do NOT touch the top battery _meter_ — its `invert=true` is correct (see memory `apple-silicon-telemetry`/workshop note).** | Low                                                                                         |

**Before → after sketch (shared scale, #2):**

```cpp
// before: each bar autoscaled to its own peak (1388-1392), so all four can read full
auto autoscale = [](double w, double& peak, double floor_w) -> int { ... per-component ... };
// after: one scale for all four components
const double shared_peak = max({peak_cpu, peak_gpu, peak_ane, peak_dram,
                                Cpu::cpu_power_watts, Cpu::gpu_power_watts,
                                Cpu::ane_power_watts, Cpu::dram_power_watts, 10.0});
auto comp_pct = [&](double w){ return (int)clamp((long long)llround(w*100.0/shared_peak), 0ll, 100ll); };
// keep the slow-decay hysteresis on shared_peak so a transient spike doesn't permanently flatten the bars.
```

> Decision needed inside E1: shared-scale (#2) changes semantics — a busy CPU will dwarf a quiet DRAM (correct for
> "where is the power going") but idle components nearly vanish. The brief judged this _desirable_. If after capture
> it reads as "DRAM bar always empty," fall back to per-component scale but keep the width cap (#1) — that alone
> fixes the dominant alignment/spacing complaint. **Recommendation: ship shared-scale, verify, keep the fallback in
> back pocket.**

**Verify E1:** capture Research_wide, Research_compact, Media_wide, Media_compact. Confirm: all five rows' watt
values share one column; component bar lengths visibly differ; header total reads as the strongest element; nominal
thermal shows `▿`. Color items (bar gradient, battery) need a real-terminal check by the user (colorless dumps can't
show fill).

---

## 3. E2 — Docker table v2 _(box: docker; preset: Docker)_

**File:** `src/btop_draw.cpp`, `namespace Docker` (1488–1585). Container struct: `src/btop_shared.hpp:237-249`
(fields `name image state health status cpu_percent mem_percent mem_used mem_limit running has_stats` — `status` is
the raw `"Up 29 hours (healthy)"`).

**Design target:** a real table with a real right edge. Columns: ● state · NAME · IMAGE · CPU% · MEM (3-field grid)
· STATUS — every numeric token in its own aligned column, names truncated with an ellipsis, the right ~90 dead cols
spent on STATUS (or a per-row mem bar), not blank.

### E2a — pure quick wins (do first, single commit)

| #   | Change                             | Anchor       | Before → After                                                                                                                                                                                              | Risk     |
| --- | ---------------------------------- | ------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------- |
| 8   | MEM 3-field grid                   | @1565-1568   | one `uresize(mem, mem_w)` blob → `rjust(used,8) + "/" + ljust(lim,8) + " " + rjust("("+pct+"%)",6)`, **gated `mem_w >= 24`**, keep a final `uresize(...,mem_w)` clamp as the safety net                     | Low      |
| 9   | Ellipsis on truncation             | @1557, @1559 | replace bare `uresize` with a `clip(s,w)` helper that appends `…` (`~` in TTY) only when `ulen(s) > w`                                                                                                      | Low      |
| 13  | Discrete state glyph + named color | @1549-1556   | keep `●` for running-healthy; use distinct single-width glyphs/colors for `starting`(◐), `unhealthy`(!), `stopped`(○) with **named theme colors** (not two points on `temp`, which collide in 16-color TTY) | Very low |

**`clip()` helper (new, near top of `namespace Docker`):**

```cpp
auto clip = [&](const string& s, int w) -> string {
    if (w <= 0) return "";
    if ((int)Tools::ulen(s) <= w) return Tools::ljust(s, w);
    const string mark = tty ? "~" : "…";
    return Tools::uresize(s, (size_t)(w - 1)) + mark;   // reserve 1 col for the marker
};
```

### E2b — reclaim the dead third (pick ONE primary, then #17)

The right ~45% is blank while names truncate. Two ways to spend it; they compete for the same columns.

- **#16 STATUS/uptime column (recommended).** Right-anchor a column parsed from `c.status` (e.g. `"Up 29 hours"` →
  `"29h"`), gated `inner_w >= 110`; cap `mem_w` to ~34 so the table gains a true right edge with task-relevant data.
  _Pre-flight:_ confirm `c.status` is non-empty at runtime (struct documents it; health dots already prove the ps
  status string is parsed — 1-line check during impl).
- **#15 per-row mem% bar (alternative).** Fill the MEM tail with an inline bar `Theme::g("used").at(pct)` over
  `bar_w`, `inactive_fg` for the empty run, gated `bar_w >= 6`. Turns the gutter into a "spot the busy container"
  cue. Color _is_ the signal but length reads in mono too.

| #   | Change                          | Anchor                        | Note                                                                                                                                                         | Risk |
| --- | ------------------------------- | ----------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ | ---- |
| 17  | Raise NAME/IMAGE caps when wide | `name_w` @1527, `img_w` @1528 | `name_w = clamp(inner_w*3/10, 14, 48)`, `img_w = clamp(inner_w/3, 16, 56)` — pair with #16/#15 so reclaimed width is _consumed_, and re-derive `mem_w` after | Low  |

> **Recommendation:** E2a (#8/#9/#13) first as one commit; then E2b with **#16 STATUS column + #17** as the reclaim
> commit. #15 (mem bar) is a nice future variant but #16 gives more task value (uptime/health at a glance) and is
> the cleaner right-edge. Don't ship both #15 and #16 — they fight for the tail.

**Verify E2:** capture Docker_wide, Docker_compact (≥30s so async `docker stats` populates — see harness note §7).
Confirm: MEM slash/limit/% form three columns; long names show `…`; the four states are distinguishable by glyph
(not just color); STATUS column has a right edge with no >10-col blank tail; compact (120-col) still renders without
the STATUS column (gate) and without overflow.

---

## 4. E3 — Global color & title semantics _(box: global; presets: all)_

### #5 — Retarget the built-in `temp` gradient to true cool→hot _(highest leverage single edit)_

**File:** `src/btop_theme.cpp`. Verified current values:

- Truecolor @67-69: `temp_start #4897d4` (blue), `temp_mid #5474e8` (blue), `temp_end #ff40b6` (**magenta-pink**).
- TTY @118-120: `94m` (blue), `96m` (cyan), `95m` (**magenta**).

A hot die currently glows _pink_, never red. Fixes 6 widgets at once (CPU/GPU/Wall temp graphs, SoC thermal glyph,
critical-thermal, Docker health dots that sample `temp`).

```text
truecolor:  temp_start #00b3c4 (cyan) → temp_mid #ffb000 (amber) → temp_end #ff3030 (red)
tty:        temp_start \x1b[96m (cyan) → temp_mid \x1b[93m (yellow) → temp_end \x1b[91m (red)
```

**Risk:** Low — edits only the _built-in_ Default/TTY themes; bundled `.theme` files define their own keys and are
untouched. This recolors the SoC discharge battery-flow too (E1 `bat` uses `available` now, so independent).

### #4 — Demote inner sub-frame titles

**File:** `src/btop_draw.cpp`, `createBox` @252-304 (title render @290-301).

Add a defaulted param `bool dim_title = false`; when true, emit `Theme::c("main_fg") + title` with **no** `Fx::b`
and no numbering. Flip it on at the inner-frame calls: cpu_title @2735, GPU name @2783, `upload`/`download`
@2914/2916. Outer boxes (which pass `num != 0`) are byte-identical.

```cpp
// signature: ...const int num, bool dim_title = false)
// title block (290-295):
const string tcol  = dim_title ? Theme::c("main_fg") : Theme::c("title");
const string tbold = dim_title ? "" : Fx::b;
const string tnum  = dim_title ? "" : numbering;
out += fmt::format("{}{}{}{}{}{}{}{}{}", Mv::to(y, x+2), Symbols::title_left, tbold, tnum, tcol, title, Fx::ub, line_color, Symbols::title_right);
```

**Risk:** Low — additive defaulted param; all existing callers unchanged.

### #21 — CVD-safe load palette _(gated — user-visible default change)_

The cpu/proc/gpu load gradients are green→red (the exact CVD-failing axis) with no glyph fallback on meters. Two
paths: (a) switch the default `color_theme` to the repo's `dusklight` (blue→yellow→orange) — near-zero risk, one
config line; or (b) add a redundant height-tick glyph in `Meter::operator()` — touches the meter renderer and
consumes tight columns. **This changes the look of every box for the user → material/user-visible. Do NOT ship
silently; confirm with the user first** (offer dusklight default vs. status-quo). Defer until after E1–E5 land so the
boxes are judged on their final geometry.

**Verify E3:** rebuild; capture any preset to confirm sub-frame titles render quiet (no superscript, not bold). Temp
gradient + palette are color → real-terminal check by user.

---

## 5. E4 — CPU heatmap alignment _(box: cpu; presets: all)_

**File:** `src/btop_draw.cpp`, Apple heatmap block @906-960 (Apple-only, guarded by `cpu_core_heatmap`).

| #   | Change                              | Anchor                                  | Before → After                                                                                                                                                                                                                                 | Risk |
| --- | ----------------------------------- | --------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---- |
| 6   | Cap cluster trend band; flip weight | `gw` @913, name @930, avg @947          | `gw = clamp(b_width-4, 8, 196)` → `clamp((b_width-4)/2, 24, 80)`; drop `Fx::b` on cluster name @930; add `Fx::b` around the avg-% token @947                                                                                                   | Low  |
| 7   | Fixed-width core-glyph field        | core loop @931-944, value emit @946-953 | Pad the per-core glyph run to a fixed width = `max cluster count` so the 12-core P row and 6-core E row emit `%`/°C at the **same** column. Track `col` to `lblw + 1 + max_count`, pad the shorter cluster with spaces before the value block. | Low  |

**Sketch (#7):** after the inner core loop, `while (col < lblw + 1 + max_core_count) { out += " "; col++; }` before
appending the avg-%/temp block, where `max_core_count = max over clusters of cl.count` (clamped to fit `b_width`).

**Verify E4:** capture any preset wide+compact (cpu is on all). Confirm both cluster rows' `%`/°C align vertically;
trend band no longer spans full width; current avg-% is bolder than the cluster name. Test with
`cpu_core_heatmap = false` (stock grid) and short terminals (the existing `max_row >= 2` guard).

---

## 6. E5 — GPU box polish _(box: gpu0; presets: Coding, Research, Media)_

**File:** `src/btop_draw.cpp`, `namespace Gpu` (1153–1341). Apple GPU caps verified
(`apple_silicon_gpu.cpp:150`): `mem_utilization = false`, `mem_total/mem_used/gpu_utilization/pwr_usage/temp_info`
true, encoder/decoder false.

### E5a — quick wins

| #   | Change                                        | Anchor                  | Before → After                                                                                                                                                                                                                                                                                                                       | Risk               |
| --- | --------------------------------------------- | ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------ |
| 12  | Suppress duplicate GPU PWR when SoC shown     | @1263                   | `if (gpu.supported_functions.pwr_usage)` → `if (gpu.supported_functions.pwr_usage and not Soc::shown)` (precedent: `Soc::shown` guard already used in draw_cpu @1009). Fill freed row with clock or leave blank.                                                                                                                     | Low                |
| 11  | Remap Available mem gradient (draw-call only) | `draw_mem` @1632, @1634 | gradient key `name` → `(name == "available" ? "cached" : name)`. Verified: `available` = amber/gold (#4e3f0e→#ffb814); `cached` = neutral blue. **Draw-call only** so disk-IO graphs reusing `available_*` @1677 are untouched.                                                                                                      | Low                |
| 10  | Lift GPU util graph baseline                  | @1209                   | append `, 100, 4` (max_value, offset) mirroring `mem_util_graph` @1226. **Caveat:** this is the _headline_ 7-row graph, not a 2-row strip — offset=4 risks making 0% read as ~15%. **Visual-judgment: verify it doesn't misleadingly inflate idle.** If it does, drop #10 (the "empty" read is partly a colorless-capture artifact). | **Med (judgment)** |

> Note #11 lives in `draw_mem` but is grouped here because it's a one-token color remap; it could equally ride E6.
> Alternative remap target `free` (green) reads "more = good" but conflates available≠free semantics — prefer
> `cached` (neutral).

### E5b — vram alignment & dead-band collapse _(behind a spike)_

| #   | Change                                    | Anchor                                                           | Approach                                                                                                                                                        | Risk                                                               |
| --- | ----------------------------------------- | ---------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| 18  | Align vram Total/Used/% to one right edge | @1294-1297                                                       | Re-emit Total + % on rows below Used, `rjust` to one inset inside the right half; keep divider + left-half graph                                                | **Med** (dense offset math; verify on 120-col right half ≈28 wide) |
| 19  | Collapse vram dead band (mem_util off)    | `btop_collect.cpp` (osx) @426 **and** `btop_draw.cpp` @1287-1288 | change offset `1 + 2*(both) + 2*mem_util` → `2*(both) + 2*mem_util` in **both** files in lockstep (with mem_util=false on Apple this frees 1 reserved row: 3→2) | **Med** (two formulas MUST match or the border desyncs)            |

**Spike before E5b:** in a scratch build, change _only_ `btop_collect.cpp:426` and `btop_draw.cpp:1287-1288`
together, capture Coding_wide, and confirm the vram sub-box border closes correctly and one interior row is
reclaimed. If the border breaks, the two formulas are out of sync — revert and re-derive. Do #18 and #19 as separate
commits so a desync is bisectable.

**Verify E5:** capture Coding/Research/Media wide+compact. Confirm: no duplicate GPU watts on Research/Media (#12);
util graph reads as data not void at low util (#10, judgment); vram Total/Used/% share a right edge (#18); vram band
has no empty reserved row (#19). Available-gradient (#11) is color → real-terminal check.

---

## 7. E6 — Mem big-layout tightening _(box: mem; presets: Docker, Coding, Media)_

**File:** `src/btop_draw.cpp`, `draw_mem` `mem_size > 2` branch: pressure row @1734-1738, value rows @1772-1776.

**#20:** in the graph layout (`mem_graphs = true`, `graph_height >= 2`), the `%` is placed at the top-left of the
graph area (`graphics + up + rjust(pct+"%",4)`), reading as "8% floating in blank." Target: right-justify the `%`
onto the divider/value line beside the humanized value so row 2 is a clean sparkline.

**Risk: highest of the plan — this is stock-shared btop code**, not Apple-gated. It must keep working for: the
compact layout (`mem_size <= 2`, the `else` branches @1741/1779 — leave untouched), the disks half, swap rows, and
TTY. **Isolate as its own commit, do last, and capture the stock all-boxes preset (preset 0) as a regression check
in addition to the named presets.** If it risks the stock path, scope it to Apple (`#ifdef __APPLE__`) or drop —
it's the lowest-value item in the plan.

**Verify E6:** capture Docker_wide, Coding_wide, Media_wide (mem present) **and** preset 0 (all boxes, stock layout)
wide+compact. Confirm the second mem row is a clean spark with the `%` beside the value; no regression in
compact/disks/swap/TTY.

---

## 8. Deferred / not carried (with reason)

From the brief's "Considered & Rejected" (already-correct or capture artifacts — do not re-litigate): hero CPU%/GPU%
"buried" (it's the canonical full-width spark, idle in a mono dump), net stats panel placement, power-strip alert
flattening, mem "no shared grid" (conflates two layouts), net column alignment (already `rjust`-matched), CPU/net
"empty" graphs (idle sparklines), power-unit formatting (W already glued; G/GiB is space-driven), ANE/DRAM "full
bars" (drawn at 0% fill). Carried-but-deferred low-severity polish: disk-percent centering stair-step (rjust at a
fixed inset — optional), docker per-row CPU sparkline (needs a history deque + collector wiring — feature-sized),
slash-spacing harmonization (cosmetic).

---

## 9. Risk register (sorted)

| Risk                              | Items                                                             | Mitigation                                                                         |
| --------------------------------- | ----------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| Stock-path regression             | #20 (E6)                                                          | own commit, last; regression-capture preset 0; consider `#ifdef __APPLE__` or drop |
| Two-formula desync                | #19 (E5b)                                                         | change both files together; spike + separate bisectable commit                     |
| Dense divider math                | #18 (E5b)                                                         | spike on 120-col right half before committing                                      |
| Headline-graph baseline inflation | #10 (E5a)                                                         | visual-judgment gate; drop if idle reads misleadingly high                         |
| Semantic behavior change          | #2 (E1)                                                           | shared-scale verify; per-component fallback kept                                   |
| User-visible default change       | #21 (E3)                                                          | **confirm with user**; defer to last                                               |
| Low / mechanical                  | #1 #3 #14 #4 #5 #6 #7 #8 #9 #11 #12 #13 #16 #17 #22 #23 + battery | capture-verify per milestone                                                       |

---

## 10. Per-milestone delivery checklist

For **each** milestone E1–E6:

1. Edit with scripted/Python patching for tab-heavy regions (Edit is brittle on `btop_draw.cpp`).
2. `make` (GPU/Apple flags already fixed in Makefile per commit 376294b).
3. **Isolated** PTY capture: `XDG_CONFIG_HOME=/tmp/<dir>` with `<dir>/btop/btop.conf`, `save_config_on_exit=false`,
   `shown_boxes` overridden per preset; sizes wide 50×180 + compact 44×120; **Docker preset needs ≥30s** for async
   `docker stats` to populate (4s shows "Querying Docker…"). Harness: `/tmp/btopcap_env.py` (CAP_ROWS/CAP_COLS).
4. Color-dependent items (#2 fill, #5, #11, #21, battery): colorless dumps can't verify — **flag for user
   real-terminal check**, don't claim done from a capture.
5. Cellar-swap install only when the user asks to use it live: chmod u+w → rm → cp → chmod 755 →
   `codesign --force --sign -` → `--version` exit 0. **Never `cp -f` over the running Mach-O** (SIGKILL).
6. Commit per milestone, `feat(osx):` prefix, end with `Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>`.
   **No push without explicit confirmation** (8 commits already local on `gpu-apple-silicon-nosudo`).

---

## 11. Recommended execution order (one sentence)

E3-#5 (temp gradient) → **E1** (SoC, the hero) → **E2** (Docker) → E3-#4 (titles) → **E4** (heatmap) → **E5a** (GPU
quick) → spike → **E5b** (vram) → **E6** (mem, isolated) → then ask the user about **#21** (CVD palette) as a
separate user-visible decision.
