# Editor tools (creator suite core)

Header-only API surface lives in `src/editor/`; everything is pure C++23 with the
standard library only and is covered by `tests/core/editor_tests.cpp`.

## `editor/Creator.hpp`

- `EditorObject` — id, position, rotation (degrees), scale, layer, group ids and
  named numeric properties. Equality is defaulted.
- `MathCurve` — clamped lerp, degree/radian helpers, bezier point/tangent
  evaluation, ellipse/spiral sampling and sine waveform slope helpers.
- `StructureGenerator` — deterministic builders returning `std::vector<EditorObject>`:
  `line`, `rectangle` (outline or filled grid), `circle`, `quadraticBezier`,
  `cubicBezier`, generic `bezier`, `spiral`, `waveform`, `gradientStrip`,
  `randomDecoration` (seeded `std::mt19937`), plus `mirrorHorizontal`,
  `mirrorVertical`, `mirrorBoth` and `symmetryRepeat`.
  Every builder takes `maxObjects`; values are clamped to `[0, 8192]` with a
  default of 1024. Output never exceeds the cap.
- `ImageConverter` (`CreatorImageConverter` alias) — `loadPpm` (P3/P6),
  `loadBmp` (24/32-bit uncompressed `BI_RGB`), format-sniffing `loadImage`,
  `toRgb`/`toRgba`, `convert`, and `estimateObjectCost` (cost ignores the
  `maxObjects` cap). Settings cover resolution (longest side), `maxColors`
  (median-cut, or explicit `palette`), `transparencyThreshold`,
  `mergeRectangles`, Floyd–Steinberg `dithering`, `maxObjects`, layer/group/id
  starting values and `cellSize`. Output is deterministic for identical input.
  Merged objects carry `red/green/blue/colorIndex/gridX/gridY/cellsW/cellsH`
  properties.

## `editor/SvgImport.hpp`

- `SvgImport` (`SvgImporter` alias) — `parse(svg, settings, out)`,
  `parse(svg, out)` and `import(svg, settings)`. Each vertex is emitted as one
  point object with `props["svgShape"]` set to `kShapeRect`..`kShapePath`.
- Supports `svg`, `g`, `rect`, `circle`, `ellipse`, `line`, `polyline`,
  `polygon` and `path` (`M/L/H/V/Z`, absolute and relative), `viewBox` scaling,
  and `translate/scale/rotate/matrix/skewX/skewY` transforms.
- Safety: DOCTYPE/ENTITY rejected, only XML built-ins and numeric entities
  decoded, unknown elements skipped (children included) and counted. Limits:
  8 MiB input, 20,000 elements, depth 64, 65,536 geometry points, `maxObjects`
  clamped to `[0, 65536]`. Parse failures return `OperationResult` and leave
  the caller's result untouched.

## `editor/Blueprint.hpp`

- `Blueprint` (`BlueprintStore` alias) — `formatVersion`, `name`, `author`,
  `objects`, `metadata`. `toJson`/`fromJson` use `core/Json`; `validate`
  enforces version, size/count limits and unique non-negative object ids.
- `saveToFile` validates, writes `<path>.tmp`, rotates an existing file to
  `<path>.bak`, then renames the temp file into place. `loadFromFile` caps the
  file at 64 MiB and returns `OperationResult`.

## `editor/EditorAnalysis.hpp`

- `GroupAnalyzer::analyze` reports references, used/unused groups (against a
  declared list), duplicate declarations/entries, missing groups and invalid
  ids. `remapGroupIds` validates positive keys/values, dedupes collisions while
  preserving order, and applies changes atomically.
- `TriggerGraph` builds directed edges from `TriggerDescriptor` fields
  (`targetId` and/or `targetGroup`/`group`), exposes `adjacent`/`dependencies`,
  `hasCycle`/`findCycle`, Kahn `topologicalOrder` (input-order tie-break) and
  `unusedTriggers` (nodes unreachable from any zero-in-degree root, which also
  catches detached cycles). Duplicate/non-positive ids are rejected.
- `BackupManager` stores immutable snapshots at `<root>/<id>/manifest.json` and
  `<root>/<id>/content.bin`. Snapshot ids start with a sortable UTC timestamp
  and are bumped when needed so id order equals creation order. Operations:
  `createBackup` (string or byte vector), `listBackups`, `readBackup` (verifies
  size and SHA-256), `restoreBackup` (creates a `pre-restore` safety snapshot
  before replacing an existing target), `pruneOlderThan(keepNewest)`,
  `compareBackups`, and the static `compare`, `sha256Hex`, `countLines`.

## Known limits

- SVG: only the listed shape subset and path commands; nested `<svg>` x/y
  offsets, stroke width/fill and CSS are ignored (geometry vertices are still
  imported). Curves in paths (C/Q/A) are rejected as unsupported commands.
- Image conversion: BMP only supports uncompressed 24/32-bit `BI_RGB`; PPM
  only P3/P6. Images are downscaled (never upscaled) to the resolution cap using
  box averaging.
- Blueprints reject unknown format versions and never silently drop objects.
- Trigger group edges connect a trigger to every member of its `targetGroup`
  that declares that `group`, including itself, which intentionally surfaces
  self-activation cycles.

## Verification

```sh
cmake -S . -B build-core -G Ninja -DPULSE_CORE_ONLY=ON
cmake --build build-core --target pulse_core_tests
./build-core/tests/core/pulse_core_tests
```

The editor tests register 17 `PULSE_TEST` cases covering generators, image
loaders/conversion, SVG parsing and safety, blueprint persistence, group
analysis, trigger graph cycles/order, and backup create/list/restore/prune.
