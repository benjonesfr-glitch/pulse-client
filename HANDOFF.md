# PULSE Client — Handoff

State as of 2027-01-02 (runtime + overlay UI pass).

## Current repository state

- `main` on `https://github.com/benjonesfr-glitch/pulse-client`; latest UI
  fixes: `c55463f` (clear hidden search/filters), `87a1b5a` (whole row toggles
  on press; settings via right-click), `9acf191` (14 px checkbox with green
  check = on / thin red X = off), `fd4b34d` (one-shot Replay/Macro/Frame
  Correction action rows draw a purple play button + popover hint instead of a
  checkbox that snaps off).
- Local `main`/`origin/main` refs were restored after a server restart left
  `.git/refs/heads/main` empty; commit objects were intact.
- 724 modules registered (37 categories). Core tests 112/112 local.
- Overlay verified at 1600x900 windowed: top category chip bar, multi-column
  dropdown per category, PULSE control dropdown (search, favorites, active,
  profiles, theme, scale, settings, reset layout), right-click module settings
  popover, `ui.v3.menu` persistence across restart, empty search/filter state
  when switching menus. Checkbox restyle (822a044) compiled green in CI run
  `53256979126`, installed locally; visual confirmation of the new check/X
  marks was blocked because the foreground window was switched mid-test.

## Lockup lead (2027-01-02 ~01:25)

- Live `config.json` had `speedhack.speedhack` enabled with
  `multiplier: 0.14`, `preset: "1.00x"` — the game runs at 14% speed in levels,
  which looks like a freeze. Check this first if "locks up" is reported again.
- One-shot action rows now draw the purple play button in build `fd4b34d`
  (artifact installed locally 01:22:50).

## Immediate next steps

1. Verify the new check/X checkbox visuals and row-toggle behavior in-game
   when GD is foreground (TAB opens overlay; left-click anywhere on a row
   toggles; right-click opens settings).
2. Reproduce the reported intermittent "client locks up" (no crash or hang was
   logged; previous session exited cleanly). Capture which module/menu was
   active, whether in a level, whether a popover/toast was open.
3. Walk through `docs/guides/replay-macro-frame-correction.md` in-game:
   Auto Record → die → Replay Playback; then Macro Studio edit actions; then
   Frame Correction with a second reference replay. Report any toast errors.
4. Finish visual acceptance at 1280x720, 1366x768, 1920x1080, 2560x1440.
5. Known non-blocking: Macro Studio/Frame Correction are action-only modules
   with toast feedback; no timeline editor window exists yet. Many catalog
   modules are status/visual placeholders (see worker handoffs).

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
