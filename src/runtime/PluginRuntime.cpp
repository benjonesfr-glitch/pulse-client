#include "runtime/PluginRuntime.hpp"

#include "plugins/BuiltinExtensions.hpp"
#include "runtime/RuntimeSupport.hpp"

#include <Geode/loader/Loader.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/utils/VersionInfo.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>
#include <utility>

using namespace geode::prelude;

namespace pulse::runtime {

namespace {

constexpr std::size_t kMaxManifestBytes = 1024 * 1024;
constexpr std::size_t kMaxManifestFiles = 256;

std::optional<SemVer> parseLooseVersion(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    if (!text.empty() && (text.front() == 'v' || text.front() == 'V')) text.remove_prefix(1);
    if (text.empty()) return std::nullopt;
    int parts[3] = {0, 0, 0};
    int index = 0;
    std::size_t start = 0;
    while (start <= text.size() && index < 3) {
        std::size_t dot = text.find('.', start);
        if (dot == std::string_view::npos) dot = text.size();
        std::string_view piece = text.substr(start, dot - start);
        if (piece.empty() || piece.size() > 9) return std::nullopt;
        int value = 0;
        for (char c : piece) {
            if (!std::isdigit(static_cast<unsigned char>(c))) return std::nullopt;
            value = value * 10 + (c - '0');
        }
        parts[index++] = value;
        if (dot == text.size()) break;
        start = dot + 1;
    }
    if (index == 0) return std::nullopt;
    return SemVer{parts[0], parts[1], parts[2]};
}

// Mirrors PluginManager's module id derivation so the runtime can locate the
// exact ModuleManager entries owned by a plugin without prefix ambiguity.
std::string moduleIdFor(std::string_view pluginId, std::string_view extensionKey) {
    std::string local(extensionKey);
    const std::string prefix = std::string(pluginId) + ".";
    if (local.size() > prefix.size() && local.rfind(prefix, 0) == 0) {
        local = local.substr(prefix.size());
    }
    return "plugin." + std::string(pluginId) + "." + local;
}

std::filesystem::path dataDir() {
    auto& client = PulseClient::get();
    if (!client.dataDir().empty()) return client.dataDir();
    if (auto* mod = geode::Mod::get()) {
        return std::filesystem::path(mod->getSaveDir().string()) / "pulse";
    }
    return std::filesystem::path("pulse");
}

bool readBoundedFile(const std::filesystem::path& path, std::size_t maxBytes, std::string& out) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > maxBytes) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return in.good() || in.eof();
}

bool writeAtomic(const std::filesystem::path& path, const json::Value& value) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);

    std::filesystem::path temp = path;
    temp += ".tmp";
    std::filesystem::path backup = path;
    backup += ".bak";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string text = value.dump(2) + "\n";
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    if (std::filesystem::exists(path, ec)) {
        std::filesystem::remove(backup, ec);
        std::filesystem::rename(path, backup, ec);
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        // Some filesystems refuse replacing an existing target; retry after
        // removing it, with the previous file preserved at .bak.
        ec.clear();
        std::filesystem::remove(path, ec);
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    return true;
}

bool hasModuleExtensions(const PluginRecord& record) {
    return std::any_of(record.extensions.begin(), record.extensions.end(), [](const ExtensionDescriptor& extension) {
        return extension.kind == ExtensionKind::Module;
    });
}

} // namespace

PluginRuntime& PluginRuntime::get() {
    static PluginRuntime instance;
    return instance;
}

PluginManager& PluginRuntime::manager() {
    initialize();
    if (!PulseClient::get().dataDir().empty()) syncEnabledModules();
    return m_manager;
}

void PluginRuntime::applyEnvironment() {
    RuntimeEnvironment env;
    env.clientVersion = SemVer::parse(kClientVersion).value_or(SemVer{0, 1, 0});
    if (auto* loader = geode::Loader::get()) {
        const geode::VersionInfo info = loader->getVersion();
        if (info.getMajor() <= static_cast<std::size_t>(INT32_MAX) &&
            info.getMinor() <= static_cast<std::size_t>(INT32_MAX) &&
            info.getPatch() <= static_cast<std::size_t>(INT32_MAX)) {
            env.geodeVersion = SemVer{static_cast<int>(info.getMajor()),
                                      static_cast<int>(info.getMinor()),
                                      static_cast<int>(info.getPatch())};
        }
        env.gameVersion = parseLooseVersion(loader->getGameVersion());
    }
    m_manager.setRuntimeEnvironment(env);
}

