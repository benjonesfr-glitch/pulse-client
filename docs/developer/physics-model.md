# Physics Model and Frame Analyzer

## Status: offline approximation

`src/physics/Physics.hpp/.cpp` is a deterministic, hand-tuned offline
approximation of Geometry Dash movement. None of the constants were measured
from or verified against the GD 2.2091 engine. It exists so PULSE can simulate
macro alternatives, draw trajectory previews, and analyze timing windows
without the real game running.

Units: game pixels at scale 1, x grows right, y grows up. The player position
is its centre; a full-size player is 30x30. Simulation runs at 240 ticks per
second (`kSimulationTickHz`, `kSimTickSeconds = 1/240`). A full-size player box
is `playerSize * sizeMultiplier` on a side; mini scales by `kSimMiniScale = 0.6`.

## Configuration and validation

`PhysicsConfig` carries the mode, speed multiplier, size/mini scale, gravity
direction (`+1` down, `-1` up), and every tuning constant. `valid()` rejects
non-finite or out-of-range values (mode range, speed in `[0.01, 10]`, size in
`[0.01, 4]`, gravity direction `+-1`, non-negative gravity/jump values,
non-negative robot hold ticks `<= 240`, finite `endX`).

`SimulationWorld` holds `solids`, `hazards`, completion line `endX` (`<= 0`
disables completion), plus optional `orbs`, `pads`, and `portals`. `valid()`
checks every entry up front so a malformed world is refused at `reset`.

`PhysicsSimulator::reset(initial, config, world)` validates everything, then
installs the state. Config is authoritative for `mode`, `speedMultiplier`,
`sizeMultiplier`/`mini`, and `gravityDir`; transient flags and interaction
counters are cleared; `x`, `y`, `vx`, `vy`, `rotation`, `tick`, and dual carrier
fields come from `initial`. On failure the simulator is left unchanged.
`step(input)` advances one tick and returns a copy of the new state.
`run()` returns one `TrajectorySample` per executed tick; runs are clamped to
`kSimMaxRunTicks` (240 * 120). `predict()` and `predictAlternatives()` run on
copies and never mutate the simulator.

`PhysicsState` is default-comparable (`operator== = default`). Dual-player
fields (`dual`, `dualX`, `dualY`, `dualGravityDir`, ...) are carrier fields
only; dual simulation itself is not implemented.

## Mode behavior

All modes move forward at `baseSpeed * speedMultiplier` (platformers multiply
by `platformerSpeedScale`, default 0.85).

| Mode | Vertical behavior |
|---|---|
| Cube | Hold to auto-jump whenever grounded; gravity, terminal fall speed, 90-degree rotation snap on landing. |
| Ship | Hold thrusts against gravity, release falls; clamped vertical speed, rotation follows velocity. Momentum carries after release. |
| Ball | Press edge flips gravity and zeroes `vy`; gravity then pulls toward the new floor/ceiling. |
| UFO | Press edge flaps (fixed upward impulse); gravity pulls back down. |
| Wave | Ignores gravity: hold climbs, release dives at `|vy/vx| = waveSlope`; touching any solid is a collision death. |
| Robot | Variable jump: jump starts on hold while grounded; holding boosts upward for up to `robotMaxHoldTicks` (24) with gravity skipped during the boost, capped at `robotMaxJumpVelocity`. |
| Spider | Press edge flips gravity and snaps to the nearest surface in the new gravity direction via raycast within `spiderTeleportRange` (480). Without a surface it still flips gravity. |
| Swing | Classic: gravity direction follows input (`-1` while held, `+1` released). |
| Platformer Cube | Press-edge jump only (no auto-jump on hold), rotation locked at 0. |
| Platformer Ship | Slower platformer speed, shipped thrust/gravity scaled by `platformerVerticalScale` (0.9). |
| Platformer UFO | Press edge flaps, and holding auto-flaps every `kSimUfoAutoFlapTicks` (8) ticks. |
| Platformer Robot | Press-edge jump plus hold boost (same boost cap as Robot). |
| Platformer Spider | Press edge snaps to the nearest surface along current gravity, without flipping gravity. |
| Platformer Swing | Press edge toggles gravity; releasing does not undo it. |

### Collisions and objects

- Solids are resolved per axis after movement (x then y). Landing is grounded
  only against the current gravity direction; gravity-driven modes resting on
  a surface re-collide each tick to stay pinned.
- Hazards are boxes (spikes/generic) or circles (`radius > 0`, saws) tested via
  closest-point distance against the player box. Contact kills (`DeathCause::Hazard`).
- Wave solid contact sets `DeathCause::Collision`.
- `endX > 0` and `x >= endX` marks the run completed. Dead/completed states
  freeze motion while `tick` keeps incrementing.
- Orbs (Yellow, Pink, Red, Black, Blue, Green) trigger on hold while
  overlapping and re-arm after release. Pads (Yellow, Pink, Red, Blue) trigger
  on overlap once per contact. Portals (Mode, Gravity, Speed, Mini) fire once
  per entry; the latch has 32 units of hysteresis so the mini portal's shrink
  does not immediately re-trigger it.

