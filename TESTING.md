# PULSE Client — Testing Log

Every entry records the exact command and observed result. Anything not run is
marked "not run".

## 2026-12-31 — Local core build and unit tests (MinGW g++ 16.2, CMake + Ninja)

```
cmake -S . -B build-core -DPULSE_CORE_ONLY=ON -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

Observed:

- `pulse_core` compiled, `pulse_core_tests.exe` linked.
- `ctest`: `1/1 Test #1: pulse_core_tests ... Passed 0.90 sec`, `100% tests passed out of 1`.
- Test binary summary: **97 passed, 0 failed, 97 total**.

Suites exercised: replay codec/recorder/playback/library, MacroEditor, Frame
Correction, Plugin API, Physics simulator, FrameAnalyzer, Editor generators/
image/SVG/blueprint/analysis/backups, core JSON/config/modules/keybinds/
profiles/session, Analytics stats/visualization/recommendations/export.

Notes:
- Earlier worker reports mentioned intermediate editor test failures; the final
  integrated tree passes all 97.
- Compile warnings: `pulse_core` built with `-Wall -Wextra -Wpedantic`
  (unused-parameter suppressed by CMake for vendor-shaped signatures).

## Not yet run

- Geode SDK build of `PULSE` shared library (needs CI; local SDK checkout
  6.1.0 lacks generated `Geode/modify/*` headers for 2.2091).
- GitHub Actions `build.yml` — workflows not pushed yet (OAuth scope).
- GitHub Actions `test.yml` — same.
- In-game load/run in Geometry Dash 2.2091 with Geode 6.2.0.

## Planned in-game verification checklist (Milestone 2)

1. Load GD, open Geode mod list → PULSE Client listed and enabled.
2. Open a level in normal mode → overlay HUD appears; TAB opens panel.
3. Toggle each registered module; confirm visible effect and no crash.
4. Press F6 without a replay → status toast; with saved replay → playback +
   assisted latch; level completion does not grant official progress.
5. Trigger No-Clip → pass through hazards without death.
6. Inspect `geode/logs/` for errors and record excerpts here.
