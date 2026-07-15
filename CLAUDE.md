# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this repo is

A fork of **btop++** (C++23 terminal resource monitor) reshaped into an **Apple-Silicon-first
workflow monitor** for an M5 Max, used as the user's daily `btop` (a Homebrew replacement). Upstream
cross-platform support (Linux/BSD) is intact, but all active development targets macOS/arm64.

**Read `plans/objectives-and-roadmap.md` first** — it's the maintained handoff doc (mission, shipped
state, settled decisions, prioritized roadmap). The other `plans/*.md` hold design detail. This file
covers build/test/architecture; that doc covers project direction.

## Build & run

```bash
make -j$(sysctl -n hw.ncpu)     # build -> bin/btop  (~6-7s; GPU_SUPPORT auto-on for macos/arm64, -std=c++23)
./bin/btop                       # run the freshly built binary
make clean                       # remove obj/; distclean also removes bin/
```

Harmless build warnings: unused `-framework`, `-fstack-clash-protection`. The Makefile auto-detects
PLATFORM/ARCH and selects `src/<platform>/btop_collect.cpp`; macos/arm64 enables `-DGPU_SUPPORT`.

**Sandbox gotcha**: GPU detection shells out to `sysctl -n machdep.cpu.brand_string`; in a sandboxed
shell that call can fail, silently flipping `GPU_SUPPORT=false` and breaking the link with missing
`Gpu::`/`Soc::` symbols. If that happens, force it: `make -B GPU_SUPPORT=true -j$(sysctl -n hw.ncpu)`.

## Tests

