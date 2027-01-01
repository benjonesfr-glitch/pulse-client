# PULSE Plugin Registry

`pulse::PluginManager` (`src/plugins/PluginManager.hpp`) is a declarative plugin
registry. It parses and validates plugin manifests, resolves dependency graphs,
tracks permissions, owns a global extension namespace and persists enabled
flags. It never loads a shared library, evaluates a script or executes
downloaded third-party code.

> **Native mods are different.** Native Geode mods are loaded by Geode's mod
> loader and run as native code inside the game process. They are not sandboxed
> and are not managed, validated or executed by `PluginManager`. A manifest
> whose `entry.type` is anything other than `declarative` is rejected.

## Version rules

- Plugin versions are strict `MAJOR.MINOR.PATCH` (`SemVer::parse`): decimal
  digits only, no leading zeros, no pre-release/build suffix. `0.0.0` is
  rejected for manifest versions.
- Constraint syntax (`VersionConstraint::parse`):

| Constraint | Meaning |
|---|---|
| `*` | any version |
| `1.2.3` or `=1.2.3` | exact version |
| `>=1.2.0`, `>1.2.0`, `<=1.2.0`, `<1.2.0` | ordinary comparison |
| `^1.2.0` | same major, `>= 1.2.0` (for `0.x` this still only pins major 0) |
| `~1.2.0` | same major and minor, `>= 1.2.0` |

Compatibility is checked when a plugin is enabled:

- `apiVersion` must equal `kPluginApiVersion` (`1`).
- `clientVersion` is matched against `RuntimeEnvironment::clientVersion`
  (defaults to `kClientVersion`, currently `0.1.0`).
- `geodeVersion` and `gameVersion`, when not `*`, are matched against
  `RuntimeEnvironment::geodeVersion` / `gameVersion`. If the manifest declares
  a requirement and the runtime version is unknown, the plugin is incompatible.
  The Geode layer fills in those two versions with `setRuntimeEnvironment`.

## Manifest JSON

```json
{
  "id": "org.example.theme",
  "name": "Example Theme",
  "version": "1.2.3",
  "apiVersion": 1,
  "description": "A declarative theme",
  "author": "Example Author",
  "clientVersion": ">=0.1.0",
  "geodeVersion": ">=6.2.1",
  "gameVersion": ">=2.2091.0",
  "dependencies": [
    { "id": "org.example.base", "version": "^1.0.0" },
    "org.example.util"
  ],
  "permissions": ["ui.theme", "storage.read"],
  "entry": { "type": "declarative", "path": "plugins/example/theme.json" },
  "extensions": [
    {
      "kind": "theme",
      "key": "org.example.theme.palette",
      "displayName": "Example Palette",
      "schemaVersion": 1,
      "payload": { "accent": "#37F2C8" }
    }
  ]
}
```

- `id`: lowercase reverse-DNS-ish key, at least two dot-separated segments
  (`[a-z0-9]` at segment edges, `-`/`_` allowed inside), max 128 chars.
- `name`, `version`, `apiVersion`, `author`: required. `description` optional.
- `clientVersion` / `geodeVersion` / `gameVersion`: optional constraint strings.
- `dependencies`: optional array. Items are objects `{ "id", "version" }`
  (`"constraint"` is accepted instead of `"version"`; both default to `*`), or
  a bare plugin id string. Self-dependencies and duplicate ids are rejected.
  Missing dependencies do not block registration, only enabling.
- `permissions`: optional array of lowercase keys (max 64). Each entry is
  `[a-z0-9._-]`, starting with a letter or digit; duplicates are rejected.
  Known names live in `pulse::permissions` (`ui.theme`, `ui.overlay`,
  `storage.read`, `storage.write`, `replay.read`, `analytics.read`,
  `editor.read`, `modules.register`); other syntactically valid names are
  allowed for forward compatibility. Permissions are declarative capabilities:
  `declaresPermission(id, name)` is true from registration,
  `hasPermission(id, name)` is true only while the plugin is enabled.
- `entry`: optional path string or object `{ "type": "declarative", "path" }`.
  `type` must be `declarative` (empty defaults to it). `path` must be a
  relative forward-slash path, max 256 chars, without `..` segments, drive
  letters or native binary suffixes (`.dll`, `.so`, `.dylib`, `.exe`, `.bin`).
- `extensions`: optional array of extension descriptors (manifest-carried
  extensions are merged with the extra list passed to `registerPlugin`).

Validation failures include a field path, e.g.
`manifest.dependencies[0].version 'x' is not a valid version constraint`.

## Extensions

```cpp
enum class ExtensionKind {
    Module, Category, Label, Theme, EditorTool, PracticeChallenge,
    ReplayAnalyzer, StatisticsProvider, UiComponent
};
```

Canonical names are kebab-case (`editor-tool`, `practice-challenge`,
`replay-analyzer`, `statistics-provider`, `ui-component`). Parsing accepts
camelCase, PascalCase, snake_case and kebab-case spellings.

Each descriptor has `kind`, `key`, `displayName`, `schemaVersion` (must equal
`kExtensionSchemaVersion`, currently `1`) and an arbitrary JSON `payload`.
Extension keys are globally unique across the whole registry: a collision is
rejected atomically and names the plugin that already owns the key. Keys are
freed when a plugin is uninstalled.

## Registry operations

