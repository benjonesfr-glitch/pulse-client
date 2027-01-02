# Replay, Macro Studio and Frame Correction — How To Use

This guide covers the three replay tools in PULSE Client as they exist in the
runtime (`src/runtime/ReplayRuntime.cpp`). All three operate on recorded input
timelines stored in the replay library:

```
%LOCALAPPDATA%\GeometryDash\geode\mods\pulse.client\pulse\replays\
```

Every tool reports its result as a toast in the bottom-right corner of the
screen (requires `General → Notifications`). Most modules in the Macro Studio
and Frame Correction categories are **one-shot actions**: their row shows a
purple play button instead of a checkbox. Clicking the row runs the action
once; the runtime immediately resets it, and the toast reports the result.
Modules that stay checked (green check / red X) are stateful recorders,
players and settings (`Record`, `Auto Record`, `Replay Playback`, etc.).

---

## 1. Record an attempt (required first step)

1. Open the overlay (TAB) → **Replay**.
2. Enable **Auto Record** (keeps recording every attempt and saves each one
   automatically when you die, complete, or leave) *or* enable **Record**
   (manual; stops and saves when you toggle it off, die in Attempt mode, or
   complete the level).
3. Enter a level and play. Inputs are captured from the game's button handler
   at 240 ticks per second.
4. Die, finish, or exit the level. A replay is written to the library and
   becomes the working replay for that level.
   - Record mode `Attempt` (default) records one attempt per life.
   - Record mode `Session` records across retries in one continuous timeline.
   - Record mode `Manual` keeps recording until you toggle **Record** off.
   - Turn **Auto Record** off when you are done; it keeps saving a replay for
     every death.

## 2. Play a replay back (the "macro" playback)

1. Make sure a replay for the current level exists (step 1) or load one with
   **Replay → Load Recording**.
2. Enter the level (or stay in it in an attempt).
3. Enable **Replay → Replay Playback**.
   - If enabled while no attempt is active, it arms itself and starts on the
     next attempt.
   - Inputs are injected at 240 Hz. Manual input is blocked by default
     (`Replay Playback → Block Manual Input`).
   - The attempt is latched as Purple-assisted (integrity latch); official
     progress is not counted.
4. Playback stops and the module unchecks itself when the replay ends, or
   toggle it off to stop early.
   - **Pause**, **Resume**, **Stop**, **Restart Playback** and **Frame Step**
     (Replay category, one-shot actions) control an active playback.
   - **Replay Loop** keeps restarting the playback; **Section Loop** replays
     the configured section range.

If **Replay Playback** turns itself off right after you enable it, the toast
says why — usually `Playback: no replay available for this level`. Record an
attempt on that level first.

---

## 3. Macro Studio (edit the working replay)

Macro Studio edits the working replay for the current level (the last
recorded replay, or the one selected with **Load Recording**). The playhead is
the current attempt clock while in a level, or the playback clock while a
playback is active.

1. Record an attempt or load a replay (steps 1–2). The timeline must contain
   inputs for most edits to do anything.
2. Enter the level (or start a paused playback) so the playhead is where you
   want to edit.
3. Enable the action you want. It fires once and unchecks itself; the toast
   reports what changed.

Editing actions:

| Action | Effect |
| --- | --- |
| Insert Click | Adds a press + release at the playhead (default hold, player and button are settings). |
| Delete Click | Removes the event(s) nearest the playhead. |
| Move Click | Moves the nearest event(s) to the playhead (grid snap optional). |
| Adjust Hold / Adjust Release | Lengthens or shortens the nearest hold by the configured tick step. |
| Exact Timestamp | Snaps the nearest event to the exact tick in its settings. |
| Insert Ticks / Remove Ticks | Inserts or removes time at the playhead, shifting later inputs. |
| Shift Inputs | Shifts all (or selected) inputs by the configured tick offset. |
| Copy / Cut / Paste / Duplicate | Clip operations on the selection at the playhead. |
| Undo / Redo | Steps through edit history. |
| Merge / Split / Trim | Combines replays, splits at the playhead, or trims the active range. |
| Swap Players | Swaps player 1 and player 2 inputs. |
| Input Snapping | Snaps inputs to the configured tick grid. |
| Validation | Runs the timeline validator and reports problems. |
| Section Simulation | Simulates the active section offline and reports the result. |
| Original Comparison | Reports differences between the edited replay and the source recording. |

