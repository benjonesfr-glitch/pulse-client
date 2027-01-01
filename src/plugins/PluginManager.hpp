#pragma once

#include "core/Json.hpp"
#include "core/Modules.hpp"
#include "core/Types.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pulse {

// ---------------------------------------------------------------------------
// Semantic versions and constraints
// ---------------------------------------------------------------------------

// Strict three-component semantic version: MAJOR.MINOR.PATCH, decimal digits
// only, no leading zeros, no pre-release or build metadata. Each component is
// bounded by INT_MAX.
struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;

    static std::optional<SemVer> parse(std::string_view text);
    std::string toString() const;

    auto operator<=>(const SemVer&) const = default;
    bool operator==(const SemVer&) const = default;
};

enum class ConstraintOperator : std::uint8_t {
    Any = 0,       // "*"
    Exact,         // "1.2.0" or "=1.2.0"
    GreaterEqual,  // ">=1.2.0"
    Greater,       // ">1.2.0"
    LessEqual,     // "<=1.2.0"
    Less,          // "<1.2.0"
    Caret,         // "^1.2.0": same major and >= 1.2.0 (also for major 0)
    Tilde          // "~1.2.0": same major and minor and >= 1.2.0
};

// A single version predicate. Whitespace around the operator and version is
// ignored when parsing (" >= 1.2.0 "). An empty default is unconstrained.
struct VersionConstraint {
    ConstraintOperator op = ConstraintOperator::Any;
    SemVer version{};

    static std::optional<VersionConstraint> parse(std::string_view text);
    bool matches(const SemVer& candidate) const;
    std::string toString() const;

    bool isAny() const { return op == ConstraintOperator::Any; }
    bool operator==(const VersionConstraint&) const = default;
};

inline constexpr int kPluginApiVersion = 1;
inline constexpr int kExtensionSchemaVersion = 1;
inline constexpr int kPluginStateSchemaVersion = 1;

// ---------------------------------------------------------------------------
// Extensions
// ---------------------------------------------------------------------------

enum class ExtensionKind : std::uint8_t {
    Module = 0,
    Category,
    Label,
    Theme,
    EditorTool,
    PracticeChallenge,
    ReplayAnalyzer,
    StatisticsProvider,
    UiComponent,
    Count
};

inline constexpr std::size_t kExtensionKindCount = static_cast<std::size_t>(ExtensionKind::Count);

// Canonical kebab-case names: "module", "category", "label", "theme",
// "editor-tool", "practice-challenge", "replay-analyzer",
// "statistics-provider", "ui-component".
std::string_view extensionKindName(ExtensionKind kind);
// Accepts canonical kebab-case, snake_case, camelCase and PascalCase spellings
// (case-insensitive, separators ignored).
std::optional<ExtensionKind> extensionKindFromString(std::string_view text);

// A declarative contribution. `payload` is validated by the consumer of the
// extension (for Module extensions it is parsed by PluginManager into a
// ModuleDef; other kinds are opaque data for the runtime layer).
struct ExtensionDescriptor {
    ExtensionKind kind = ExtensionKind::Module;
    std::string key;
    std::string displayName;
    json::Value payload = json::Value::object();
    int schemaVersion = kExtensionSchemaVersion;
};

std::optional<ExtensionDescriptor> parseExtensionDescriptor(const json::Value& value, std::string* error = nullptr);
json::Value extensionDescriptorToJson(const ExtensionDescriptor& descriptor);
OperationResult validateExtensionDescriptor(const ExtensionDescriptor& descriptor);

// ---------------------------------------------------------------------------
// Manifest
// ---------------------------------------------------------------------------

struct PluginDependency {
    std::string id;
    VersionConstraint constraint{};

    bool operator==(const PluginDependency&) const = default;
};

// Entry descriptor. PluginManager hosts declarative plugins only: `type` must
// resolve to "declarative". Native/executable entry types are rejected here;
// native Geode mods are loaded by Geode's own mod loader and are not sandboxed
// or managed by PluginManager.
struct PluginEntry {
    std::string type = "declarative";
    std::string path;
};

// Versions of the host runtime used for compatibility checks. The client
// version defaults to kClientVersion; the Geode layer fills in the installed
// Geode SDK and Geometry Dash versions once they are known to it.
struct RuntimeEnvironment {
    SemVer clientVersion = SemVer::parse(kClientVersion).value_or(SemVer{0, 1, 0});
    std::optional<SemVer> geodeVersion;
    std::optional<SemVer> gameVersion;
};