| Operation | Behaviour |
|---|---|
| `registerPlugin(manifest, extras)` | Validates manifest, extensions, schema versions, duplicate ids, key collisions and dependency cycles; commits nothing on failure. Logs diagnostics. |
| `registerFromJson(value, extras)` | Parses then registers. Parse failures are logged under the manifest's `id` when present. |
| `enablePlugin(id)` | Requires runtime compatibility and every dependency to be installed, version-compatible, enabled and runtime-compatible. Enabling is strict; dependencies are not auto-enabled. |
| `disablePlugin(id, cascade = true)` | With `cascade=true`, disables transitive dependents first. With `cascade=false`, refuses and lists enabled dependents. |
| `uninstallPlugin(id, cascade = false)` | Refuses while registered dependents exist unless `cascade=true`, which removes dependents first. Frees extension keys and diagnostics. |
| `loadOrder()` | Topological order (dependencies first), ties broken by registration order. Cycles cannot be registered, so the order is always complete. |
| `dependents(id, transitive = true)` | Registered plugins depending on `id`, registration order. |
| `find` / `has` / `list` / `enabledPlugins` | Lookup and enumeration over `PluginRecord { manifest, extensions, enabled }`. |
| `findExtension(key)` / `extensionOwner(key)` / `extensionsOfKind(kind)` | Global extension index. |

Dependency cycles are rejected at registration with the cycle path, e.g.
`dependency cycle detected: org.b -> org.a -> org.b`, including cycles formed
by registering a dependency after its dependent. The graph never holds a cycle.

## Diagnostics

Every plugin id has a bounded log (`kMaxDiagnosticsPerPlugin = 128`, oldest
dropped). Entries are `PluginDiagnostic { severity, code, message, sequence }`.
Manager-level issues not tied to a registered plugin (unknown ids, malformed
state, unknown plugins referenced by state) go to `systemDiagnostics()`.
`report(id)` renders plugin status, extensions, permissions, dependencies and
all diagnostics as text. `clearDiagnostics(id)` empties the per-id log.

Common codes: `manifest.invalid`, `plugin.duplicateId`, `plugin.registered`,
`extension.keyCollision`, `extension.duplicateKey`, `extension.invalid`,
`dependency.cycle`, `enable.dependencies`, `enable.incompatibleRuntime`,
`plugin.enabled`, `plugin.disabled`, `plugin.disabled.cascade`,
`uninstall.dependents`, `module.invalid`, `module.registerFailed`,
`state.invalid`, `state.unknownPlugin`.

## Module bridge

`Module` extension payloads are converted into `pulse::ModuleDef` candidates:

```json
{
  "name": "Consistency Module",
  "description": "Optional text",
  "category": "statistics",
  "classification": "yellow",
  "defaultEnabled": false,
  "defaultKeybind": "Ctrl+Shift+M",
  "compatibilityWarning": "",
  "tags": ["plugins", "replay"],
  "settings": [
    { "key": "window", "label": "Window", "type": "int", "default": 240, "min": 60, "max": 1200, "step": 60, "unit": "ticks" },
    { "key": "strict", "type": "bool", "default": true },
    { "key": "threshold", "type": "float", "default": 0.75, "min": 0.0, "max": 1.0 },
    { "key": "mode", "type": "choice", "default": "mean", "choices": ["mean", "median"] },
    { "key": "hotkey", "type": "keybind", "default": "Ctrl+K" }
  ]
}
```

- `name` defaults to the extension `displayName`; `description` to empty.
- `category` is a `categorySlug` from `core/Types.hpp` (default `plugins`).
- `classification` is `green`, `yellow`, `orange` or `purple`
  (case-insensitive, default `green`).
- Module id = `plugin.<pluginId>.<localKey>` where a leading `<pluginId>.` in
  the extension key is stripped before prefixing. Example: plugin
  `org.test.modules` + key `org.test.modules.consistency` becomes
  `plugin.org.test.modules.consistency`.
- Settings: `key` and `type` are required. `min`/`max` are valid only for
  `int`/`float` and must be supplied together with `max >= min`; the default
  must lie inside the range. `int` defaults and bounds must be integers.
  `choice` requires a non-empty unique string `choices` array and a `default`
  that is one of them. `step` is valid only for `int`/`float` and must be a
  non-negative finite number.

`moduleCandidates(id, out, error)` returns candidates without touching any
`ModuleManager` (`out` is cleared first and stays empty on failure).
`submitModuleDefinitions(id, modules, registeredCount, error)` preflights all
candidates against `modules.has(...)` before registering anything, so duplicate
module ids or invalid payloads register nothing. The plugin must be registered
(enabled or not). `registeredCount` reports modules actually registered.

## State persistence

`saveState()` produces:

```json
{
  "schemaVersion": 1,
  "plugins": {
    "org.example.theme": { "enabled": true },
    "org.example.other": { "enabled": false }
  }
}
```

`loadState(value, error)` / `loadStateJson(text, error)` validate the whole
document first; structural errors return `false` without changing enabled
flags. On success every enabled flag is reset and requested plugins are
enabled in dependency order. Plugins referenced by state but not registered
produce a `state.unknownPlugin` warning; plugins that cannot be enabled (for
example a dependent enabled while its dependency is disabled) stay disabled
with the enable error in their per-plugin diagnostics. Loading still returns
`true` because the document itself was valid. `error` is cleared on every call
and set only on failure.

## Reference plugins

`src/plugins/BuiltinExtensions.hpp` ships two declarative examples:

- `org.pulse.builtin.theme.neon` — one `Theme` extension with a palette
  payload, permission `ui.theme`.
- `org.pulse.builtin.analyzer.summary` — one `ReplayAnalyzer` extension plus
  one `StatisticsProvider` extension, permissions `replay.read` and
  `analytics.read`.

`builtin::registerExamplePlugins(manager)` registers them idempotently; both
enable under the default runtime environment.
