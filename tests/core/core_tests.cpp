#include "TestHarness.hpp"

#include "core/Config.hpp"
#include "core/Json.hpp"
#include "core/Keybinds.hpp"
#include "core/Modules.hpp"
#include "core/Profiles.hpp"
#include "core/Session.hpp"

#include <filesystem>
#include <string>

using namespace pulse;

namespace {

ModuleDef makeModule(std::string id, Category category = Category::General, Classification classification = Classification::Green) {
    ModuleDef def;
    def.id = std::move(id);
    def.name = def.id + " module";
    def.description = "test module";
    def.category = category;
    def.classification = classification;
    SettingDef toggle;
    toggle.key = "enabled-flag";
    toggle.type = SettingType::Bool;
    toggle.defaultValue = false;
    def.settings.push_back(toggle);
    SettingDef amount;
    amount.key = "amount";
    amount.type = SettingType::Int;
    amount.defaultValue = 3;
    amount.minValue = 1;
    amount.maxValue = 10;
    def.settings.push_back(amount);
    return def;
}

} // namespace

PULSE_TEST(json_roundtrip_and_limits) {
    auto parsedResult = json::parse(R"({"a": 1, "b": [true, null, "x\ny"], "c": {"nested": 2.5}})");
    PULSE_CHECK(static_cast<bool>(parsedResult));
    const auto& parsed = *parsedResult.value;
    PULSE_CHECK(parsed.isObject());
    PULSE_EQ(parsed.at("a").asInt(), 1);
    PULSE_EQ(parsed.at("b").asArray().size(), static_cast<std::size_t>(3));
    PULSE_CHECK(parsed.at("b").asArray().front().asBool());
    PULSE_EQ(parsed.at("c").at("nested").asNumber(), 2.5);

    auto encoded = parsed.dump();
    auto reparsed = json::parse(encoded);
    PULSE_CHECK(static_cast<bool>(reparsed));
    PULSE_EQ(reparsed.value->at("c").at("nested").asNumber(), 2.5);

    auto invalid = json::parse("{not json");
    PULSE_CHECK(!static_cast<bool>(invalid));
    auto deep = json::parse(std::string(200, '[') + "1" + std::string(200, ']'));
    PULSE_CHECK(!static_cast<bool>(deep));
}

PULSE_TEST(config_migration_and_recovery) {
    ConfigStore store;
    PULSE_EQ(store.schemaVersion(), kConfigSchemaVersion);
    PULSE_CHECK(store.setPath("ui.scale", json::Value(1.25)));
    PULSE_EQ(store.getPath("ui.scale")->asNumber(), 1.25);

    json::Value old = json::Value::object();
    old["schemaVersion"] = 0;
    old["general"] = json::Value::object();
    old["general"]["menuKey"] = "TAB";
    std::string message;
    PULSE_CHECK(ConfigStore::migrateDocument(old, &message));
    PULSE_EQ(old.at("schemaVersion").asInt(), kConfigSchemaVersion);
    PULSE_CHECK(message.size() > 0);

    auto dir = std::filesystem::temp_directory_path() / "pulse-core-tests";
    std::filesystem::create_directories(dir);
    auto file = dir / "config.json";
    { std::FILE* f = std::fopen(file.string().c_str(), "wb"); std::fputs("{broken", f); std::fclose(f); }
    ConfigStore loaded;
    auto result = loaded.loadFromFile(file);
    PULSE_CHECK(result.recoveredFromCorruption);
    PULSE_CHECK(!result.corruptBackup.empty());
    PULSE_CHECK(std::filesystem::exists(result.corruptBackup));

    PULSE_CHECK(loaded.saveToFile(file));
    ConfigStore straight;
    auto second = straight.loadFromFile(file);
    PULSE_CHECK(second.loaded);
    PULSE_CHECK(!second.recoveredFromCorruption);
    std::filesystem::remove_all(dir);
}

PULSE_TEST(module_registry_state_and_search) {
    ModuleManager modules;
    std::string error;
    PULSE_CHECK(modules.registerModule(makeModule("practice.noclip", Category::Practice, Classification::Yellow), &error));
    PULSE_CHECK(modules.registerModule(makeModule("labels.hud", Category::Labels), &error));
    PULSE_CHECK(!modules.registerModule(makeModule("labels.hud"), &error));

    PULSE_CHECK(modules.setEnabled("practice.noclip", true));
    PULSE_CHECK(modules.isEnabled("practice.noclip"));
    PULSE_CHECK(!modules.setSetting("practice.noclip", "amount", SettingValue(99), &error)); // out of range rejected
    PULSE_CHECK(modules.setSetting("practice.noclip", "amount", SettingValue(7), &error));
    PULSE_EQ(modules.getSetting("practice.noclip", "amount").asInt(), 7);
    PULSE_CHECK(!modules.setSetting("practice.noclip", "missing", SettingValue(1), &error));

    auto results = modules.search("hud");
    PULSE_CHECK(!results.empty());
    PULSE_EQ(results.front(), std::string("labels.hud"));

    auto state = modules.saveState();
    ModuleManager clone;
    PULSE_CHECK(clone.registerModule(makeModule("practice.noclip", Category::Practice, Classification::Yellow)));
    PULSE_CHECK(clone.registerModule(makeModule("labels.hud", Category::Labels)));
    PULSE_CHECK(clone.loadState(state));
    PULSE_CHECK(clone.isEnabled("practice.noclip"));
    PULSE_EQ(clone.getSetting("practice.noclip", "amount").asInt(), 7);
}

