# PULSE Client — Known Bugs and Limitations

Nothing is hidden here. Items are ordered by severity. `[ ]` open, `[~]`
mitigated, `[x]` fixed/closed with evidence.

## Resolved (Milestone 1)

- [x] **CI workflows on GitHub.** Token refreshed with `workflow` scope; both
  workflows pushed and running (run 53065500381 Linux tests green).
- [x] **Runtime layer compiles against Geode 6.2.0 / GD 2.2091 bindings.**
  Four CI iterations fixed namespace, signature, field-name and link issues
  (see `TESTING.md`); run 53067049456 green.
- [x] **Mod loads in Geometry Dash.** `.geode` installed locally; all ten
  hooks enabled; `PULSE Client 0.1.0 initialized`; no errors in Geode log.
- [ ] **Interactive behavior not yet verified.** HUD/panel/toggles/settings,
  No-Clip, and replay playback effects are compiled and loaded but have not
  been confirmed visually or through gameplay. Do this first in Milestone 2.

## Non-blocking / known design limits

- [ ] **Offline physics model is an approximation.** `src/physics` is a 240 TPS
  deterministic model, not a bit-exact GD clone; it has never been calibrated
  against GD 2.2091 trajectories. Frame windows from `FrameAnalyzer` are only
  as accurate as this model.
- [ ] **Dual-player simulation missing.** `PhysicsState` carries dual fields but
  the simulator advances one player.
- [ ] **Plugin API is declarative only.** `PluginManager` validates, resolves
  dependencies and tracks extension descriptors; it never loads or executes
  third-party native code. Documented in `docs/plugins/README.md`.
- [ ] **Replay playback is assisted by design.** Playback injects buttons via
  the `handleButton` hook; the session integrity latch must mark the attempt
  assisted and the completion path must not call GD's official `levelComplete`.
  Only direct replay-level behavior is covered by core tests; the hook path is
  unverified in-game.
- [ ] **Only 17 runtime modules registered.** `ModuleCatalog` registers modules
  with real behavior only. Many core features (Macro Studio, frame correction,
  physics analyzer, analytics UI, editor tools, plugins UI) are engine-only
  and not yet exposed in the overlay.
- [ ] **Keybind settings for non-default actions.** Runtime keyboard listener
  handles module toggle actions; keybind conflict UI and arbitrary chord
  capture are not yet built.
- [ ] **Themes are accent palettes, not full theme files.** `resources/themes`
  JSON files exist and are packaged, but the runtime cycles built-in accent
  colors rather than parsing them.
- [ ] **Replay auto-record scope.** Auto-record saves on exit/death for levels
  with a level string; it does not yet record start state / checkpoints or
  arbitrary practice runs precisely. Level completion is bounded by
  `kMaxReplayEvents` in the recorder.
- [ ] **`handleButton` integer mapping.** `1=Jump, 2=Left, 3=Right` assumed from
  `PlayerButton` enum; needs in-game confirmation.
- [ ] **`m_endXPosition` progress estimate** is used alongside best-percent
  tracking; dual mode and platformer edge cases are unverified.
- [ ] **Editor/SVG/image features have no UI.** Generators, importers,
  blueprints and backups exist only in `pulse_core` and are exercised by unit
  tests.
- [ ] **No save migration beyond config v1.** Replay library format has its own
  version gate; future schema changes must extend `Config::migrate`.
- [ ] **Click pack is a manifest placeholder with zero clicks.** No audio
  playback is wired; GD 2.2 audio may not expose a stable click hook.
- [ ] **Statistics tracking is in-memory per session**; cross-session
  aggregation and export UI are not wired yet.