// Preference names used by manifest `permissions` declarations. Unknown names
// are allowed as long as they are syntactically valid lower-case keys; these
// are the names the runtime layer interprets.
namespace permissions {
inline constexpr std::string_view kUiTheme = "ui.theme";
inline constexpr std::string_view kUiOverlay = "ui.overlay";
inline constexpr std::string_view kStorageRead = "storage.read";
inline constexpr std::string_view kStorageWrite = "storage.write";
inline constexpr std::string_view kReplayRead = "replay.read";
inline constexpr std::string_view kAnalyticsRead = "analytics.read";
inline constexpr std::string_view kEditorRead = "editor.read";
inline constexpr std::string_view kModulesRegister = "modules.register";
} // namespace permissions

struct PluginManifest {
    std::string id;           // reverse-DNS-ish, e.g. "org.example.theme"
    std::string name;
    SemVer version{};
    int apiVersion = kPluginApiVersion;
    std::string description;
    std::string author;
    VersionConstraint clientVersion{}; // any when unconstrained
    VersionConstraint geodeVersion{};  // any when unconstrained
    VersionConstraint gameVersion{};   // any when unconstrained
    std::vector<PluginDependency> dependencies;
    std::vector<std::string> permissions;
    PluginEntry entry{};
    std::vector<ExtensionDescriptor> extensions;

    // Parses and validates a manifest object. On failure returns nullopt and
    // writes a field-path-prefixed message such as
    // "manifest.version '1.2' is not valid semver ...".
    static std::optional<PluginManifest> fromJson(const json::Value& value, std::string* error = nullptr);
    json::Value toJson() const;

    // Validates the manifest in isolation (no registry context).
    OperationResult validate() const;

    // Checks apiVersion, clientVersion against env.clientVersion and the
    // optional Geode/game constraints against env.geodeVersion/gameVersion.
    OperationResult checkCompatibility(const RuntimeEnvironment& env) const;
};

// ---------------------------------------------------------------------------
// Diagnostics
// ---------------------------------------------------------------------------

enum class DiagnosticSeverity : std::uint8_t { Info = 0, Warning, Error };

struct PluginDiagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    std::string code;
    std::string message;
    std::uint64_t sequence = 0;
};

std::string_view diagnosticSeverityName(DiagnosticSeverity severity);
std::string formatDiagnostic(const PluginDiagnostic& diagnostic);

// A registered plugin: normalized manifest plus all of its extensions.
struct PluginRecord {
    PluginManifest manifest;
    std::vector<ExtensionDescriptor> extensions;
    bool enabled = false;
};

// ---------------------------------------------------------------------------
// PluginManager
// ---------------------------------------------------------------------------

// Declarative plugin registry: manifests, dependency graph, permissions,
// extension contracts and enabled-state persistence. It never loads libraries,
// evaluates scripts or executes third-party code. All operations are
// single-threaded (call from the client/main thread).
class PluginManager {
public:
    static constexpr int kSupportedApiVersion = kPluginApiVersion;
    static constexpr std::size_t kMaxDiagnosticsPerPlugin = 128;

    PluginManager() = default;
    explicit PluginManager(RuntimeEnvironment runtime) : m_runtime(std::move(runtime)) {}

    const RuntimeEnvironment& runtimeEnvironment() const { return m_runtime; }
    void setRuntimeEnvironment(RuntimeEnvironment runtime) { m_runtime = std::move(runtime); }

    // -- registration --------------------------------------------------------

    // Registers a plugin atomically. Extra extensions are appended after any
    // extensions already carried by the manifest. Registration does not enable
    // the plugin and does not require dependencies to be installed yet, but it
    // rejects invalid manifests, duplicate ids, extension key collisions,
    // unsupported extension schema versions and dependency cycles.
    OperationResult registerPlugin(PluginManifest manifest, std::vector<ExtensionDescriptor> extensions = {});

    // Parses manifest JSON and registers it (manifest extensions included).
    OperationResult registerFromJson(const json::Value& manifestJson, std::vector<ExtensionDescriptor> extensions = {});

    // Removes a plugin. Refuses while other registered plugins depend on it
    // unless `cascade` is true, in which case dependents are removed first.
    OperationResult uninstallPlugin(std::string_view id, bool cascade = false);

    // -- lifecycle -----------------------------------------------------------

    // Enables a plugin if its runtime compatibility passes and every
    // dependency is installed, version-compatible and already enabled.
    OperationResult enablePlugin(std::string_view id);

    // Disables a plugin. With `cascade == true` (default) enabled dependents
    // are disabled first; with `cascade == false` the call fails and lists the
    // enabled dependents instead.
    OperationResult disablePlugin(std::string_view id, bool cascade = true);

    // -- queries -------------------------------------------------------------

    const PluginRecord* find(std::string_view id) const;
    PluginRecord* find(std::string_view id);
    bool has(std::string_view id) const { return find(id) != nullptr; }
    bool isEnabled(std::string_view id) const;

    // Registration order.
    std::vector<const PluginRecord*> list() const;
    std::vector<const PluginRecord*> enabledPlugins() const;

    // Deterministic topological order: dependencies before dependents, ties in
    // registration order.
    std::vector<std::string> loadOrder() const;