4. **Replay → Save Recording** writes the working replay to the library as a
   new replay. Until you save, the edit lives only in the working copy.
5. Enable **Replay Playback** inside the level to test the edited timeline.

Visual modules in this category (rulers, tracks, minimap, markers, timeline
zoom/scroll, waveform, bookmarks, comments, version snapshots) are
presenter/status modules only: they do not draw a timeline window yet.

---

## 4. Frame Correction

Frame correction nudges recorded inputs toward a **reference replay** for the
same level. It needs two things:

1. **A working replay** — the replay being corrected (last recorded/loaded for
   this level). See step 1.
2. **A reference replay** — a *different* replay for the same level already in
   the library. The runtime picks the most recently modified other replay for
   the level automatically (`findReferenceReplay`). There is no reference
   picker yet, so the practical rule is: record the reference replay last (or
   re-save it) before running correction.

Steps:

1. Record the attempt you want to correct (working replay).
2. Record/keep a second replay for the same level — your reference timing
   (for example an older successful run or a run with the timing you want to
   match). Make sure the reference is the most recently modified *other*
   replay for that level.
3. Open/enter that level so the runtime knows the level id/name.
4. Set **Frame Correction → Frame Correction** settings:
   - `Mode`: `Replay Correction` (default; produces a corrected replay),
     `Analysis` (reports matches/early/late without changing anything),
     `Practice Demonstration` (produces a corrected copy labelled practice
     demo), or `Manual Snap` (analysis only; use Replay Input Snapping).
   - `Early Tolerance` / `Late Tolerance`: 1–30 ticks (default 5). How far an
     input may be from the reference and still be matched/corrected.
   - `Correction Strength` / `Correction Tolerance` etc. control how many of
     the eligible inputs are moved.
5. Click **Frame Correction** (its row has a purple play button; the frame
   correction settings inside it stay persistent). The toast reports e.g.
   `Frame Correction: moved 12 event(s), 30 matched`. The corrected timeline
   replaces the working copy and is marked corrected/assisted.
6. Enable **Replay Playback** in the level to test the corrected replay.
   **Replay → Save Recording** stores it as a new replay.

Related one-shot actions:

- **Reference Matching** — reports how many inputs match the reference without
  changing anything.
- **Automatic Replay Alignment** — computes the most common tick offset between
  the working replay and the reference and shifts the whole working replay by
  that offset.
- **Manual Alignment** — shifts the selection (or whole replay) by the exact
  tick offset in its settings.
- **Early Input Correction** / **Late Input Correction** — correct only inputs
  that are early / late relative to the reference, within the tolerance.
- **Replay Input Snapping** — snaps selected/nearby inputs to the reference
  ticks.
- **Corrected Replay Comparison** — reports how many corrected events differ
  from the original.

### Common "it did nothing" messages

| Toast | Meaning / fix |
| --- | --- |
| `Macro Studio: no replay loaded` | No replay recorded or loaded yet. Record an attempt first. |
| `Frame Correction: no reference replay found for this level` | Only one replay exists for this level. Record a second (reference) replay for the same level. |
| `Frame Correction: nothing moved (N matched)` | Inputs already match the reference within tolerance, or correction strength/tolerance excluded them. Widen the tolerances or raise strength. |
| `Playback: no replay available for this level` | No saved replay for this level; playback module unchecks itself. Record first. |
| `Auto Alignment: no offset within +/- N ticks` | Working and reference timings are further apart than the search window; raise `Search Window` or use Manual Alignment. |

### Notes

- All corrected or played-back attempts are latched as assisted; they never
  count as legitimate progress.
- Offline simulation/validation uses the approximate 240 TPS physics model, not
  a bit-exact Geometry Dash clone.
- The runtime does not render a timeline editor window yet — every action is
  driven from the overlay and reports through toasts.
