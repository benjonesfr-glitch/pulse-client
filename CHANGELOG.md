# Changelog

All notable changes to PULSE Client are recorded here. Format follows
Keep a Changelog; versions follow the project roadmap (v0.1.0 â†’ v2.0.0).

## [Unreleased]

### Changed
- Overlay navigation redesigned as a compact top category bar with one stored
  dropdown per category (multi-column list) plus a PULSE control dropdown
  (search, favorites, active filter, profiles, themes, scale, settings, reset
  layout). `ui.v3.menu` persists the open menu across restarts.
- PULSE control panel widened to 280 px; category dropdown columns widened to
  270 px so all Gameplay/Practice module names fit untruncated.
- Hover highlight is drawn as an accent outline so checkboxes stay readable
  under the cursor (translucent CCDrawNode fills rendered opaque).
- Module rows: left-click anywhere on the row toggles the module (press
  action); settings/open arrow opened with right-click. Rows have a larger
  checkbox (14 px) and unambiguous state marks: green check when enabled,
  dark box with a thin red X when disabled.
- One-shot runtime actions (Replay transport, Macro Studio, Frame Correction
  actions) now render with a purple play button instead of a checkbox, and
  their popover states "One-shot action - press the play button to run". These
  modules fire once and auto-disable by design; previously they looked like
  toggles that refused to stay on.
- Switching or closing a menu clears the hidden search query and
  favorites/active filters so they cannot silently reopen or stale-filter.

### Fixed
- Font atlas baseline fixed in `tools/gen_font.py` (glyphs no longer clipped)
  and regenerated atlases.
- Startup crash (`0xc0000374`) caused by font resource path; fonts now load
  from `pulse.client/pulse_regular.fnt` and `pulse.client/pulse_medium.fnt`.
- Removed duplicate config write on module toggle (ModuleManager change
  callback already persists configuration).

### Added
- `docs/guides/replay-macro-frame-correction.md` — practical recording,
  playback, Macro Studio and Frame Correction usage with troubleshooting.

## [0.1.0] â€” 2026-12-31 â€” Milestone 1: Foundation

### Added

**Core (`pulse_core`, dependency-free C++23)**
- `core/Json`: self-contained JSON value, parser and deterministic writer with
  depth limit 64 and 64 MiB input cap.
- `core/Config`: versioned config document, v0â†’v1 migration, corrupt-file
  quarantine and default restoration, atomic `.tmp` + `.bak` saves.
- `core/Modules`: module definitions, typed settings with strict validation
  (out-of-range values are rejected, never clamped), favorites, recents, fuzzy
  search, JSON state persistence.
- `core/Keybinds`: key chord parsing, multiple bindings per action, conflict
  detection, import/export.
- `core/Profiles`: 9 built-in profiles (module presets), custom snapshot
  profiles, per-level profile bindings, import/export.
- `core/Session`: per-attempt integrity latch. Any non-green module active at
  attempt start or toggled mid-attempt permanently marks that attempt
  assisted and blocks official progress for it.

**Replay & TAS (`replay/`)**
- Versioned binary replay format (`PULSRP10`, header JSON, FNV-1a checksum,
  strict size/event limits).
- `ReplayRecorder`, `ReplayPlayback`, `ReplayLibrary` (non-overwriting saves,
  crash journals, import/export).
- `MacroEditor`: selection, insert/delete, tick/time shifting, player swap and
  mirror, hold pairing, undo/redo.
- `CorrectionEngine`: Analysis, Replay Correction, Practice Demonstration and
  Manual Snap modes with separate press/release tolerances (1â€“30 ticks),
  hold preservation and deterministic matching gates.

**Physics & Analysis (`physics/`)**
- 240 TPS deterministic offline physics approximation covering all 14 game
  modes, pads, orbs and portals.
- `PhysicsSimulator` snapshot/restore, prediction, alternative-input search.
- `Trajectory`, `SnapshotRing`, `FrameAnalyzer` timing windows.

**Analytics (`analytics/`)**
- `StatsTracker` with isolated unassisted/assisted buckets, bounded retention.
- Progress heatmaps, CPS timeline, timing histograms, consistency and activity
  series.
- Rule-based training recommendations and deterministic CSV/JSON export.

**Creator suite (`editor/`)**
- Procedural structure generators (lines, rectangles, circles, BÃ©zier, spiral,
  waveform, gradient, seeded decoration) with object caps.
- Image-to-object converter (PPM/BMP, median-cut palette, Floydâ€“Steinberg
  dithering) and SVG shape importer.
- Blueprint save/load with validation and backups; editor group/trigger
  analysis and backup manager.

**Plugins (`plugins/`)**
- Declarative plugin manifests, SemVer constraints, dependency resolution,
  permissions, lifecycle state, module bridge; two built-in example plugins.

**Geode runtime layer (authored, not yet compiled)**
- `app/PulseClient`: singleton wiring all managers, persistence under
  `saveDir/pulse`, attempt lifecycle, input recording/playback, status/toasts.
- `hooks/GameHooks.cpp`: `PlayLayer` lifecycle hooks, `GJBaseGameLayer::update`
  and `handleButton` hooks, `MenuLayer`, `PauseLayer`, `LevelEditorLayer`,
  `EditorUI` hooks.
- `ui/PulseOverlay`: HUD (FPS, frame time, CPS, attempts, timer, integrity
  status), toast notifications, paged module panel with category cycling and
  search, per-module settings editor, statistics view, theme cycling.
- `modules/ModuleCatalog`: 15 runtime modules across General, Labels,
  Statistics, Performance, Practice, Hitboxes and Replay.

**Infrastructure**
- `mod.json` targeting GD 2.2091 and Geode 6.2.0.
- CMake build for `pulse_core`, tests, and the Geode mod.
- 97 unit tests across 9 suites.
- Resources: logo, three theme JSON files, default click pack manifest.
- GitHub Actions workflows authored for Windows Geode packaging and Linux
  core tests (pending push with `workflow` token scope).
- Docs: `ARCHITECTURE.md`, `AGENTS.md`, `PROJECT_STATUS.md`, `ROADMAP.md`,
  `BUGS.md`, `FEATURES.md`, `TESTING.md`, `HANDOFF.md`,
  `docs/developer/*`, `docs/plugins/README.md`.

### Verified after implementation (2027-01-01)

- GitHub Actions Core Tests green on Linux (run 53065500381).
- GitHub Actions Build Geode Mod green (run 53067049456); artifact
  `pulse.client.geode` (309,864 bytes) downloaded and contents inspected.
- Installed in local GD 2.2091 + Geode 6.2.0: mod loads, ten `$modify` hooks
  enabled, `PULSE Client 0.1.0 initialized (15 modules)` logged, no errors.
- Interactive runtime behavior still pending verification.

### Known limitations at 0.1.0

See `BUGS.md`.