void PluginRuntime::initialize() {
    if (m_initialized) return;
    m_initialized = true;
    m_pluginDir = dataDir() / "plugins";
    std::error_code ec;
    std::filesystem::create_directories(m_pluginDir, ec);
    applyEnvironment();

    auto builtinResult = builtin::registerExamplePlugins(m_manager);
    if (!builtinResult.ok) log::warn("PULSE built-in plugin registration: {}", builtinResult.message);

    scanManifests();
    if (!loadStateFile()) {
        log::warn("PULSE plugin state could not be loaded; using defaults");
    }
    if (!PulseClient::get().dataDir().empty()) syncEnabledModules();
}

void PluginRuntime::scanManifests() {
    if (m_pluginDir.empty()) return;
    std::error_code ec;
    std::filesystem::directory_iterator it(m_pluginDir, ec);
    if (ec) return;
    const std::filesystem::directory_iterator end;
    std::size_t seen = 0;
    for (; !ec && it != end; it.increment(ec)) {
        if (seen >= kMaxManifestFiles) {
            log::warn("PULSE plugin scan stopped after {} manifest files", kMaxManifestFiles);
            break;
        }
        const auto path = it->path();
        if (path.extension() != ".json" || path.filename() == "state.json") continue;
        if (!it->is_regular_file(ec)) {
            ec.clear();
            continue;
        }
        ++seen;
        std::string text;
        if (!readBoundedFile(path, kMaxManifestBytes, text)) {
            log::warn("PULSE plugin manifest {} is unreadable or exceeds {} bytes", path.filename().string(), kMaxManifestBytes);
            continue;
        }
        auto parsed = json::parse(text);
        if (!parsed) {
            log::warn("PULSE plugin manifest {}: {}", path.filename().string(), parsed.error);
            continue;
        }
        auto result = m_manager.registerFromJson(*parsed.value);
        if (!result.ok) {
            log::warn("PULSE plugin manifest {} rejected: {}", path.filename().string(), result.message);
        }
    }
}

bool PluginRuntime::loadStateFile() {
    if (m_pluginDir.empty()) return false;
    const auto path = m_pluginDir / "state.json";
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return true;
    std::string text;
    if (!readBoundedFile(path, kMaxManifestBytes, text)) {
        log::warn("PULSE plugin state {} is unreadable", path.string());
        return false;
    }
    auto parsed = json::parse(text);
    if (!parsed) {
        log::warn("PULSE plugin state parse failed: {}", parsed.error);
        return false;
    }
    std::string error;
    if (!m_manager.loadState(*parsed.value, &error)) {
        log::warn("PULSE plugin state rejected: {}", error);
        return false;
    }
    return true;
}

bool PluginRuntime::saveState() {
    if (m_pluginDir.empty()) return false;
    const bool ok = writeAtomic(m_pluginDir / "state.json", m_manager.saveState());
    if (!ok) log::warn("PULSE could not persist plugin state in {}", m_pluginDir.string());
    return ok;
}

std::vector<std::string> PluginRuntime::moduleIdsFromRecord(const PluginRecord& record) const {
    std::vector<std::string> ids;
    for (const auto& extension : record.extensions) {
        if (extension.kind != ExtensionKind::Module) continue;
        ids.push_back(moduleIdFor(record.manifest.id, extension.key));
    }
    return ids;
}

std::vector<std::string> PluginRuntime::moduleIdsFor(std::string_view pluginId) const {
    const std::string key(pluginId);
    auto cached = m_pluginModules.find(key);
    if (cached != m_pluginModules.end()) return cached->second;
    const PluginRecord* record = m_manager.find(pluginId);
    if (!record) return {};
    return moduleIdsFromRecord(*record);
}

void PluginRuntime::disableModuleIds(const std::vector<std::string>& moduleIds) {
    auto& modules = PulseClient::get().modules();
    for (const auto& id : moduleIds) {
        if (modules.has(id)) modules.setEnabled(id, false);
    }
}

void PluginRuntime::disableModulesFor(std::string_view pluginId) {
    disableModuleIds(moduleIdsFor(pluginId));
}

bool PluginRuntime::syncEnabledModules() {
    if (PulseClient::get().dataDir().empty()) return false;
    auto& modules = PulseClient::get().modules();
    bool allOk = true;
    for (const PluginRecord* record : m_manager.enabledPlugins()) {
        if (!record || !hasModuleExtensions(*record)) continue;
        const std::string id = record->manifest.id;
        if (!m_manager.declaresPermission(id, permissions::kModulesRegister)) {
            log::warn("PULSE plugin {} has Module extensions but lacks modules.register permission", id);
            allOk = false;
            continue;
        }
        if (m_registeredModulePlugins.find(id) != m_registeredModulePlugins.end()) continue;

        std::vector<std::string> ids = moduleIdsFromRecord(*record);
        m_pluginModules[id] = ids;

        const bool allPresent = !ids.empty() && std::all_of(ids.begin(), ids.end(), [&](const std::string& moduleId) {
            return modules.has(moduleId);
        });
        if (allPresent) {
            // Modules survived from an earlier registration in this process
            // (for example after reload or reinstall); ModuleManager has no
            // unregister, so adopt the existing entries instead of failing.
            m_registeredModulePlugins.insert(id);
            continue;
        }

        std::size_t count = 0;
        std::string error;
        auto submitted = m_manager.submitModuleDefinitions(id, modules, &count, &error);
        if (!submitted.ok) {
            log::warn("PULSE plugin {} module registration failed: {}", id, submitted.message);
            allOk = false;
            continue;
        }
        m_registeredModulePlugins.insert(id);
    }
    return allOk;
}

