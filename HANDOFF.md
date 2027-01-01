# PULSE Client — Handoff

State as of 2026-12-31 after Milestone 1 groundwork.

## Current repository state

- `main` on `https://github.com/benjonesfr-glitch/pulse-client` includes
  green CI commit `14418c3` ("fix: avoid non-exported
  CCTextInputNode::closeActiveInput on 2.2091") plus this docs update.
- `gh` token now has `workflow` scope; workflows live in `.github/workflows/`.
- Latest green runs: Build Geode Mod `53067049456`; Core Tests green on every
  push since `53065500381`.

## What is done

- Full dependency-free `pulse_core`: core, replay/Macro/Correction, physics,
  analytics, editor, plugins. 97/97 unit tests pass locally and on Linux CI.
- Runtime layer compiles and loads in GD 2.2091 + Geode 6.2.0: all ten hooks
  enabled, 15 modules registered, save dir scaffold created, no log errors.
- `.geode` artifact downloaded and inspected: `mod.json`, `pulse.client.dll`,
  `resources/pulse.client/*`, `changelog.md`.
- Five worker tasks in `review`: Replay `94aa507e`, Plugins `d6ed79a4`,
  Physics `7b49c843`, Analytics `4b99ea52`, Editor `a6d236b1`.

## Immediate next steps

1. Interactive runtime pass in GD: main menu → does overlay appear? TAB →
   does panel build without crashing? Toggle modules, open settings, check
   pause menu PULSE button, run a level with No-Clip, record/playback replay.
   `geode.log` is the only diagnostics channel right now; add a debug log line
   in `PulseOverlay` if panel behavior is unclear.
2. Fix anything that pass exposes; log evidence in `TESTING.md`.
3. Milestone 2: practice isolation hardening + verified runtime behavior.
4. Milestone 3: Macro Studio / Frame Correction UI.

## Gotchas learned from CI

- GD classes `CCTextInputNode`, `CCMenuItemSpriteExtra`, `TextInputDelegate`
  are in the **global** namespace, not `cocos2d`.
- `CCTextInputNode::closeActiveInput` is declared in bindings but not
  exported by `GeodeBindings.lib` (2.2091). Use virtual
  `onClickTrackNode(false)` + `setDelegate(nullptr)` instead.
- `CCDrawNode::drawCircle(pos, radius, fill, borderWidth, borderColor, segs)`
  — fill color comes before border width.
- Geode's `setup_geode_mod` requires plain `target_link_libraries(PULSE pulse_core)`.
- `ActiveAttempt` uses `highest`, not `highestClassification`.
- Local GD launch needs Steam running; the earlier log `20.12.56` shows an
  instant exit with Steam closed.

## Known integration risks

- `PulseClient`/`PulseOverlay`/`GameHooks` never compiled → Geode API/signature
  mismatches likely; generated 2.2091 bindings live in
  `C:\Users\seth\AppData\Local\Temp\opencode\geode-codegen-out\Geode`.
- `$modify` on `GJBaseGameLayer::handleButton` is non-virtual; relies on
  Geode address binding — verify it actually hooks in-game.
- `CCMenuItemSpriteExtra`/`CCTextInputNode`/touch-delegate usage needs a real
  compile pass.
- Overlay singleton re-parenting across scenes must tolerate scene transitions
  and pause-layer doubling.
- `mod.json` `resources.files` must match actual packaged files.
