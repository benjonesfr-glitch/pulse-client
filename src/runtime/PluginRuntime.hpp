#pragma once

#include "plugins/PluginManager.hpp"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace pulse::runtime {

// Runtime owner for the declarative PluginManager. It supplies the Geode/game
// runtime versions, registers the bundled reference plugins, discovers manifest
// JSON files from <save>/pulse/plugins/*.json, persists enabled flags to
// <save>/pulse/plugins/state.json and bridges enabled Module extensions into
// the live ModuleManager (modules.register permission required).
//
// Declarative only: no native library loading, scripting or code execution.
class PluginRuntime {
public:
    static PluginRuntime& get();

    // Idempotent. Safe to call after PulseClient::initialize().
    void initialize();
    bool initialized() const { return m_initialized; }

    PluginManager& manager();
    const PluginManager& manager() const { return m_manager; }
    const std::filesystem::path& pluginDir() const { return m_pluginDir; }

    // Bridges enabled plugin Module extensions into ModuleManager. Safe to call
    // repeatedly; required only if initialize() ran before PulseClient.
    bool syncModules();

    OperationResult registerPlugin(PluginManifest manifest, std::vector<ExtensionDescriptor> extensions = {});
    OperationResult registerFromJson(const json::Value& manifest);

    OperationResult enablePlugin(std::string_view id);
    OperationResult disablePlugin(std::string_view id, bool cascade = true);
    OperationResult uninstallPlugin(std::string_view id, bool cascade = false);

    bool saveState();
    bool reload();

    void refreshEnvironment();

private:
    PluginRuntime() = default;

    void applyEnvironment();
    void scanManifests();
    bool loadStateFile();
    bool syncEnabledModules();
    void disableModulesFor(std::string_view pluginId);
    void disableModuleIds(const std::vector<std::string>& moduleIds);
    std::vector<std::string> moduleIdsFor(std::string_view pluginId) const;
    std::vector<std::string> moduleIdsFromRecord(const PluginRecord& record) const;

    PluginManager m_manager;
    bool m_initialized = false;
    std::filesystem::path m_pluginDir;
    std::set<std::string> m_registeredModulePlugins;
    std::map<std::string, std::vector<std::string>> m_pluginModules;
};

} // namespace pulse::runtime
