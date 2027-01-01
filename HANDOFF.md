# PULSE Client — Handoff

State as of 2026-12-31 after Milestone 1 groundwork.

## Current repository state

- `main` on `https://github.com/benjonesfr-glitch/pulse-client` is at
  `1c97d7f` ("v0.1.0 core engines, runtime layer, resources").
- The working tree has uncommitted additions: `AGENTS.md`, `CHANGELOG.md`,
  `PROJECT_STATUS.md`, `src/hooks/GameHooks.cpp` edits (assisted completion
  isolation). `ROADMAP.md`, `BUGS.md`, `FEATURES.md`, `TESTING.md`,
  `HANDOFF.md` are being added in this pass.
- Workflows are staged outside the repo at
  `C:\Users\seth\Downloads\pulse-github-workflows\workflows\{build,test}.yml`
  because the `gh` token lacks `workflow` scope.

## What is done

- Full dependency-free `pulse_core`: core, replay/Macro/Correction, physics,
  analytics, editor, plugins. 97/97 unit tests pass locally.
- Runtime layer authored: `src/app/PulseClient`, `src/ui/PulseOverlay`,
  `src/modules/ModuleCatalog`, `src/hooks/GameHooks.cpp`, `src/main.cpp`.
- `mod.json` targets GD 2.2091, Geode 6.2.0; resources (logo, themes, click
  pack manifest) generated.
- Five worker tasks in `review`: Replay `94aa507e`, Plugins `d6ed79a4`,
  Physics `7b49c843`, Analytics `4b99ea52`, Editor `a6d236b1`.

## Immediate next steps

1. Refresh GitHub auth with `workflow` scope:
   `gh auth refresh -h github.com -s workflow` (browser approval required by
   the account owner). A background attempt was started; check
   `C:\Users\seth\AppData\Local\Temp\opencode\gh-refresh.out` for the
   device code/URL.
2. Copy workflows back:
   `mkdir .github\workflows; copy ..\pulse-github-workflows\workflows\*.yml .github\workflows\`
   then commit + push everything.
3. Watch CI: `gh run watch` / `gh run view --log-failed`. Expect first Geode
   compile errors in `src/app`, `src/hooks`, `src/ui`, `src/modules`; iterate
   until `build.yml` is green.
4. Download artifact (`gh run download`), inspect `.geode` (zip) contents:
   `mod.json`, DLL, `resources/`.
5. Install into local GD 2.2091 + Geode 6.2.0 and run the checklist in
   `TESTING.md`; fix runtime crashes from `geode/logs`.
6. Proceed to Milestone 2 (verified runtime + practice isolation) then
   Milestone 3 (Macro Studio / Frame Correction UI).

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