PULSE_TEST(keybind_parser_and_conflicts) {
    auto chord = KeyChord::parse("Ctrl+Shift+K");
    PULSE_CHECK(chord.has_value());
    PULSE_EQ(chord->toString(), std::string("Ctrl+Shift+K"));
    PULSE_CHECK(!KeyChord::parse("Hyper+K").has_value());
    PULSE_CHECK(!KeyChord::parse("Unbound").has_value());

    KeybindManager binds;
    KeybindAction a{"menu.toggle", "Toggle Menu", "", {*chord}};
    KeybindAction b{"replay.playback", "Replay", "", {*KeyChord::parse("F5")}};
    PULSE_CHECK(binds.registerAction(a));
    PULSE_CHECK(binds.registerAction(b));
    PULSE_CHECK(binds.bind("replay.playback", *chord));
    auto conflicts = binds.conflicts();
    PULSE_EQ(conflicts.size(), static_cast<std::size_t>(1));
    PULSE_EQ(conflicts.front().actions.size(), static_cast<std::size_t>(2));
    PULSE_CHECK(binds.unbind("replay.playback", *chord));
    PULSE_CHECK(binds.conflicts().empty());

    auto saved = binds.saveState();
    KeybindManager restored;
    restored.registerAction(a);
    restored.registerAction(b);
    PULSE_CHECK(restored.loadState(saved));
    PULSE_EQ(restored.findAction(*chord).value_or(""), std::string("menu.toggle"));
}

PULSE_TEST(profiles_builtin_and_custom) {
    ModuleManager modules;
    for (const char* id : {"general.autoretry", "general.quick-exit", "practice.noclip", "labels.hud"}) {
        modules.registerModule(makeModule(id, Category::General, std::string(id) == "practice.noclip" ? Classification::Yellow : Classification::Green));
    }
    ProfileManager profiles;
    profiles.initializeBuiltins();
    PULSE_CHECK(profiles.profiles().size() >= 9);
    PULSE_CHECK(profiles.apply("standard", modules));
    PULSE_CHECK(modules.isEnabled("general.autoretry"));
    PULSE_CHECK(!modules.isEnabled("practice.noclip"));

    PULSE_CHECK(profiles.apply("tas", modules));
    PULSE_CHECK(modules.isEnabled("replay.auto-record") == false); // not registered in this test manager
    PULSE_CHECK(profiles.apply("practice", modules));
    PULSE_CHECK(modules.isEnabled("practice.noclip"));

    modules.setEnabled("labels.hud", false);
    auto created = profiles.create("my-setup", "My Setup", "captured", modules);
    PULSE_CHECK(created.ok);
    modules.setEnabled("labels.hud", true);
    PULSE_CHECK(profiles.apply("my-setup", modules));
    PULSE_CHECK(!modules.isEnabled("labels.hud"));
    PULSE_CHECK(!profiles.remove("standard"));
    PULSE_CHECK(profiles.setLevelProfile("level:123", "my-setup"));
    PULSE_EQ(profiles.levelProfile("level:123").value_or(""), std::string("my-setup"));

    auto exported = profiles.exportProfile("my-setup");
    ProfileManager other;
    other.initializeBuiltins();
    auto imported = other.importProfile(exported, false);
    PULSE_CHECK(imported.ok);
    PULSE_CHECK(other.find("my-setup") != nullptr);
    PULSE_CHECK(!other.importProfile(exported, false).ok);
}

PULSE_TEST(session_integrity_latches_assistance) {
    SessionIntegrity integrity;
    integrity.beginAttempt("level:1", "Test Level", {{"practice.noclip", Classification::Yellow}}, 10);
    PULSE_CHECK(integrity.attemptActive());
    PULSE_CHECK(integrity.attemptAssisted());
    PULSE_CHECK(!integrity.progressAllowed());

    // module disabled mid-attempt: latch must remain
    auto record = integrity.endAttempt(true, 100.0);
    PULSE_CHECK(record.completed);
    PULSE_CHECK(record.highestClassification == Classification::Yellow);
    PULSE_CHECK(!record.progressAllowed);
    PULSE_CHECK(record.kind == SessionKind::AssistedPractice);
    PULSE_EQ(integrity.assistedCount(), static_cast<std::size_t>(1));
    PULSE_EQ(integrity.unassistedCount(), static_cast<std::size_t>(0));
    PULSE_CHECK(integrity.sessionTouchedByAssistance());

    integrity.beginAttempt("level:2", "Clean", {}, 0);
    PULSE_CHECK(!integrity.attemptAssisted());
    PULSE_CHECK(integrity.progressAllowed());
    PULSE_CHECK(integrity.markAssistance(Classification::Purple, "replay.playback", 42));
    PULSE_CHECK(integrity.attemptAssisted());
    PULSE_CHECK(!integrity.progressAllowed());
    auto second = integrity.endAttempt(false, 37.5);
    PULSE_CHECK(second.kind == SessionKind::AssistedReplay);
    PULSE_EQ(second.uses.size(), static_cast<std::size_t>(1));

    integrity.beginAttempt("level:3", "Clean Again", {}, 0);
    PULSE_CHECK(integrity.progressAllowed());
    auto third = integrity.endAttempt(true, 100.0);
    PULSE_CHECK(third.kind == SessionKind::Unassisted);
    PULSE_EQ(third.bestPercent, 100.0);
}

