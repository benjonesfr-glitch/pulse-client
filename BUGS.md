# PULSE Client — Known Bugs and Limitations

Nothing is hidden here. Items are ordered by severity. `[ ]` open, `[~]`
mitigated, `[x]` fixed/closed with evidence.

## Resolved (UI redesign, 2027-01)

- [x] **Startup crash `0xc0000374`.** Font resource paths used the wrong Geode
  prefix; fixed to `pulse.client/pulse_regular.fnt` / `pulse.client/pulse_medium.fnt`.
- [x] **Clipped/broken glyphs.** `tools/gen_font.py` used wrong baseline
  (`ascent + y0` with `ls` anchor); fixed to `(-x0, -y0)`, atlases regenerated.
- [x] **Masonry column wall unreadable/clipped.** Replaced with top category
  bar + one multi-column dropdown per category + PULSE control dropdown;
  columns widened so Gameplay/Practice labels fit untruncated.
- [x] **Translucent hover fills rendered opaque.** Hover is now a 1.4 px accent
  outline so checkboxes remain visible under the mouse.
- [x] **Row toggle finicky / arrow zone swallowed clicks.** Any left-press on a
  module row toggles it; settings open on right-click. Checkbox enlarged to
  14 px with green check (on) and thin red X (off).
- [x] **"Can't turn Frame Correction on" / macro rows snap back off.** Those
  rows are one-shot actions (`pollActions` fires on rising edge then disables
  them). They now draw a purple play button instead of a checkbox and the
  module popover labels them one-shot actions. See
  `docs/guides/replay-macro-frame-correction.md`.
- [x] **Hidden search/filters persisted across menu switches.** Opening a
  category, ESC, outside-click and closing the panel now clear the search
  query and favorites/active filters.
- [x] **Double config write per toggle.** Removed redundant save from
  `PulseOverlay::toggleModule`; ModuleManager change callback persists config.

## Open (UI redesign, 2027-01)

- [ ] **Reported intermittent lockups.** No crash/hang was logged in the Geode
  log; interactively observed only as clean shutdowns. Getting-started
  suspicion: `speedhack.speedhack` is enabled in the live config at 0.14x
  (`multiplier: 0.14`, `preset: "1.00x"`), which slows the whole level to 14%
  and feels like a freeze. Check whether disabling/resetting Speedhack removes
  the symptom. Otherwise needs a reproduction (which module/menu was active,
  whether in a level, whether a toast or popover was open).
- [ ] **Macro Studio and Frame Correction have no timeline UI.** Actions are
  one-shot overlay modules reporting via toasts; they need a recorded replay
  (and a second reference replay for Frame Correction). See
  `docs/guides/replay-macro-frame-correction.md`.
- [ ] **Visual acceptance across resolutions not complete.** Verified at
  1600x900 windowed; 1280x720, 1366x768, 1920x1080, 2560x1440 still pending.
- [ ] **Toast opacity.** Toasts draw through CCDrawNode; verify alpha behaviour
  (`setOpacity`) for translucent toast backgrounds.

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
