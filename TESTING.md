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
Correction, Plugin API (25), Physics simulator (16), FrameAnalyzer, Editor
generators/image/SVG/blueprint/analysis/backups (17), core JSON/config/modules/
keybinds/profiles/session, Analytics stats/visualization/recommendations/export (15).

## 2027-01-01 — GitHub Actions: Core Tests (Linux, C++23)

Run `53065500381` (later commits also green): **success**.
`pulse_core unit tests (Linux, C++23)` — configure, build, `ctest` all passed
on `ubuntu-latest`.

## 2027-01-01 — GitHub Actions: Build Geode Mod (Windows x64)

Iterations on `main`:

| Run | Commit | Result | Cause / fix |
|---|---|---|---|
| 53065500440 | 2eb81f2 | fail (configure) | CMake keyword/plain `target_link_libraries` mix with Geode's `GeodeFile.cmake` → made plain |
| 53065798743 | af46f5e | fail (compile) | `CCTextInputNode`/`CCMenuItemSpriteExtra`/`TextInputDelegate` are global, not `cocos2d::`; `drawCircle` arg order; `std::max` type |
| 53066309741 | d82da04 | fail (compile) | `ActiveAttempt::highest` field name in overlay |
| 53066659386 | a9fce31 | fail (link) | `CCTextInputNode::closeActiveInput` not exported in 2.2091 bindings → replaced with virtual `onClickTrackNode(false)` |
| 53067049456 | 14418c3 | **success** | `.geode` packaged and uploaded |

Artifact: `PULSE-v0.1.0-Windows` / `pulse.client.geode` (309,864 bytes), downloaded
with `gh run download 53067049456 -n PULSE-v0.1.0-Windows`.

Archive contents (`tar -tf pulse.client.geode`):

```
.geode_cache
changelog.md
mod.json
pulse.client.dll
resources/pulse.client/click-pack.json
resources/pulse.client/ember.json
resources/pulse.client/logo.png
resources/pulse.client/midnight.json
resources/pulse.client/mint.json
```

## 2027-01-01 — In-game load test: GD 2.2091 + Geode 6.2.0 (local install)

1. Copied `pulse.client.geode` into
   `C:\Program Files (x86)\Steam\steamapps\common\Geometry Dash\geode\mods\`.
2. Started Steam (silent) then `GeometryDash.exe`.
3. Geode log `Geode 2026-12-31 20.14.06.log` observed (excerpt):

```
Loading mod pulse.client v0.1.0
Loading binary for mod pulse.client
Enabled PlayLayer::onExit hook at 0x7ff73bb4b550 for pulse.client
Enabled PlayLayer::destroyPlayer hook at 0x7ff73bb42390 for pulse.client
Enabled PlayLayer::resetLevel hook at 0x7ff73bb48c00 for pulse.client
Enabled PlayLayer::levelComplete hook at 0x7ff73bb361b0 for pulse.client
Enabled GJBaseGameLayer::update hook at 0x7ff73b9706d0 for pulse.client
Enabled GJBaseGameLayer::handleButton hook at 0x7ff73b96c5b0 for pulse.client
Enabled MenuLayer::init hook at 0x7ff73baa20c0 for pulse.client
Enabled PauseLayer::customSetup hook at 0x7ff73bb068e0 for pulse.client
Enabled LevelEditorLayer::init hook at 0x7ff73ba1d8e0 for pulse.client
Enabled EditorUI::init hook at 0x7ff73b7d9630 for pulse.client
[PULSE Clie>]: PULSE Client 0.1.0 initialized (15 modules, save dir C:\Users\seth\AppData\Local\GeometryDash\geode\mods\pulse.client\pulse)
```

- Game stayed running, main menu reached, **no ERROR/FATAL log lines** from
  PULSE or Geode during startup.
- Save directories created: `pulse/backups`, `pulse/exports`, `pulse/replays`.
- **Not yet verified interactively:** HUD visibility, TAB panel rendering,
  module toggles, settings editor, pause-menu PULSE button, No-Clip behavior in
  a level, replay auto-record/playback. Those need a visual/manual pass.

## Planned interactive verification checklist (Milestone 2)

1. Open a level in normal mode → overlay HUD appears; TAB opens panel.
2. Toggle each registered module; confirm visible effect and no crash.
3. Press F6 without a replay → status toast; with saved replay → playback +
   assisted latch; level completion does not grant official progress.
4. Trigger No-Clip → pass through hazards without death.
5. Inspect `geode/logs/` for errors and record excerpts here.