Tests are CMake + GoogleTest only (the Makefile does not build them):

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build                          # all tests
ctest --test-dir build -R <name>                # single test by name
./build/tests/btop_test --gtest_filter='Suite.Case'   # or filter directly
```

Test sources live in `tests/` (currently `tools.cpp`). Coverage is thin — most behavior is verified
by running the TUI under capture (see below), not by unit tests.

## Verifying TUI/layout changes (this is how work is checked here)

Unit tests don't cover rendering. Validate visual/layout changes with a PTY capture against an
**isolated** config, never the user's live config:

- Harness: `/tmp/btopcap_env.py` (pyte) via venv `/tmp/btv/bin/python`; `CAP_ROWS`/`CAP_COLS` set size.
  **These live in `/tmp` and vanish on reboot — check they exist before relying on them.** To recreate:
  `python3 -m venv /tmp/btv && /tmp/btv/bin/pip install pyte`, then a small script that forks
  `bin/btop` in a `pty` at `CAP_ROWS`×`CAP_COLS` with the isolated env below, feeds output through a
  `pyte.Screen` for N seconds, and dumps the screen text.
- Isolated config: `XDG_CONFIG_HOME=/tmp/<dir>` and the file MUST be at `<dir>/btop/btop.conf`
  (the `btop/` subdir is required, or btop silently uses defaults).
- Capture wide (~48×158) and compact (~44×120). The **Docker box needs ≥30s** to capture — async
  `docker stats` blocks ~2s and the panel shows "Querying Docker…" on short runs.
- **Captures are MONOCHROME.** Color, gradient, bold, dim, and meter-fill magnitude are NOT verifiable
  from pyte dumps. For theme/color, either raw-ANSI capture (`/tmp/rawcap2.py`: raw PTY +
  `COLORTERM=truecolor`, grep a theme-unique truecolor escape) or flag the item for the user's
  real-terminal eyeball. Do not report a color change "done" from a mono capture.

## Architecture (the big picture)

**One background thread does collect→draw.** `btop.cpp` spawns a single `Runner` pthread; each tick it
calls every enabled box's `collect()` then its `Draw::` function, concatenates the per-box output
strings, and writes the frame. The main thread handles input/menus. `Runner::active/stopping/redraw`
atomics coordinate; `Global::resized` triggers geometry recompute.

**Each box is a namespace** declared in `src/btop_shared.hpp`: `Cpu`, `Mem`, `Net`, `Proc`, `Gpu`,
and the fork-added `Soc` and `Docker`. A box namespace owns its geometry externs
(`box`, `x/y/width/height`, `b_x/b_y/b_width/b_height`, `shown`, `redraw`), an info `struct`, and
`collect(bool no_update) -> info&`.

**Collection is platform-specific; drawing is shared.**

- `src/<platform>/btop_collect.cpp` (`linux/`, `osx/`, `freebsd/`, `netbsd/`, `openbsd/`) each
  implement the same `collect()` signatures. Apple sensor helpers live in `src/osx/`:
  `apple_silicon_gpu.cpp` (GPU active-residency, vram, freq), `sensors.cpp`, `smc.cpp`.
- `src/btop_draw.cpp` holds all `Draw::draw_*()` functions plus `Draw::calcSizes()`, which computes
  every box's position/size from terminal dims + `shown_boxes` + the active preset.

**Adding or resizing a box means touching four places together** (missing one → blank frames or
preset crashes): config validation, `get_min_size`, the `calcSizes` band arithmetic, and the
collect/draw dispatch. Presets must also supply `graph_symbol` keys for any new box (soc/docker once
crashed `apply_preset` for lack of them).

**Config & presets**: `src/btop_config.cpp` holds compiled defaults (incl. `color_theme` and the
`presets` string) and validation. The fork extends presets with a named grammar
`Label@box:page:filter ...` (e.g. `Docker@cpu:0:default,docker:0:default,...`); `apply_preset` swaps
`shown_boxes` to switch whole layouts per task.

**Themes**: `themes/*.theme` loaded by `src/btop_theme.cpp`. Draw code references gradients by name
(`cpu`, `temp`, `used`, `free`, `available`, `cached`); changing a gradient's color retargets every
widget that uses it. The fork's compiled default is `dusklight` (CVD-safe blue/orange/cyan/yellow).

### Apple-Silicon specifics (the fork's reason to exist)

- **No-sudo telemetry**: SoC/CPU/GPU/ANE/DRAM/wall power via IOReport (Energy Model channels) +
  AppleSmartBattery; P/E cluster split from `hw.perflevelN`; GPU usage = frequency-weighted active
  residency; thermal state via `NSProcessInfo.thermalState` (objc runtime). Same approach as `macmon`.
- **Two extra boxes** beyond stock btop: `soc` (Apple power/thermal dashboard) and `docker` (async
  `docker stats` table). The Apple **P/E heatmap** lives in `draw_cpu` behind `if (core_heatmap)`.
- **GPU vram has only 1 usable row** on Apple (`mem_utilization=false`) — this constrains vram-box
  geometry; don't assume ≥2 rows.

## Editing discipline (repo-specific)

- **`src/btop_draw.cpp` is tab-indented and dense; the Edit tool is brittle there.** Prefer a small
  Python patch script doing `str.replace(old, new, 1)` with `count==1` assertions, or exact-line
  splicing. Edit is fine for single distinctive lines and the less-dense files (`btop_config.cpp`,
  `btop_theme.cpp`).
- **Probe-first for new Apple sensors**: write a throwaway probe confirming the data source returns
  sane values before building UI on it (this avoided wasted work on fan RPM and per-cluster GHz).

## macOS install trap (critical)

The user runs the build as their daily binary at `/opt/homebrew/Cellar/btop/<ver>/bin/btop`
(symlinked from `/opt/homebrew/bin/btop`). **Never `cp -f` over the running Mach-O** — it SIGKILLs the
process (`Killed: 9` / exit 137). Always unlink-then-copy to a fresh inode, and only when the user
asks to install live:

```bash
SRC=./bin/btop; TGT=$(readlink -f /opt/homebrew/bin/btop)
cp "$TGT" "$TGT.bak-<tag>"          # backup
chmod u+w "$TGT"; rm "$TGT"         # unlink (running btop keeps the old inode)
cp "$SRC" "$TGT"; chmod 755 "$TGT"
codesign --force --sign - "$TGT"    # ad-hoc re-sign
codesign --verify --verbose "$TGT"; "$TGT" --version   # must exit 0
```

The running instance stays on the old inode until relaunched — tell the user to quit & relaunch.

## Conventions

- **Code style follows upstream** (see `CONTRIBUTING.md`): tab indentation (width 4), alternative
  operators `and`/`or`/`not` instead of `&&`/`||`/`!`, opening `{` on the same line.
- Conventional commit prefixes; use the `(osx)` scope for Apple-specific work
  (`feat(osx):`, `fix(osx):`). End commit messages with
  `Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>`.
- **Never push or force-push without explicit user confirmation; commit only when asked.** Active
  branch is `gpu-apple-silicon-nosudo`.
- Plans/design docs go in `plans/`.
- Editing the live `~/.config/btop/btop.conf`: kill any running btop first — `save_config_on_exit`
  rewrites the file on exit and will clobber manual edits.
