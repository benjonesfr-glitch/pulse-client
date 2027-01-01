# Replay Format and Correction Semantics

This document describes the `.pulse` binary replay format, the `ReplayLibrary`
storage layout, the `MacroEditor` command model, and the `CorrectionEngine`
rules implemented in `src/replay/`.

## Scope

Replays and corrections are confined to replay editing and isolated playback.
Corrections never alter a live attempt, a verified run, or a submitted score.
Every event moved by a correction or manual snap is stamped with `origin = 1`
so a corrected replay remains auditable against its source recording, and all
correction entry points leave the input recording untouched.

## Binary layout (`.pulse`)

All multi-byte integers are little-endian.

| Offset | Size | Field |
|---|---|---|
| 0 | 8 | Magic `PULSRP10` |
| 8 | 2 | Format version (`uint16`, currently `1`) |
| 10 | 2 | Reserved flags (`uint16`, must be `0`) |
| 12 | 4 | Header JSON length (`uint32`, max 1 MiB) |
| 16 | headerLen | Header JSON object (UTF-8) |
| 16 + headerLen | 4 | Event count (`uint32`) |
| 20 + headerLen | count × 8 | Event records |
| end - 4 | 4 | FNV-1a 32-bit checksum of every preceding byte |

Each event record is 8 bytes:

| Byte | Field |
|---|---|
| 0..3 | `tick` (`uint32`) |
| 4 | `player` (`uint8`, 1 or 2) |
| 5 | `button` (`uint8`, 0 jump, 1 left, 2 right, 3 down) |
| 6 | `down` (`uint8`, 0 release or 1 press) |
| 7 | `origin` (`uint8`, 0 original or 1 corrected) |

### Header JSON keys

`formatVersion`, `clientVersion`, `gameVersion`, `levelId`, `levelName`,
`creatorName`, `levelFingerprint`, `durationTicks`, `createdAt`, `modifiedAt`,
`notes`, `tags` (array of 1–64 strings, each at most 64 chars),
`flags` (`assisted`, `practice`, `platformer`, `dual`, `manual`),
`startState` (object), `simulationSettings` (object).

### Limits and validation

- Total encoded size: at most 64 MiB.
- Event count: at most 5,000,000.
- Header JSON: at most 1 MiB.
- Event keys `(tick, player, button, down)` must be strictly increasing under
  the canonical order: tick, player, button, release before press. A same-tick
  tap is therefore stored as release then press.
- Every event tick must be `<= durationTicks`.
- Player must be 1 or 2; button must be below 4; origin must be 0 or 1.
- Decode rejects bad magic, unsupported versions, non-zero reserved flags,
  truncated data, trailing bytes, oversized counts, and checksum mismatches.
  Validation runs before any replay is returned; malformed input is never
  partially loaded.

## Library layout

`ReplayLibrary` stores one replay per `<id>.pulse` file inside its directory.
IDs are lower-case `[a-z0-9_-]`, at most 128 characters. `saveNew` and
`importReplay` never overwrite: an existing base name gets `-2`, `-3`, ...
appended. `overwrite` only replaces an existing entry and writes through a
`.tmp` file. Journal files are `*.journal` and start with the 8-byte magic
`PULSEJRN` followed by a regular encoded replay; `recoverJournals` imports each
journal as a new entry and removes the journal on success.

## MacroEditor commands

Editable state is a copy of the original recording (`original()` is never
modified). Every mutating command commits a snapshot to a 256-entry undo
stack and clears the redo stack; undo/redo restore snapshots. Events are
re-sorted into canonical order after each command and exact duplicate keys are
collapsed. Structural commands clear the selection except `duplicateSelected`
and selection moves, which keep the affected events selected.

- `addEvent`, `removeEvent`, `removeSelected`
- `moveSelected` / `shiftSelected`, `moveEvent`: group shifts preserve relative
  spacing and clamp so the earliest selected tick stays `>= 0`.
- `resizeHold`, `resizeSelectedHolds`: move the paired release to
  `press.tick + duration` (minimum 1 tick); an unpaired press gets a new
  release at that tick.
- `copySelected`, `cutSelected`, `pasteAt(tick)`: paste preserves relative
  spacing and places the earliest clipboard event on `tick`.
- `duplicateSelected(offset)`: offset must be non-zero; copies become selected.
- `insertTicks(at, count)`, `removeTicks(at, count)`, `trim(start, end)`
- `split(tick)`: non-mutating, returns `{left, right}` with `right` rebased to 0.
- `merge(other, offset)`: appends shifted events; duration is extended.
- `swapPlayers`: exchanges P1/P2 labels. `mirrorPlayers`: reflects ticks across
  `durationTicks - tick` (player labels kept).
- `reverseSelectedOrder`: reverses the selected events over their original tick
  slots, preserving the spacing between those slots.
- `snapSelectedToReference(refs, tolerance)`: snaps selected presses to the
  nearest reference tick within tolerance (ties pick the earlier tick); paired
  releases follow with the same hold duration; moved events get `origin = 1`.

## CorrectionEngine

Modes: `Analysis`, `ReplayCorrection`, `PracticeDemonstration`, `ManualSnap`.

Settings (clamped by `normalizeSettings`): press and release tolerances `1–30`
ticks, `correctionPercent` `0–100`, optional section `[start, end]`,
`playerScope` (`Both`, `P1`, `P2`), `preserveHoldDuration`, `preserveSpacing`,
`correctPresses`, `correctReleases`.

### TimingComparison

`recordedTick`, `referenceTick`, `deltaTicks = recorded - reference`,
`late = delta > 0`, `early = delta < 0`, `correctedTick = referenceTick` when
matched (otherwise `recordedTick`), `label` (`"on time"`, `"late +N"`,
`"early -N"`, `"out of tolerance"`), `matched`. When unmatched but reference
ticks exist, `referenceTick` carries the nearest reference for context and
`deltaTicks` is measured against it.

Worked example: reference tick `500`, recorded `503`, tolerance `5` →
`correctedTick = 500`, `deltaTicks = +3`, `late = true`, `matched = true`,
label `"late +3"`.

Matching is nearest reference tick within tolerance; ties always resolve to the
earlier reference tick.

### generateCorrected

- Returns a copy; the input is never mutated.
- `Analysis` and `ManualSnap` return an unchanged copy.
- Only presses are matched against reference press ticks. Releases are matched
  against `ReferenceTiming::releaseTicks` when `correctReleases` is on,
  `preserveHoldDuration` is off, and release ticks are supplied.
- `preserveHoldDuration` (default on): a corrected press moves its paired
  release by the same delta, keeping the original hold length.
- `correctionPercent`: deterministic gate over matched events in timeline
  order. Exactly `floor(matched * percent / 100)` matches are corrected
  (e.g. 2 of 4 at 50%, 1 of 3 at 50%).
- `preserveSpacing` (default on): a correction that would cross a same-channel
  neighbour, or collide with an existing event key, is rejected and the group
  keeps its recorded ticks. With it off, corrections may cross neighbours and
  the event list is re-sorted canonically.
- Unmatched events are always preserved unchanged. Moved events get `origin = 1`.

### snapSelected

Takes explicit `selectedIndices` (indices into `recorded.events`), a reference
tick list and a tolerance (`1–30`). Selected presses snap to the nearest
reference tick within tolerance (ties pick the earlier tick); paired releases
follow to preserve hold length. Events already on a matched reference tick
count as snapped but stay unchanged. Returns `std::nullopt` when nothing
matched or changed. Collision/crossing groups are skipped. Moved events get
`origin = 1`.
