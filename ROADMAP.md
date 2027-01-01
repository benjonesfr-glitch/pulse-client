# PULSE Client — Roadmap

Version phases from v0.1.0 to v2.0.0. Statuses use the legend in `AGENTS.md`.
Only verified evidence moves a feature to `[T]`/`[V]`; a `[C]` claim requires an
observed compiler exit code in CI or locally.

| Phase | Version | Theme | Status |
|---|---|---|---|
| 1 | v0.1.0 | Foundation, core engines, runtime skeleton, first `.geode` | `[~]` core `[T]`, CI `[C]`, artifact `[B]`-free, load `[V]`, interactive pass pending |
| 2 | v0.2.0 | Verified runtime, practice isolation, replay record/playback in-game | `[ ]` |
| 3 | v0.3.0 | Macro Studio UI and Frame Correction UI | `[ ]` |
| 4 | v0.4.0 | Advanced practice: start positions, checkpoints, section loop, speed control | `[ ]` |
| 5 | v0.5.0 | Hitbox/start-pos overlays, labels, HUD customization, statistics view | `[ ]` |
| 6 | v0.6.0 | Input/CPS graph, click sounds, performance overlay | `[ ]` |
| 7 | v0.7.0 | Frame-Perfect Analyzer UI and physics lab | `[ ]` |
| 8 | v0.8.0 | Creator suite runtime: generators, image/SVG import, blueprints | `[ ]` |
| 9 | v0.9.0 | Editor analysis, backups, group/trigger tools runtime | `[ ]` |
| 10 | v1.0.0 | Stable release: polish, full keybind/profile/theme UI | `[ ]` |
| 11 | v1.1.0 | Analytics platform: heatmaps, graphs, exports, recommendations UI | `[ ]` |
| 12 | v1.2.0 | Practice challenges (section-based) | `[ ]` |
| 13 | v1.3.0 | Showcase renderer pipeline (optional FFmpeg) | `[ ]` |
| 14 | v1.4.0 | Hardware encoding (NVENC/AMF/QSV/Media Foundation where present) | `[ ]` |
| 15 | v1.5.0 | Theme engine, accessibility, localization | `[ ]` |
| 16 | v1.6.0 | Plugin API runtime bridge | `[ ]` |
| 17 | v1.7.0 | Profile system UI and per-level profiles | `[ ]` |
| 18 | v1.8.0 | Performance pass and high-refresh support | `[ ]` |
| 19 | v1.9.0 | Release candidate hardening, full regression, docs | `[ ]` |
| 20 | v2.0.0 | Final verified installable release | `[ ]` |

## Milestone 1 checklist

- [x] Environment inspection (GD 2.2091, Geode 6.2.0 local; SDK 6.1.0 checkout; generated bindings)
- [x] Persistent project docs authored (`AGENTS.md`, `ARCHITECTURE.md`, `PROJECT_STATUS.md`, `ROADMAP.md`, `BUGS.md`, `FEATURES.md`, `TESTING.md`, `CHANGELOG.md`, `HANDOFF.md`)
- [x] Pure C++23 `pulse_core` with 97 passing unit tests locally
- [x] Geode runtime layer authored (`PulseClient`, `PulseOverlay`, `GameHooks`, `ModuleCatalog`)
- [x] Resources authored (logo, themes, default click pack)
- [x] GitHub Actions workflows authored (`build.yml`, `test.yml`)
- [x] Workflows pushed to GitHub and Linux core tests green (run 53065500381)
- [x] First green Geode CI build and downloaded `.geode` artifact (run 53067049456)
- [x] First in-game load verified in GD 2.2091 + Geode 6.2.0 (hooks enabled, initialized, no errors)
- [ ] Interactive in-game verification (HUD/panel/toggles/playback/No-Clip)
