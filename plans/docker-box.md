# Bundle 4 — Docker container panel (new `docker` box)

A new full-width box type that lists running Docker containers with live
CPU / memory stats, mirroring the `soc` box's vertical-band integration.
Gated behind `__APPLE__` (only the macOS collector is implemented on this
branch).

## Data source (no daemon library, just the CLI — same spirit as the no-sudo telemetry)

`docker stats --no-stream` blocks ~2 s (it samples), so it **cannot** run
synchronously in btop's collect cycle. Collection is therefore async:

- `Docker::collect()` keeps a `std::future<docker_info>` in flight.
    - If the future is ready, harvest it into `current_docker` and relaunch.
    - The ~2 s call duration naturally rate-limits polling to ~2 s; no extra
      throttle needed.
    - `std::async(launch::async, ...)`; `quick_exit` in `clean_quit` skips the
      blocking future destructor at shutdown, so no exit hang.
- Poller (`poll_docker`) runs two CLI calls via `popen`, absolute path
  resolved once (`/usr/local/bin/docker`, `/opt/homebrew/bin/docker`, or
  `command -v docker`):
    - `docker ps  --format '{{.Names}}\t{{.Image}}\t{{.Status}}\t{{.State}}'`
      → establishes the list + availability (fast); health parsed from Status
      `(healthy)`/`(unhealthy)`.
    - `docker stats --no-stream --format '{{.Name}}\t{{.CPUPerc}}\t{{.MemUsage}}\t{{.MemPerc}}'`
      → CPU% and mem used/limit; merged onto the ps list by name.
    - daemon down / not installed → `available=false` + human error string.

## Box wiring (same ~9 sites as `soc`, all under `__APPLE__`)

1. `btop_shared.hpp` — `Docker` namespace: geometry globals, `container`
   struct, `docker_info` struct, `collect`/`draw`.
2. `osx/btop_collect.cpp` — `poll_docker` (popen + parse + byte parsing) and
   `Docker::collect` (future harvest).
3. `btop_draw.cpp` — `Docker` namespace draw globals + `draw()` table; the
   `Docker::total_height` band in `calcSizes`, absorbed by Mem/Net/Proc
   alongside `Soc::total_height`.
4. `btop_config.hpp` — `valid_boxes += "docker"`.
5. `btop_config.cpp` — preset validator `is_in += "docker"`.
6. `btop_tools.cpp` — `get_min_size` accounts for docker min height/width.
7. `btop.cpp` — collect + draw dispatch (try/catch `"Docker:: -> "`).
8. `btop_menu.cpp` — shown_boxes help text.

## Draw (table)

Header: `NAME  STATE  CPU%  MEM`. One colored row per container (state dot
green=running/red=exited, health tint). CPU% via temp gradient, mem used /
limit + %. Clip to band height with `+N more` indicator. No scroll v1.

## Verify

- 7 live containers present (firecrawl-_, hermes-_).
- PTY capture at 50×210 and 40×120; confirm rows render + layout closes.
- Daemon-down path: rename docker on PATH? No — just confirm the
  `available=false` branch renders a clean "Docker unavailable" message
  (exercise by pointing at a bad DOCKER_HOST in a temp run).
- Install to /opt/homebrew, smoke-test, commit (no push).
