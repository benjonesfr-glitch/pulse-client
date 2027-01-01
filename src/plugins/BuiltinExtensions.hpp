#pragma once

#include "plugins/PluginManager.hpp"

namespace pulse::builtin {

// Two declarative reference plugins shipped with PULSE. They contain no code:
// one contributes a UI theme, the other contributes a replay analyzer and a
// statistics provider. Both are safe to enable with the default runtime
// environment (client >= 0.1.0).

inline constexpr std::string_view kThemePluginId = "org.pulse.builtin.theme.neon";
inline constexpr std::string_view kAnalyzerPluginId = "org.pulse.builtin.analyzer.summary";

PluginManifest themeManifest();
std::vector<ExtensionDescriptor> themeExtensions();

PluginManifest analyzerManifest();
std::vector<ExtensionDescriptor> analyzerExtensions();

// Registers both reference plugins if their ids are not already present.
// Existing registrations are left untouched, so calling this twice is safe.
OperationResult registerExamplePlugins(PluginManager& manager);

} // namespace pulse::builtin
