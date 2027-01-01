# PULSE Client — Project Status

**Version:** v0.1.0 (Milestone 1 — foundation)
**Last updated:** 2027-01-01
**Target:** Geometry Dash 2.2091 · Geode SDK 6.2.0 · Windows x64 · C++23

## Summary

Milestone 1 delivered the complete platform-independent `pulse_core` engine
(config, modules, keybinds, profiles, session integrity, replay/TAS, physics
model, analytics, creator suite, plugin registry), a Cocos2d-only in-game
runtime layer (hooks, HUD, paged menu, settings editor, statistics view), the
build/test infrastructure, a green cloud build and a first `.geode` artifact
that loads inside Geometry Dash 2.2091 + Geode 6.2.0.

- **Core unit tests:** 97 / 97 passing locally (MinGW g++ 16.2, CMake + Ninja)
  and on GitHub Actions Linux (`ctest`, run 53065500381).
- **Geode cloud build:** green on `main` (run 53067049456, commit 14418c3);
  artifact `pulse.client.geode` 309,864 bytes downloaded and inspected.
- **In-game load:** verified — mod binary loads, all ten `$modify` hooks are
  enabled, `PULSE Client 0.1.0 initialized (15 modules)` logged, no ERROR/FATAL
  lines, save directory scaffold created.
- **In-game interactive behavior** (HUD, panel, toggles, playback, No-Clip):
  not yet manually verified; see `TESTING.md`.

## Session Integrity

**Status: GREEN.** No assistance-contaminated data was used to build, verify, or
report this milestone. All tests are deterministic unit tests on synthetic
inputs. No official Geometry Dash statistics, leaderboards, or progression
were touched.

## What Works (verified)

| Area | Evidence |
|---|---|
| JSON parser/writer with depth/size caps | `json_roundtrip_and_limits` |
| Config migration v0→v1, corrupt recovery | `config_migration_and_recovery` |
| Module registry, validation, search | `module_registry_state_and_search` |
| Keybind parsing, conflicts | `keybind_parser_and_conflicts` |
| Built-in/custom profiles | `profiles_builtin_and_custom` |
| Session integrity latching | `session_integrity_latches_assistance` |
| Replay codec, recorder, playback, library | replay tests (18) |
| Macro editor, Frame Correction engine | replay tests |
| Physics simulator + Frame Analyzer | physics tests (16) |
| Statistics, visualization, recommendations | analytics tests (15) |
| Creator generators, SVG/image, blueprints, editor analysis | editor tests (17) |
| Plugin manifests, versions, dependencies | plugins tests (25) |
| Linux CI core build + tests | Actions run 53065500381 success |
| Windows Geode build + artifact | Actions run 53067049456 success |
| Mod load in GD 2.2091 + Geode 6.2.0 | 2026-12-31 20:14:06 log |

## Implemented and Loading, Interactive Behavior Pending

| Area | Status |
|---|---|
| `PulseClient` runtime wiring | `[V]` load/init verified; behavior pending |
| `GameHooks.cpp` ($modify hooks) | `[V]` all 10 hooks enabled; effects pending |
| `PulseOverlay` (HUD, panel, settings, stats) | `[C]` compiled; not visually verified |
| Module catalog (15 runtime modules) | `[V]` 15 modules registered at init |
| Resources (logo, themes, click pack) | `[V]` packaged in `.geode` |

## Not Yet Started (Milestones 2–20)

Macro Studio UI, Frame Correction UI, advanced practice tooling (start
positions, checkpoints, section loop, speed control), real input/CPS graphs,
physics analyzer UI, hitbox detail modes, click sounds, showcase renderer,
FFmpeg pipeline, hardware encoding, themes beyond accent cycling, keybind
editor UI, profile editor UI, plugin panel, editor utilities runtime wiring,
localization/accessibility, performance work, and milestone documentation
through v2.0.0.

## Next

1. Interactive runtime pass (HUD, TAB panel, toggles, No-Clip, replay).
2. Milestone 2: fix anything the interactive pass exposes; harden practice
   isolation and complete runtime behavior verification.
3. Milestone 3: Macro Studio and Frame Correction UI.

## Repository

`https://github.com/benjonesfr-glitch/pulse-client` — `main` tracks all
commits through the green CI run.