## Snapshot ring

`PhysicsSnapshotRing(capacity = 720, memoryLimitBytes = 16 MiB)` computes
effective capacity as `min(capacity, memoryLimitBytes / sizeof(PhysicsState))`.
Zero effective capacity refuses pushes. Pushing keeps at most `capacity` states;
pushing after `stepBack()` drops the redo tail. `latest()`/`restoreLatest()`
address the newest pushed state; `stepBack()`/`stepForward()` move the cursor
and return the state at the new cursor; `at(0)` is the oldest retained state.

## Trajectory and graph utilities

- `toPolyline` / `trajectoryCurve` include the initial sample and produce one
  polyline point per sample. Invalid config returns an empty curve.
- `jumpHoldReleaseCurves` returns three curves (tap release, hold 36 ticks then
  release, hold throughout).
- `wavePathCurve` forces Wave mode and alternates hold/release every
  `segmentTicks`. `shipMomentumCurve` forces Ship mode with hold/release
  blocks. `orbPathCurve` holds input from `holdStartTick` onward.
- `VelocityGraph` samples X, Y, speed; `PositionGraph` samples X, Y, and
  cumulative path distance. `stride < 1` is treated as 1. `maxPoints == 0`
  returns an empty series; `maxPoints == 1` returns the first sample; otherwise
  the final sample is included when the cap allows. `sampleAll` returns the
  three labeled series.

## Frame analyzer

`FrameAnalyzer::analyzeWindow(centerTick, maxRadiusTicks, evaluator, conditions,
sampleCap)` evaluates the centre first, then expands outward one tick at a time,
testing the left then right neighbour. Each side stops at its first failure.
A positive `sampleCap` is a hard ceiling on evaluator calls; `0` means no
explicit cap (still bounded by the radius, clamped to
`kAnalyzerMaxScanRadiusTicks = 1'000'000`). Invalid arguments (empty evaluator,
negative radius) return `invalidResult` with `windowTicks = 0`,
`samplesTested = 0`, `confidence = 0`, `invalidArguments = true`.

`windowMs` is `ticksToMs(windowTicks)`. `confidence` is a sampled-coverage
heuristic: coverage (evaluations actually performed vs. needed) multiplied by
boundary certainty. A side stopped by an observed failure or the tick-domain
edge counts as certain; a side that hit the radius is discounted by
`reach / (reach + 1)`; `radius == 0` gives 0.25. Confidence is capped at 0.99
and **`exhaustive` is always false** — sampling never proves no wider window
exists. Diagnostic fields report `leftValidTicks`, `rightValidTicks`,
`leftBoundedByFailure`, `rightBoundedByFailure`, `*BoundedByRadius`,
`radiusClamped`, and `clippedByCap` (true whenever the sample cap stopped a side
before it reached a boundary).

`analyzeHoldWindow(centerTick, holdTicks, maxRadiusTicks, holdEvaluator, ...)`
uses the same scan where each candidate is a hold start and the evaluator
receives `(startTick, holdTicks)`; `hold= N ticks` is appended to `conditions`.

Helpers:
- `sampleTiming(evaluator, startTick, count, sampleCap)` evaluates a bounded
  contiguous range (max `2 * kAnalyzerMaxScanRadiusTicks + 1`, clamped at the
  `uint32_t` ceiling) and returns `TimingSample{tick, valid}`.
- `timingHistogram(samples, binCount)` groups samples into at most
  `min(binCount, 1024, samples.size())` contiguous tick-range bins with
  `samples`, `validSamples`, and `validRatio`.
- `recommendBalancing(results)` filters invalid windows (`windowTicks <= 0`),
  sorts the rest tightest first (`windowTicks`, `windowMs`, confidence
  descending, then `conditions`), assigns 0-based ranks and difficulty
  (`Tight` <= 25 ms, `Moderate` <= 50 ms, otherwise `Forgiving`), and returns a
  `BalancingReport` with a summary stating that confidence is sampled and
  `exhaustive=false`.

## Verification

Compiled with g++ 16.2.0 (`-std=c++23 -Wall -Wextra -Wpedantic
-Wno-unused-parameter`) and with CMake 4.4.4 using Ninja
(`-DPULSE_CORE_ONLY=ON`). `tests/core/physics_tests.cpp` has 16 `PULSE_TEST`
cases covering validation, determinism and restore, cube landing/jumping,
gravity flips, every mode's distinguishing behavior, hazards, completion,
orbs/pads/portals, snapshot ring bounds and memory limit, trajectory shapes and
finiteness, graph sampling, analyzer exact/clipped/radius/domain-boundary
windows, hold windows, histograms, balancing recommendations, and invalid
arguments. All 16 pass. In the full `pulse_core_tests` executable 95/97 pass at
the time of writing; the two failures are in `tests/core/editor_tests.cpp`
(owned by another worker) and do not involve physics.
