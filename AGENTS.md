# PULSE Client — Working Agreement

This file is the operating contract for every developer or agent touching the
repository. Read it before changing code.

## Mission

PULSE Client is an original Geometry Dash 2.2091 utility for Windows x64 built
on Geode SDK 6. Target release v2.0.0. The product combines an advanced
practice environment, replay/TAS tooling, physics and input analytics, creator
suites, and a built-in showcase workflow.

## Hard Rules

1. **No fabricated results.** Never claim a build passed, a test passed, or a
   feature runs in-game unless it was executed and observed. CI logs and local
   command output are the only evidence.
2. **No invented APIs.** Every Geode/Geometry Dash call must exist in the Geode
   SDK headers or in the generated GD 2.2091 bindings. Read the header first.
3. **Integrity isolation is non-negotiable.** Any module that is not
   GREEN-classified latches the current attempt as assisted for its whole
   lifetime. Assisted attempts are isolated from official progress and stats.
4. **No anti-cheat bypass, concealment, fake completion or spoofing** of
   Geometry Dash's servers, leaderboards, or anti-cheat. Replay playback is a
   visibly assisted / isolated mode, never a legitimate run.
5. **Honest feature statuses.** Use the status legend below. A feature that is
   only a core module without runtime wiring stays `[C]` or `[I]`, never `[V]`.
6. **No placeholder masquerading as done.** Real code, explicit `// FILL:`
   markers where an offset/value must be gathered from a live game, and a
   documented limitation for anything not supported.
7. **Complete deliverables.** No elided loops, TODOs in place of logic, or
   stubbed functions in shipped paths.
8. **File ownership.** One writer per file at a time. Coordinate before editing
   another worker's module. `src/core/**` is shared foundation and changes
   require re-running the full core test suite.

## Status Legend

| Tag | Meaning |
|---|---|
| `[ ]` | Planned, not started |
| `[~]` | In progress |
| `[I]` | Implemented in source, not yet compiled in a verified build |
| `[C]` | Compiles |
| `[T]` | Unit/integration tests pass |
| `[V]` | Verified in-game on GD 2.2091 + Geode 6.2.0 |
| `[B]` | Blocked or known-broken |

## Repository Layout

- `src/core/` — dependency-free foundation: JSON, config, modules, keybinds,
  profiles, session integrity.
- `src/replay/`, `src/physics/`, `src/analytics/`, `src/editor/`,
  `src/plugins/` — pure C++23 engines compiled into `pulse_core`.
- `src/app/` — `PulseClient` singleton: runtime state, persistence paths,
  attempt lifecycle, replay recording/playback.
- `src/hooks/` — Geode `$modify` hooks translating GD callbacks into client
  calls.
- `src/ui/` — Cocos2d-only overlay (HUD, toasts, paged module panel, settings
  editor, statistics view).
- `src/modules/` — runtime module catalog (only modules with real behaviour).
- `tests/core/` — unit test harness and suites for every `pulse_core` module.
- `docs/` — engine and plugin documentation.
- `resources/` — embedded assets referenced by `mod.json`.

## Build & Test Commands

### Core only (no Geode SDK required)

```powershell
cmake -S . -B build-core -DPULSE_CORE_ONLY=ON -G Ninja
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

### Full Geode mod

```powershell
$env:GEODE_SDK = "C:\path\to\geode-sdk"
cmake -S . -B build -G Ninja
cmake --build build
```

CI: `.github/workflows/build.yml` (Windows, Geode SDK from `mod.json`) and
`.github/workflows/test.yml` (Linux, core tests).

## Runtime Notes

- `mod.json` targets `geode` 6.2.0 and GD `2.2091` (matches the installed
  Geode 6.2.0 loader).
- Hooks live in `src/hooks/GameHooks.cpp`. `PlayLayer::destroyPlayer`,
  `PlayLayer::levelComplete`, `PlayLayer::resetLevel`, `PlayLayer::onExit`,
  `GJBaseGameLayer::update` (virtual) and `GJBaseGameLayer::handleButton`
  (non-virtual, hooked by address) are the only gameplay hooks.
- `GJBaseGameLayer::PostUpdate` / `GJBaseGameLayer::destroyPlayer` are inline
  in the bindings and cannot be hooked; use the `PlayLayer` overrides.
- Ticks are 240 Hz simulation ticks derived from accumulated `update(float dt)`
  time; rendered frames never stand in for ticks.
- The overlay is a retained singleton layer re-parented onto each running scene.
  Its menu rebuilds happen only from `PulseOverlay::update()`, never inside
  menu callbacks.
- Save data lives under `Mod::get()->getSaveDir()/pulse/`.

## Definition of Done for a Milestone

- [ ] All affected `pulse_core` tests pass locally and in CI.
- [ ] Geode CI build green; `.geode` artifact downloaded and inspected.
- [ ] In-game verification logged in `TESTING.md` (or explicitly marked not
      yet runtime-verified).
- [ ] `FEATURES.md`, `CHANGELOG.md`, `PROJECT_STATUS.md`, `BUGS.md` updated.
- [ ] No release/tag published without the repository owner's authorization.