bool PluginRuntime::syncModules() {
    initialize();
    return syncEnabledModules();
}

OperationResult PluginRuntime::registerPlugin(PluginManifest manifest, std::vector<ExtensionDescriptor> extensions) {
    initialize();
    auto result = m_manager.registerPlugin(std::move(manifest), std::move(extensions));
    if (result.ok) saveState();
    return result;
}

OperationResult PluginRuntime::registerFromJson(const json::Value& manifest) {
    initialize();
    auto result = m_manager.registerFromJson(manifest);
    if (result.ok) saveState();
    return result;
}

OperationResult PluginRuntime::enablePlugin(std::string_view id) {
    initialize();
    const PluginRecord* record = m_manager.find(id);
    if (!record) return OperationResult::failure("Plugin not registered: " + std::string(id));
    const bool hasModules = hasModuleExtensions(*record);
    if (hasModules && !m_manager.declaresPermission(id, permissions::kModulesRegister)) {
        return OperationResult::failure("Plugin '" + std::string(id) + "' declares Module extensions without the '" +
                                        std::string(permissions::kModulesRegister) + "' permission.");
    }
    const std::vector<std::string> ids = hasModules ? moduleIdsFromRecord(*record) : std::vector<std::string>{};
    auto result = m_manager.enablePlugin(id);
    if (!result.ok) return result;

    if (hasModules) {
        const std::string key(id);
        m_pluginModules[key] = ids;
        auto& modules = PulseClient::get().modules();
        if (!modules.has(ids.front())) {
            std::size_t count = 0;
            std::string error;
            auto submitted = m_manager.submitModuleDefinitions(key, modules, &count, &error);
            if (!submitted.ok) {
                (void)m_manager.disablePlugin(key, true);
                saveState();
                return OperationResult::failure("Plugin '" + key + "' enabled but its modules failed to register: " +
                                                submitted.message);
            }
        }
        m_registeredModulePlugins.insert(key);
        // Re-enabling a plugin restores its modules' declared defaults; the
        // user can then toggle them normally.
        for (const auto& moduleId : ids) {
            if (const ModuleState* state = modules.find(moduleId)) {
                modules.setEnabled(moduleId, state->def.defaultEnabled);
            }
        }
    }
    saveState();
    return result;
}

OperationResult PluginRuntime::disablePlugin(std::string_view id, bool cascade) {
    initialize();
    const std::string key(id);
    std::vector<std::string> affected{key};
    for (const auto& dependent : m_manager.dependents(key, true)) affected.push_back(dependent);
    auto result = m_manager.disablePlugin(key, cascade);
    if (!result.ok) return result;
    for (const auto& pluginId : affected) disableModulesFor(pluginId);
    saveState();
    return result;
}

OperationResult PluginRuntime::uninstallPlugin(std::string_view id, bool cascade) {
    initialize();
    const std::string key(id);
    std::vector<std::pair<std::string, std::vector<std::string>>> affected;
    affected.emplace_back(key, moduleIdsFor(key));
    for (const auto& dependent : m_manager.dependents(key, true)) {
        affected.emplace_back(dependent, moduleIdsFor(dependent));
    }
    auto result = m_manager.uninstallPlugin(key, cascade);
    if (!result.ok) return result;
    for (const auto& [pluginId, moduleIds] : affected) {
        disableModuleIds(moduleIds);
        m_registeredModulePlugins.erase(pluginId);
        m_pluginModules.erase(pluginId);
    }
    saveState();
    return result;
}

void PluginRuntime::refreshEnvironment() {
    initialize();
    applyEnvironment();
}

bool PluginRuntime::reload() {
    const std::filesystem::path directory = m_pluginDir;
    m_manager = PluginManager();
    m_registeredModulePlugins.clear();
    m_pluginModules.clear();
    m_initialized = false;
    m_pluginDir = directory;
    initialize();
    return true;
}

} // namespace pulse::runtime

$on_mod(Loaded) {
    geode::Loader::get()->queueInMainThread([] {
        pulse::runtime::PluginRuntime::get().initialize();
        pulse::runtime::PluginRuntime::get().syncModules();
    });
}
