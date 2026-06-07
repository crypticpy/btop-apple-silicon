# btop — Apple Silicon fork: objectives & roadmap (handoff)

> Single entry point for any agent picking up this fork. Read this first, then the
> referenced plans for detail. Last updated 2026-06-06.

## 1. Mission

Turn upstream **btop++** into an **Apple-Silicon-first workflow monitor** for an M5 Max
(128 GiB) workstation, installed as the user's daily `btop` (a Homebrew replacement). The
fork prioritizes, in order: **correctness > maintainability > performance > brevity**, and is
tuned to the user's real workflows — Docker, many terminals, coding/research, media work.

Two design pillars beyond stock btop:

- **No-sudo Apple Silicon telemetry**: SoC/CPU/GPU/ANE/DRAM/wall power, P/E cluster split,
  GPU active-residency, memory pressure, thermal-throttle state — all without elevated privileges
  (same approach as `macmon`: IOReport + AppleSmartBattery + sysctl + objc runtime).
- **Task-oriented preset pages**: named presets (`Docker`/`Coding`/`Research`/`Media`) that swap
  whole box layouts for the job at hand, with a redesigned, CVD-safe visual language.

## 2. Current state (what is DONE and INSTALLED)

Branch `gpu-apple-silicon-nosudo`. As of this handoff, **all of the planned preset-redesign
program is shipped, installed, and being used live.** 19 commits ahead of `origin` → being pushed
with this doc.

Shipped (oldest→newest):

- `9523ba3` SoC power, P/E clusters, mem pressure, thermal throttle
- `269c037` GPU/unified memory, wall power, DRAM/adapter telemetry
- `f5fc686` SoC power/thermal dashboard **box**
- `f240e5c` Docker container panel **box** (async `docker stats`)
- `8b8f6fd` named presets (Docker/Coding/Research/Media) + `apply_preset` soc/docker crash fix
- `379f95c` UI quick-wins: dedupe power row, severity glyph ladder, signed battery flow
- `466326b` SoC box interior rebuilt as an instrument cluster
- `2a8b01e` per-core P/E **heatmap** for the CPU box
- `e687dca` docs: preset design review + implementation plan
- `11980f1` E1 SoC instrument cluster v2
- `5fae3d4` / `43b0b21` E2 Docker table v2 (quick wins + STATUS-column reclaim, slack-gated)
- `07a68f1` E3 temp gradient cool→hot + dim inner sub-frame titles
- `b640a41` E4 CPU heatmap value-column alignment + tamed trend band
- `bce6a07` E5 mem "available" → neutral `cached` gradient (only surviving E5 item; see §6)
- `d8fa440` E6 mem big-layout — % on value line, clean sparkline row
- `be6071e` **dusklight** CVD-safe theme as compiled default (`btop_config.cpp`)
- `a13c053` SoC header stale-glyph/jitter fix (pinned `hdr_w=9`)
- `70d759d` fill cluster-band dead space in the M5 Max CPU frame (full-width graph + right-aligned values)

**Installed binary**: `/opt/homebrew/Cellar/btop/1.4.7/bin/btop` (symlinked from
`/opt/homebrew/bin/btop`), swapped via the safe flow in §3. Latest backup:
`btop.bak-pre-clusterfill`. NB: `--version` reports a stale `1.4.6+eafb176` git-describe —
cosmetic only; the binary carries everything above.

**Live config** `~/.config/btop/btop.conf`: `color_theme = "dusklight"`,
`cpu_core_heatmap = true`, named presets installed, `shown_boxes = "cpu gpu0 mem net"`.
Backups: `btop.conf.bak-20260606`, `btop.conf.bak-pre-dusklight`.

## 3. Critical operating knowledge (do not relearn the hard way)

**Build**: `make -j$(sysctl -n hw.ncpu)` (~6–7 s, 18 cores). GPU_SUPPORT=true, `-std=c++23`,
output `bin/btop`. Harmless warnings: unused `-framework`, `-fstack-clash-protection`.
The Makefile GPU-detection bug (`darwin` vs `macos`) is already fixed (`376294b`).

