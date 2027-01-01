# PULSE Architecture

## Layers

| Layer | Path | Depends on | Notes |
|---|---|---|---|
| Pure engine | `src/core`, `src/replay`, `src/physics`, `src/analytics`, `src/editor`, `src/plugins` | C++23 standard library only | Compiled as `pulse_core`; unit-tested locally and in CI without Geode. |
| Geode runtime | `src/app`, `src/hooks`, `src/ui`, `src/modules`, `src/main.cpp` | `pulse_core`, Geode SDK 6.2.1, GD 2.2091 bindings | Hooks, overlays, Cocos2d UI, persistence paths, runtime module definitions. |

`pulse_core` has no dependency on Geode, Cocos2d, Geometry Dash or any third-party library. This keeps configuration, replay editing, physics models, analytics and creator tools deterministic and testable in isolation. The Geode layer is deliberately thin: it translates game state into core events and renders core state.

## Core contracts

### `core/Types.hpp`
- Client identity (`kClientName`, `kClientVersion`), schema and replay format versions.
- `kSimulationTickHz = 240.0` (GD 2.2+ physics step). Ticks, rendered frames and milliseconds are distinct units.
- `Category` (29 categories), `Classification` (`Green`, `Yellow`, `Orange`, `Purple`), `GameMode` (all 8 gameplay modes plus platformer variants).
- `OperationResult` is the common `{ ok, message }` return type for fallible operations.

### `core/Json.hpp`, `core/Config.hpp`
- `pulse::json::Value`: dependency-free JSON with deterministic output, depth limit 64 and 64 MiB input cap.
- `ConfigStore`: versioned document (`schemaVersion`), dotted-path get/set, v0→v1 migration, corrupt-file quarantine to `*.corrupt-<ms>`, default restoration, best-effort atomic saves through `.tmp` + `.bak`.

### `core/Modules.hpp`
- `ModuleDef` is the immutable definition: id, name, description, category, classification, default state, settings schema, default keybind, compatibility warning, tags.
- `SettingDef` types: `Bool`, `Int`, `Float`, `Choice`, `Keybind`.
- `ModuleManager` is the single source of truth for module state, setting values, favorites, recents and fuzzy search. Hooks query it; modules never hold duplicate enabled flags.

### `core/Keybinds.hpp`, `core/Profiles.hpp`, `core/Session.hpp`
- `KeybindManager`: key chords (`Ctrl+Shift+K`, mouse buttons named `MOUSE3`, etc.), multiple bindings, conflict detection, JSON import/export.
- `ProfileManager`: 9 built-in profiles plus custom snapshot profiles, per-level profile binding, JSON import/export.
- `SessionIntegrity`: latches assistance per attempt. A non-green module active at attempt start or used mid-attempt permanently marks that attempt assisted, even if the module is later disabled. `progressAllowed()` gates official progress.

### Replay (`replay/`)
- `Replay`, `ReplayEvent`, `ReplayCodec`: versioned binary format with magic, header, event table and checksum. Strict validation and size limits; malformed input is rejected, never partially loaded.
- `ReplayRecorder`, `ReplayPlayback`, `ReplayLibrary`.
- `MacroEditor`: timeline editing commands with a bounded undo/redo stack.
- `CorrectionEngine`: Analysis, ReplayCorrection, PracticeDemonstration and ManualSnap modes, separate press/release tolerances (1–30 ticks), original recording preservation.

### Physics (`physics/`)
- `PhysicsSimulator`: tick-based deterministic offline approximation for all gamemodes. Clearly labelled approximate; not a verified engine reimplementation.
- `SnapshotRing`, `Trajectory`, `FrameAnalyzer`: bounded snapshots, polylines, sampled timing windows with sample counts and confidence (never claimed as exhaustive proof).

### Analytics (`analytics/`)
- `StatsTracker`, `Heatmap`, `GraphSeries`, `RecommendationEngine`: separate unassisted/assisted buckets, CSV/JSON export, transparent rule-based training recommendations.

### Editor (`editor/`)
- `StructureGenerator`, `CreatorImageConverter`, `SvgImporter`, `BlueprintStore`: procedural geometry, deterministic image quantization, basic SVG shape import, JSON blueprints.
- `EditorAnalysis`: group references, unused groups, safe remap suggestions, trigger dependency graph, backup manager.

### Plugins (`plugins/`)
- `PluginManager`: manifest validation, semantic version compatibility, dependency declarations, permissions, extension registry. Native Geode mods are not sandboxed and downloaded third-party code is never executed automatically.

## Runtime layer

- `src/app/PulseClient.*`: singleton wiring managers, config persistence, level/attempt lifecycle, overlay state.
- `src/hooks/`: exactly one `$modify` per GD class (`MenuLayer`, `PauseLayer`, `PlayLayer`, `GJBaseGameLayer`, `PlayerObject`, `LevelEditorLayer`, `EditorUI`) dispatching to `PulseClient`.
- `src/ui/`: Cocos2d-only interface. `PulseMenuLayer` (TAB), `HudLayer` (labels), `ToastLayer` (notifications), `MacroStudioLayer`.
- `src/modules/ModuleCatalog.cpp`: all module definitions, settings schemas and classifications registered at load.

## Persistence layout

`Mod::get()->getSaveDir()/pulse/`
- `config.json` — main configuration (schema v1)
- `profiles.json` — custom profiles and per-level assignments
- `replays/` — `.pulse` recordings, `*.journal` recovery files
- `backups/` — configuration and editor snapshots
- `exports/` — CSV/JSON exports, rendered video output
- `themes/`, `clickpacks/`, `blueprints/`, `plugins/` — user content

## Key decisions

1. **Single hook per class, single state owner.** Modules are data; `PulseClient` and hooks own behavior.
2. **Isolation over concealment.** Assisted runs are visibly marked and never submit legitimate progress. No anti-cheat bypass, concealment, spoofing or server manipulation exists in the codebase.
3. **No silent overwrite.** Replay saves generate new IDs or explicit branches; editor bulk operations create backups first.
4. **Honest verification status.** `FEATURES.md` distinguishes implemented, compiled, tested and runtime-verified. Geode-layer code requires in-game verification that CI cannot provide.
5. **No invented APIs.** Binding signatures are taken from Geode SDK 6.2.1 + generated GD 2.2091 bindings; unsupported hooks are documented and replaced with the nearest supported mechanism.
