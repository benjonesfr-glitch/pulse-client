# PULSE Client — Feature Matrix

Legend: `[ ]` planned · `[~]` in progress · `[I]` implemented in source, not
compiled in a verified Geode build · `[C]` compiles · `[T]` tests pass ·
`[V]` verified in GD 2.2091 + Geode 6.2.0 · `[B]` blocked/known issue.

## Foundation (pulse_core)

- [T] Self-contained JSON parser/writer with depth and size limits
- [T] Versioned config, v0→v1 migration, corrupt-file quarantine, atomic save
- [T] Module registry with typed settings, validation, search, state JSON
- [T] Keybind chord parsing, conflict detection, import/export
- [T] Built-in and custom profiles, per-level profile bindings
- [T] Session integrity latch (assisted attempts isolated for full lifetime)

## Practice & gameplay runtime

- [I] No-Clip Practice (death blocking via `PlayLayer::destroyPlayer`)
- [I] Auto Retry, Instant Restart, Quick Exit, Session Timer, Attempt Counter
- [I] Copy Level Info to clipboard
- [I] Death Markers (percentage positions stored per attempt)
- [I] Player Hitbox Overlay (rectangles drawn in world layer)
- [I] Session Statistics HUD (attempts, best %, practice %, CPS)
- [I] Performance Stats overlay (FPS, frame time)
- [I] Replay Auto-Record (per-attempt recorder saved to library)
- [I] Replay Playback (F6; injects inputs, marks attempt assisted)
- [ ] Practice start positions UI
- [ ] Checkpoint management UI
- [ ] Section loop / practice music / speed control runtime
- [ ] Hitbox detail modes (player-only, hazardous, solid, portal, rotate)
- [ ] Real-time input/CPS graph and click sounds
- [ ] Showcase renderer and FFmpeg/hardware encoding pipeline

## Replay, Macro Studio & Frame Correction

- [T] Binary replay codec (`PULSRP10`), FNV-1a checksum, strict validation
- [T] Recorder with hold-state validation and event caps
- [T] Playback engine with seek/restart scheduling
- [T] Replay library: non-overwrite saves, search, crash journal recovery
- [T] MacroEditor: select, insert, delete, shift, swap/mirror players, undo/redo
- [T] CorrectionEngine: Analysis, Replay Correction, Practice Demo, Manual Snap
- [I] Replay auto-record wired into `PulseClient`
- [I] Replay playback wired into `PulseClient` + `handleButton` hook
- [ ] Macro Studio UI
- [ ] Frame Correction UI
- [ ] Replay browser/import/export UI

## Physics & Frame-Perfect Analyzer

- [T] 240 TPS deterministic simulator: 14 game modes, orbs, pads, portals
- [T] Snapshot/restore, prediction, alternative-input search
- [T] Trajectory utilities, bounded snapshot ring
- [T] FrameAnalyzer timing windows, histogram, balancing
- [ ] Calibration against GD 2.2091
- [ ] Dual-player simulation
- [ ] Physics lab / Frame-Perfect Analyzer UI

## Analytics

- [T] StatsTracker with isolated unassisted/assisted buckets and bounded retention
- [T] Aggregates, completion estimate, practice success, improvement deltas
- [T] Heatmaps, CPS/timing/consistency/activity graph builders
- [T] Rule-based training recommendations
- [T] Deterministic CSV/JSON export and atomic import
- [I] Session stats displayed in HUD and overlay stats view
- [ ] Persistent cross-session statistics UI, graph rendering, recommendation UI
- [ ] Challenge system

## Creator suite

- [T] Procedural generators: line, rect, circle, Bézier, spiral, waveform, gradient, seeded decoration, mirror/repeat
- [T] Image converter (PPM/BMP, median-cut palette, Floyd–Steinberg dithering, merging)
- [T] SVG importer with safe XML scanner, shape/path subset, transforms, caps
- [T] Blueprints (JSON roundtrip, validation, `.tmp`+`.bak` save, load, backup)
- [T] Editor analysis: group conflicts/remap, trigger graph, cycles, backups
- [ ] Runtime UI for creator tools and editor overlay hooks

## Plugins

- [T] Manifest schema, SemVer and version constraints, dependency resolution
- [T] Permissions, lifecycle, diagnostics, state persistence, module bridge
- [T] Built-in example plugins
- [ ] Runtime plugin browsing/enable UI
- [ ] Third-party native extension loading (declarative-only by design today)

## UI / Customization

- [I] Native Cocos2d overlay: HUD, toast, paged module panel
- [I] Category cycling, search, pagination, module toggles
- [I] Per-module settings editor (bool/number/string/select)
- [I] Session statistics view, theme accent cycling
- [I] Pause menu PULSE button
- [ ] Keybind editor UI and rebind capture
- [ ] Profile editor and per-level bind UI
- [ ] Full theme file parsing and custom themes UI
- [ ] Accessibility: scale, contrast, localization
- [ ] Panel layout polish beyond paged list

## Build & Delivery

- [T] `pulse_core` CMake build + 97 unit tests (local MinGW g++ 16.2 / Ninja)
- [I] Geode mod CMake target
- [I] Windows Geode build workflow (`build.yml`) authored
- [I] Linux core test workflow (`test.yml`) authored
- [ ] CI green, `.geode` artifact downloaded and inspected
- [ ] In-game verification
