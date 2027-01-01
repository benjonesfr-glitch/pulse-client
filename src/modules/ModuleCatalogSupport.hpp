#pragma once

// Shared helpers for the per-domain module catalog files in src/modules/catalog/.
// Every worker registering modules in its own domain file uses these builders so
// ids, settings and tags stay consistent across the whole client.

#include "core/Modules.hpp"

#include <string>
#include <vector>

namespace pulse::catalog {

inline SettingDef boolSetting(std::string key, std::string label, bool defaultValue, std::string description = {}) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.description = std::move(description);
    def.type = SettingType::Bool;
    def.defaultValue = SettingValue(defaultValue);
    return def;
}

inline SettingDef intSetting(std::string key, std::string label, int defaultValue, int minValue, int maxValue, int step, std::string unit = {}, std::string description = {}) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.description = std::move(description);
    def.type = SettingType::Int;
    def.defaultValue = SettingValue(defaultValue);
    def.minValue = minValue;
    def.maxValue = maxValue;
    def.step = step;
    def.unit = std::move(unit);
    return def;
}

inline SettingDef floatSetting(std::string key, std::string label, double defaultValue, double minValue, double maxValue, double step, std::string unit = {}, std::string description = {}) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.description = std::move(description);
    def.type = SettingType::Float;
    def.defaultValue = SettingValue(defaultValue);
    def.minValue = minValue;
    def.maxValue = maxValue;
    def.step = step;
    def.unit = std::move(unit);
    return def;
}

inline SettingDef choiceSetting(std::string key, std::string label, std::vector<std::string> choices, std::string defaultValue, std::string description = {}) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.description = std::move(description);
    def.type = SettingType::Choice;
    def.choices = std::move(choices);
    def.defaultValue = SettingValue(std::move(defaultValue));
    return def;
}

inline ModuleDef module(std::string id, std::string name, std::string description, Category category, Classification classification,
                        bool defaultEnabled, std::vector<SettingDef> settings = {}, std::vector<std::string> tags = {}) {
    ModuleDef def;
    def.id = std::move(id);
    def.name = std::move(name);
    def.description = std::move(description);
    def.category = category;
    def.classification = classification;
    def.defaultEnabled = defaultEnabled;
    def.settings = std::move(settings);
    def.tags = std::move(tags);
    return def;
}

// Domain catalog registrants. Each is implemented in its own .cpp under
// src/modules/catalog/ and called by registerModuleCatalog().
void registerCatalogCore(ModuleManager& modules);
void registerCatalogPulse(ModuleManager& modules);
void registerCatalogUniversal(ModuleManager& modules);
void registerCatalogGameplay(ModuleManager& modules);
void registerCatalogPractice(ModuleManager& modules);
void registerCatalogSpeedhack(ModuleManager& modules);
void registerCatalogPlayer(ModuleManager& modules);
void registerCatalogCosmetic(ModuleManager& modules);
void registerCatalogEffects(ModuleManager& modules);
void registerCatalogHitboxes(ModuleManager& modules);
void registerCatalogPhysics(ModuleManager& modules);
void registerCatalogStartPositions(ModuleManager& modules);
void registerCatalogInput(ModuleManager& modules);
void registerCatalogReplay(ModuleManager& modules);
void registerCatalogStatus(ModuleManager& modules);
void registerCatalogLabels(ModuleManager& modules);
void registerCatalogDisplay(ModuleManager& modules);
void registerCatalogPerformance(ModuleManager& modules);
void registerCatalogAudio(ModuleManager& modules);
void registerCatalogCreator(ModuleManager& modules);
void registerCatalogSession(ModuleManager& modules);
void registerCatalogUtilities(ModuleManager& modules);

} // namespace pulse::catalog