**macOS install trap — NEVER `cp -f` over the running Mach-O** (it SIGKILLs → `Killed: 9` / exit
137). Always unlink-then-copy to a fresh inode:

```
SRC=./bin/btop; TGT=$(readlink -f /opt/homebrew/bin/btop)
cp "$TGT" "$TGT.bak-<tag>"            # backup
chmod u+w "$TGT"; rm "$TGT"           # unlink (running btop keeps old inode)
cp "$SRC" "$TGT"; chmod 755 "$TGT"
codesign --force --sign - "$TGT"      # ad-hoc re-sign
codesign --verify --verbose "$TGT"; "$TGT" --version   # must exit 0
```

Install **only when the user asks** to use it live. The running btop stays on the old inode until
relaunched — tell the user to quit & relaunch.

**Editing `btop_draw.cpp` is tab-indented and Edit is brittle there.** Prefer small Python patch
scripts that `str.replace(old, new, 1)` with `count==1` assertions (see `/tmp/*.py` history). Edit
works for single distinctive lines / less tab-dense files (`btop_config.cpp`, `btop_theme.cpp`).

**Verification harness (PTY capture)**: `/tmp/btopcap_env.py` (pyte) + venv `/tmp/btv/bin/python`.
Use an **isolated** config: `XDG_CONFIG_HOME=/tmp/<dir>` requiring `<dir>/btop/btop.conf` (the
`btop/` subdir is REQUIRED). `CAP_ROWS`/`CAP_COLS` env set size. Capture wide (≈48×158) AND compact
(≈44×120). **Docker preset needs ≥30 s** for async `docker stats` (short captures show "Querying
Docker…"). Never validate against the user's live config (it rewrites on exit via
`save_config_on_exit`, and capturing won't help anyway).

**Captures are MONOCHROME** — color / gradient / bold / dim / meter-fill magnitude are NOT verifiable
from pyte dumps. For color/theme, either (a) raw-ANSI capture: spawn under raw PTY with
`COLORTERM=truecolor`, capture raw bytes, grep for a theme-unique truecolor escape (dusklight
`main_bg #04142E`→`4;20;46`, `div_line #A55800`→`165;88;0`); harness `/tmp/rawcap2.py`; or (b) flag
the item for the user's real-terminal eyeball. Do not claim a color change "done" from a mono dump.

**Probe-first for new Apple metrics.** Before coding a new sensor, write a throwaway probe to confirm
the data source exists/returns sane values (this killed wasted effort on fan RPM and per-cluster GHz).

## 4. Code map (where things live)

- `src/btop_draw.cpp`
    - `namespace Cpu` (~523+): CPU box. Meter/clock row ~860; **Apple P/E heatmap** behind
      `if (core_heatmap)` ~911–970 (per-cluster bands inside the "M5 Max" `b_x/b_width` sub-frame:
      label + per-core glyph blocks + right-aligned %/temp + full-width per-cluster load graph);
      stock per-core grid is the `else for` ~971. Load-avg row + folded SoC/cluster strip ~999–1060.
    - `namespace Gpu` (~1100–1250): GPU summary drawn inside the CPU box when the gpu box isn't shown.
    - `namespace Soc` (~1355–1470): the SoC dashboard box; `comp_row` lambda draws CPU/GPU/ANE/DRAM
      component bars; `hdr_w=9` pins the SoC headline field.
    - `namespace Mem` (~1700–1870): `#11` available→cached gradient; `#20` big-layout %-on-value-line.
    - `calcSizes` (~2761+): box geometry. **When adding/altering a box type, update config validation,
      `get_min_size`, `calcSizes` band arithmetic, AND draw/collect dispatch together** — missing one
      causes blank frames / preset crashes. Presets must also handle `graph_symbol` lookups for new
      boxes (soc/docker lacked keys and crashed `apply_preset` until fixed).
- `src/osx/btop_collect.cpp`: macOS collectors (GPU residency, power, disks). GPU vram has 1 usable
  row on Apple (`mem_utilization=false`), which constrains vram-box geometry.
- `src/osx/` Apple Silicon helpers: SoC power (IOReport Energy Model channels), thermal state
  (NSProcessInfo.thermalState via objc runtime). See memory `[[apple-silicon-telemetry]]`.
- `src/btop_config.cpp`: defaults incl. `color_theme = "dusklight"` and the named `presets` string.
- `themes/dusklight.theme`: blue/orange/cyan/yellow, CVD-safe by construction (avoids the red↔green
  axis). Tracked in git and present in the Cellar `share/btop/themes` dir, so the installed binary
  resolves it by stem.

## 5. Conventions

- Conventional commit prefixes (`feat:`/`fix:`/`refactor:`/`docs:`/`test:`/`chore:`), `(osx)` scope
  for Apple-specific work. End commit messages with
  `Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>`.
- **Never push without explicit user confirmation. Never force push. Commit only when asked.**
- Plans/design docs live in `plans/` (this dir). Match the existing files' depth.
- Match the codebase's quality bar; don't impose abstractions stock btop doesn't use.

## 6. Settled decisions — do NOT re-litigate

- **#19 GPU vram dead-band collapse (DROPPED):** the apparent dead row is the live 2-row `Used`
  sparkline's near-empty 2nd row at low vram% — a monochrome-capture artifact, not a bug. Collapsing
  the offset desyncs the inner vram bottom border. Reverted; do not retry.
- **#10 (DROPPED):** util-graph baseline offset inflates the idle reading.
- **#12 (SKIPPED):** GPU box height is baked at collect-init, not preset-aware.
- **#18 (DROPPED):** its "stack Total/Used/% in the right half" needs ≥2 vram rows; Apple has 1.
- **Battery meter `invert=true` is CORRECT** — do not flip it. (The SoC battery-FLOW color at the
  draw level is a separate concern.)
- **dusklight stays the default** (user-approved).

## 7. Roadmap — next objectives (none in flight; pick with the user)

Nothing is currently in progress. Candidate next work, roughly highest-value first. Confirm scope
with the user before starting (kickoff is the time to ask; mid-execution, decide-and-proceed).

1. **Fan RPM via arm64 SMC** (long-deferred). Probe-first: confirm SMC keys readable without sudo on
   M5 Max before building UI. See memory `[[apple-silicon-telemetry]]`.
2. **Unified-memory pressure headline** — promote the macOS memory-pressure signal into a more
   prominent, glanceable indicator (it's currently a meter inside the mem box).
3. **GPU box 3-row dashboard rewrite** — richer GPU panel (freq/util/vram/power) now that the
   half-width-graph idiom from `70d759d` exists to reuse.
4. **Idle-aware reflow** — collapse near-idle boxes to reclaim space (touches `calcSizes`; higher
   risk, pair every change with wide+compact captures).
5. **Persistent global health strip**, **threshold-driven alert config**, **net compact mode**,
   **colorblind-safe semantic theme slots** — smaller polish items from the workshop backlog.

Detailed specs / rationale for the redesign program live in:

- `plans/uiux-workshop.md` — the broad roadmap and deferred-item descriptions.
- `plans/preset-design-review.md` — 35 validated findings + 14 rejected (with reasons).
- `plans/preset-implementation-plan.md` — sequenced E1–E6 milestones, code-anchored, risk register.
- `plans/docker-box.md` — Docker panel design notes.

## 8. Open follow-ups (small)

- **Color/aesthetic eyeball** by the user in a real terminal for: dusklight overall, the `70d759d`
  full-width cluster graphs + right-aligned columns, the #11 available→cached gradient, the #20
  %-color on the value line, the E3 cool→hot temp gradient. Mono captures can't confirm these.
- **Stale `--version`** (`1.4.6+eafb176`): bump the git-describe tag on a future build if desired.