    // All registered plugins that depend on `id` (transitively by default), in
    // registration order. Empty when `id` is unknown.
    std::vector<std::string> dependents(std::string_view id, bool transitive = true) const;

    // -- permissions ---------------------------------------------------------

    // True when the manifest declares the permission (enabled or not).
    bool declaresPermission(std::string_view id, std::string_view permission) const;
    // True only when the plugin is registered, enabled and declares it.
    bool hasPermission(std::string_view id, std::string_view permission) const;
    std::vector<std::string> permissionsOf(std::string_view id) const;

    // -- extensions ----------------------------------------------------------

    // Extension ownership is global across the registry; keys are unique.
    const ExtensionDescriptor* findExtension(std::string_view key) const;
    std::vector<std::pair<std::string, const ExtensionDescriptor*>> extensionsOfKind(ExtensionKind kind) const;
    // Returns the registered plugin that owns `key`, or an empty string.
    std::string extensionOwner(std::string_view key) const;

    // -- module bridge -------------------------------------------------------

    // Builds ModuleDef candidates from the plugin's Module extensions without
    // touching the ModuleManager. Module ids are namespaced as
    // "plugin.<pluginId>.<localKey>" (a leading "<pluginId>." in the extension
    // key is not duplicated). `out` is cleared first; on failure it stays empty.
    OperationResult moduleCandidates(std::string_view id, std::vector<ModuleDef>& out, std::string* error = nullptr);

    // Builds candidates and registers them into `modules`. Preflights every
    // candidate (duplicate module ids, payload shape, setting defaults) so the
    // common failure modes register nothing. The plugin must be registered;
    // it does not have to be enabled. Returns the count of registered modules
    // in `*registeredCount` when provided.
    OperationResult submitModuleDefinitions(std::string_view id, ModuleManager& modules,
                                            std::size_t* registeredCount = nullptr,
                                            std::string* error = nullptr);

    // -- persistence ---------------------------------------------------------

    // {"schemaVersion": 1, "plugins": {"<id>": {"enabled": true}, ...}}
    json::Value saveState() const;

    // Structurally validates the document first; on structural error returns
    // false and leaves enabled flags untouched. On success resets all flags and
    // applies requested enabled states in dependency order. Unknown plugin ids
    // and plugins that cannot be enabled are recorded in diagnostics and left
    // disabled; the function still returns true because the document loaded.
    bool loadState(const json::Value& state, std::string* error = nullptr);
    bool loadStateJson(std::string_view text, std::string* error = nullptr);

    // -- diagnostics ---------------------------------------------------------

    // Per-plugin log, retained across failed registrations/enables and bounded
    // to kMaxDiagnosticsPerPlugin entries (oldest dropped). Empty when none.
    const std::vector<PluginDiagnostic>& diagnostics(std::string_view id) const;
    // Manager-level log for problems not tied to one plugin id (invalid/empty
    // ids, state load warnings).
    const std::vector<PluginDiagnostic>& systemDiagnostics() const { return m_systemDiagnostics; }
    // Human-readable multi-line report for a plugin id (or "not registered").
    std::string report(std::string_view id) const;
    void clearDiagnostics(std::string_view id);

private:
    RuntimeEnvironment m_runtime;
    std::map<std::string, PluginRecord> m_records;
    std::vector<std::string> m_order;
    // extension key -> (owner plugin id, index in owner's extensions vector)
    std::map<std::string, std::pair<std::string, std::size_t>> m_extensionIndex;
    std::map<std::string, std::vector<PluginDiagnostic>> m_logs;
    std::vector<PluginDiagnostic> m_systemDiagnostics;
    std::uint64_t m_sequence = 0;

    void log(std::string_view pluginId, DiagnosticSeverity severity, std::string code, std::string message);
    void logSystem(DiagnosticSeverity severity, std::string code, std::string message);

    // Returns the cycle path ("a -> b -> a") if adding `candidate` would create
    // one, nullopt otherwise.
    std::optional<std::string> findCycleWith(const PluginManifest& candidate) const;
    std::vector<std::string> dependencyIssues(const PluginManifest& manifest) const;
    std::vector<std::string> dependentsOf(std::string_view id, bool transitive) const;
};

// ---------------------------------------------------------------------------
// Identifier / permission helpers
// ---------------------------------------------------------------------------

// Reverse-DNS-ish: one or more lowercase dot-separated segments; each segment
// starts and ends with [a-z0-9] and may contain '-' or '_' inside. Max 128.
bool isValidPluginId(std::string_view id);

// Extension keys: lowercase [a-z0-9._-], must start with [a-z0-9], max 128.
bool isValidExtensionKey(std::string_view key);

// Permission names: lowercase [a-z0-9._-], must start with [a-z0-9], max 64.
bool isValidPermission(std::string_view permission);
bool isKnownPermission(std::string_view permission);

} // namespace pulse
