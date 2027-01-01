# PULSE Client â€” Project Status

**Version:** v0.1.0 (Milestone 1 â€” foundation)
**Last updated:** 2026-12-31
**Target:** Geometry Dash 2.2091 Â· Geode SDK 6.2.0 Â· Windows x64 Â· C++23

## Summary

Milestone 1 delivered the complete platform-independent `pulse_core` engine
(config, modules, keybinds, profiles, session integrity, replay/TAS, physics
model, analytics, creator suite, plugin registry), a Cocos2d-only in-game
runtime layer (hooks, HUD, paged menu, settings editor, statistics view), and
the build/test infrastructure.

- **Core unit tests:** 97 / 97 passing locally (MinGW g++ 16.2, CMake + Ninja).
- **Geode cloud build:** workflow files are authored locally in
  `.github/workflows/` but not yet pushed (see "Blocked").
- **In-game verification:** NOT performed yet. Runtime code has not been
  compiled against the Geode SDK or loaded by Geometry Dash.

## Session Integrity

**Status: GREEN.** No assistance-contaminated data was used to build, verify, or
report this milestone. All tests are deterministic unit tests on synthetic
inputs. No official Geometry Dash statistics, leaderboards, or progression
were touched.

## What Works (verified locally)

| Area | Evidence |
|---|---|
| JSON parser/writer with depth/size caps | `json_roundtrip_and_limits` |
| Config migration v0â†’v1, corrupt recovery | `config_migration_and_recovery` |
| Module registry, validation, search | `module_registry_state_and_search` |
| Keybind parsing, conflicts | `keybind_parser_and_conflicts` |
| Built-in/custom profiles | `profiles_builtin_and_custom` |
| Session integrity latching | `session_integrity_latches_assistance` |
| Replay codec, recorder, playback, library | replay tests (18) |
| Macro editor, Frame Correction engine | replay tests (18) |
| Physics simulator + Frame Analyzer | physics tests (16) |
| Statistics, visualization, recommendations | analytics tests (15) |
| Creator generators, SVG, blueprints, editor analysis | editor tests |
| Plugin manifests, versions, dependencies | plugins tests (25) |

## Implemented but Unverified (needs Geode compile + runtime test)

| Area | Status |
|---|---|
| `PulseClient` runtime wiring | Written, never compiled with Geode |
| `GameHooks.cpp` ($modify hooks) | Written against generated 2.2091 bindings, never compiled |
| `PulseOverlay` (HUD, panel, settings, stats) | Written, never compiled |
| Module catalog (15 runtime modules) | Written, never compiled |
| Resources (logo, themes, click pack) | Created files, not yet packaged |

## Not Yet Started (Milestones 2â€“20)

Macro Studio UI, Frame Correction UI, advanced practice tooling (start
positions, checkpoints, section loop, speed control), real input/CPS graphs,
physics analyzer UI, hitbox detail modes, click sounds, showcase renderer,
FFmpeg pipeline, hardware encoding, themes beyond accent cycling, keybind
editor UI, profile editor UI, plugin panel, editor utilities runtime wiring,
localization/accessibility, performance work, and milestone documentation
through v2.0.0.

## Blocked / Outstanding

1. **GitHub workflow scope.** The `gh` OAuth token has `repo` scope only.
   Pushing `.github/workflows/*.yml` is rejected without the `workflow` scope.
   `gh auth refresh -s workflow` was started and is awaiting browser approval.
   Until approved, CI cannot run and no `.geode` artifact can be produced.
2. **Geode compile feedback.** First Geode CI compile is expected to surface
   API mismatches in the runtime layer; iterate until green.
3. **In-game verification.** Install the built `.geode` into the local Geode
   6.2.0 / GD 2.2091 installation and log results in `TESTING.md`.

## Repository

`https://github.com/benjonesfr-glitch/pulse-client` â€” `main` at commit
"v0.1.0 core engines, runtime layer, resources".
