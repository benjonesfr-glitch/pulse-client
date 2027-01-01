#include "plugins/BuiltinExtensions.hpp"

namespace pulse::builtin {

namespace {

ExtensionDescriptor makeThemeExtension() {
    json::Value palette = json::Value::object();
    palette["background"] = "#0B0F1A";
    palette["surface"] = "#141A2B";
    palette["accent"] = "#37F2C8";
    palette["accentAlt"] = "#FF4FD8";
    palette["text"] = "#E8F1FF";
    palette["muted"] = "#7C8BA8";
    palette["danger"] = "#FF5C7A";
    palette["success"] = "#5CFF9D";

    json::Value payload = json::Value::object();
    payload["palette"] = std::move(palette);
    payload["opacity"] = 0.92;
    payload["cornerRadius"] = 8;
    payload["font"] = "Inter";

    ExtensionDescriptor descriptor;
    descriptor.kind = ExtensionKind::Theme;
    descriptor.key = "org.pulse.builtin.theme.neon.palette";
    descriptor.displayName = "Neon Grid Palette";
    descriptor.payload = std::move(payload);
    return descriptor;
}

ExtensionDescriptor makeAnalyzerExtension() {
    json::Value payload = json::Value::object();
    payload["metrics"] = json::Value::array({"timing-consistency", "input-interval-variance", "click-drift"});
    payload["windowTicks"] = 240;
    payload["sampleTicks"] = 12;
    payload["minSamples"] = 3;
    payload["confidenceFloor"] = 0.6;
    payload["outputs"] = json::Value::array({"mean-deviation", "worst-window"});

    ExtensionDescriptor descriptor;
    descriptor.kind = ExtensionKind::ReplayAnalyzer;
    descriptor.key = "org.pulse.builtin.analyzer.summary.consistency";
    descriptor.displayName = "Replay Consistency Summary";
    descriptor.payload = std::move(payload);
    return descriptor;
}

ExtensionDescriptor makeStatisticsExtension() {
    json::Value payload = json::Value::object();
    payload["scope"] = "unassisted-only";
    payload["series"] = json::Value::array({"timing-deviation", "input-interval", "confidence"});
    payload["bucketSize"] = 240;

    ExtensionDescriptor descriptor;
    descriptor.kind = ExtensionKind::StatisticsProvider;
    descriptor.key = "org.pulse.builtin.analyzer.summary.metrics";
    descriptor.displayName = "Replay Consistency Metrics";
    descriptor.payload = std::move(payload);
    return descriptor;
}

} // namespace

PluginManifest themeManifest() {
    PluginManifest manifest;
    manifest.id = std::string(kThemePluginId);
    manifest.name = "Neon Grid Theme";
    manifest.version = SemVer{1, 0, 0};
    manifest.apiVersion = kPluginApiVersion;
    manifest.description = "High-contrast dark palette with teal and magenta accents for overlays and menus.";
    manifest.author = "PULSE Built-ins";
    manifest.clientVersion = *VersionConstraint::parse(">=0.1.0");
    manifest.permissions = {std::string(permissions::kUiTheme)};
    manifest.entry.type = "declarative";
    manifest.entry.path = "plugins/neon-grid/theme.json";
    manifest.extensions.push_back(makeThemeExtension());
    return manifest;
}

std::vector<ExtensionDescriptor> themeExtensions() {
    return themeManifest().extensions;
}

PluginManifest analyzerManifest() {
    PluginManifest manifest;
    manifest.id = std::string(kAnalyzerPluginId);
    manifest.name = "Replay Consistency Analyzer";
    manifest.version = SemVer{1, 0, 0};
    manifest.apiVersion = kPluginApiVersion;
    manifest.description = "Rule-based replay timing consistency report with transparent, sampled confidence.";
    manifest.author = "PULSE Built-ins";
    manifest.clientVersion = *VersionConstraint::parse(">=0.1.0");
    manifest.permissions = {std::string(permissions::kReplayRead), std::string(permissions::kAnalyticsRead)};
    manifest.entry.type = "declarative";
    manifest.entry.path = "plugins/replay-consistency/analyzer.json";
    manifest.extensions.push_back(makeAnalyzerExtension());
    manifest.extensions.push_back(makeStatisticsExtension());
    return manifest;
}

std::vector<ExtensionDescriptor> analyzerExtensions() {
    return analyzerManifest().extensions;
}

OperationResult registerExamplePlugins(PluginManager& manager) {
    std::vector<std::string> failures;
    auto registerOne = [&](const PluginManifest& manifest) {
        if (manager.has(manifest.id)) return;
        auto result = manager.registerPlugin(manifest);
        if (!result) failures.push_back(result.message);
    };
    registerOne(themeManifest());
    registerOne(analyzerManifest());
    if (!failures.empty()) {
        std::string message = "failed to register reference plugins:";
        for (const auto& failure : failures) message += " " + failure + ";";
        return OperationResult::failure(std::move(message));
    }
    return OperationResult::success("reference plugins registered");
}

} // namespace pulse::builtin
