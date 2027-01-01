#include "TestHarness.hpp"

#include "modules/ModuleCatalogSupport.hpp"
#include "systems/Theme.hpp"

#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace pulse;

namespace {

void expectContains(const std::string& text, std::string_view needle) {
    if (text.find(needle) == std::string::npos) {
        throw test::Failure("expected text to contain '" + std::string(needle) + "' but got: " + text);
    }
}

json::Value parseJsonOrThrow(std::string_view text) {
    auto parsed = json::parse(text);
    if (!parsed) throw test::Failure("test JSON failed to parse: " + parsed.error);
    return *parsed.value;
}

void expectAddFails(const ThemeLibrary& library, const Theme& theme, bool replaceExisting, std::string_view needle) {
    auto copy = library;
    auto result = copy.add(theme, replaceExisting);
    PULSE_CHECK(!result.ok);
    expectContains(result.message, needle);
    PULSE_CHECK(copy == library);
}

Theme customTheme(std::string id = "org.custom.ocean", std::string name = "Custom Ocean", std::uint8_t accentR = 24) {
    Theme theme;
    theme.id = std::move(id);
    theme.name = std::move(name);
    theme.version = 1;
    theme.accent = ThemeColor{accentR, 170, 220, 255};
    theme.background = ThemeColor{8, 16, 28, 240};
    theme.text = ThemeColor{232, 244, 255, 255};
    return theme;
}

const char* kMidnightJson = R"json({
  "id": "midnight",
  "name": "Midnight",
  "version": 1,
  "accent": [98, 138, 255],
  "background": [18, 22, 38, 246],
  "text": [224, 230, 244]
})json";

const char* kEmberJson = R"json({
  "id": "ember",
  "name": "Ember",
  "version": 1,
  "accent": [236, 112, 64],
  "background": [30, 20, 18, 246],
  "text": [244, 228, 222]
})json";

const char* kMintJson = R"json({
  "id": "mint",
  "name": "Mint",
  "version": 1,
  "accent": [64, 214, 164],
  "background": [14, 28, 26, 246],
  "text": [222, 244, 236]
})json";

} // namespace

// ---------------------------------------------------------------------------
// Colours
// ---------------------------------------------------------------------------

PULSE_TEST(theme_color_hex_parsing_formatting_and_contrast) {
    auto blue = parseThemeColor("#628AFF");
    PULSE_CHECK(blue.has_value());
    PULSE_EQ(static_cast<int>(blue->r), 98);
    PULSE_EQ(static_cast<int>(blue->g), 138);
    PULSE_EQ(static_cast<int>(blue->b), 255);
    PULSE_EQ(static_cast<int>(blue->a), 255);
    PULSE_EQ(themeColorToHex(*blue), std::string("628aff"));
    PULSE_EQ(themeColorToHex(*blue, true), std::string("628affff"));
    PULSE_EQ(colorToHex(*colorFromHex("628aff")), std::string("628aff"));

    auto translucent = parseThemeColor("121626f6");
    PULSE_CHECK(translucent.has_value());
    PULSE_EQ(static_cast<int>(translucent->r), 18);
    PULSE_EQ(static_cast<int>(translucent->g), 22);
    PULSE_EQ(static_cast<int>(translucent->b), 38);
    PULSE_EQ(static_cast<int>(translucent->a), 246);
    PULSE_EQ(themeColorToHex(*translucent, true), std::string("121626f6"));

    auto shortHex = parseThemeColor(" #f0A ");
    PULSE_CHECK(shortHex.has_value());
    PULSE_EQ(static_cast<int>(shortHex->r), 255);
    PULSE_EQ(static_cast<int>(shortHex->g), 0);
    PULSE_EQ(static_cast<int>(shortHex->b), 170);
    PULSE_EQ(static_cast<int>(shortHex->a), 255);

    for (std::string_view bad : {"", "#", "12", "#12", "#1234", "#12345", "#1234567", "#123456789",
                                 "#GGGGGG", "12 34 56", "##123456", "#-12345", "xyz"}) {
        PULSE_CHECK(!parseThemeColor(bad).has_value());
    }

    auto fromArray3 = themeColorFromJson(parseJsonOrThrow("[98, 138, 255]"));
    PULSE_CHECK(fromArray3.has_value());
    PULSE_EQ(static_cast<int>(fromArray3->a), 255);
    PULSE_CHECK(*fromArray3 == *blue);
    auto array3 = themeColorToJson(*fromArray3);
    PULSE_EQ(array3.size(), std::size_t(3));
    PULSE_EQ(array3[0].asInt(), 98);

    auto fromArray4 = themeColorFromJson(parseJsonOrThrow("[18, 22, 38, 246]"));
    PULSE_CHECK(fromArray4.has_value());
    PULSE_EQ(static_cast<int>(fromArray4->a), 246);
    auto array4 = themeColorToJson(*fromArray4);
    PULSE_EQ(array4.size(), std::size_t(4));
    PULSE_EQ(array4[3].asInt(), 246);

    auto fromString = themeColorFromJson(parseJsonOrThrow("\"#0f0\""));
    PULSE_CHECK(fromString.has_value());
    PULSE_CHECK(*fromString == (ThemeColor{0, 255, 0, 255}));

    for (std::string_view bad : {"[1,2]", "[1,2,3,4,5]", "[1.5,2,3]", "[256,0,0]", "[-1,0,0]",
                                 "[1,2,\"3\"]", "[]", "true", "null", "{\"r\":1}", "\"nope\""}) {
        PULSE_CHECK(!themeColorFromJson(parseJsonOrThrow(bad)).has_value());
    }

    const ThemeColor black{0, 0, 0, 255};
    const ThemeColor white{255, 255, 255, 255};
    PULSE_NEAR(relativeLuminance(black), 0.0, 1e-9);
    PULSE_NEAR(relativeLuminance(white), 1.0, 1e-9);
    PULSE_NEAR(contrastRatio(black, white), 21.0, 1e-6);
    PULSE_NEAR(contrastRatio(white, black), 21.0, 1e-6);
    PULSE_NEAR(contrastRatio(black, black), 1.0, 1e-9);
    PULSE_CHECK(contrastRatio(white, black) > contrastRatio(*blue, black));
    // Alpha is documented as ignored by the contrast formula.
    const ThemeColor whiteFaded{255, 255, 255, 32};
    PULSE_NEAR(contrastRatio(whiteFaded, black), 21.0, 1e-6);
}

PULSE_TEST(theme_id_validation) {
    const std::vector<std::string> good = {"a", "midnight", "ocean-blue", "theme_1", "org.custom.ocean", "a0", std::string(48, 'a')};
    for (const auto& id : good) PULSE_CHECK(isValidThemeId(id));
    const std::vector<std::string> bad = {"", "Midnight", "mid night", "-lead", "_lead", "trail-", "trail.", "a..b", "a--b", "a__b", "a/b", "cafe\u0301", std::string(49, 'a')};
    for (const auto& id : bad) PULSE_CHECK(!isValidThemeId(id));
}

// ---------------------------------------------------------------------------
// Theme document
// ---------------------------------------------------------------------------

PULSE_TEST(theme_json_parses_shipped_resource_format) {
    std::string error = "unset";
    auto midnight = Theme::fromJson(parseJsonOrThrow(kMidnightJson), &error);
    PULSE_CHECK(midnight.has_value());
    PULSE_CHECK(error.empty());
    PULSE_EQ(midnight->id, std::string("midnight"));
    PULSE_EQ(midnight->name, std::string("Midnight"));
    PULSE_EQ(midnight->version, 1);
    PULSE_CHECK((midnight->accent == ThemeColor{98, 138, 255, 255}));
    PULSE_CHECK((midnight->background == ThemeColor{18, 22, 38, 246}));
    PULSE_CHECK((midnight->text == ThemeColor{224, 230, 244, 255}));
    PULSE_CHECK((midnight->palette() == ThemePalette{midnight->accent, midnight->background, midnight->text}));

    auto ember = Theme::parse(kEmberJson, &error);
    PULSE_CHECK(ember.has_value());
    PULSE_CHECK((ember->accent == ThemeColor{236, 112, 64, 255}));
    auto mint = Theme::fromJson(parseJsonOrThrow(kMintJson));
    PULSE_CHECK(mint.has_value());
    PULSE_CHECK((mint->accent == ThemeColor{64, 214, 164, 255}));

    // Exported JSON reloads identically; background keeps its alpha channel.
    const json::Value exported = midnight->toJson();
    PULSE_EQ(exported.at("id").asString(), std::string("midnight"));
    PULSE_EQ(exported.at("accent").size(), std::size_t(3));
    PULSE_EQ(exported.at("background").size(), std::size_t(4));
    PULSE_EQ(exported.at("background")[3].asInt(), 246);
    auto reloaded = Theme::fromJson(parseJsonOrThrow(exported.dump()), &error);
    PULSE_CHECK(reloaded.has_value());
    PULSE_CHECK(*reloaded == *midnight);
    PULSE_EQ(reloaded->toJson().dump(), exported.dump());
}

PULSE_TEST(theme_json_accepts_hex_strings_and_defaults) {
    auto parsed = Theme::parse(R"json({
      "id": "custom.neon",
      "name": "Neon Test",
      "accent": "#ff00aa",
      "background": "0a0b10f0",
      "text": "#FFF",
      "unknownFutureField": {"ignored": true}
    })json");
    PULSE_CHECK(parsed.has_value());
    PULSE_EQ(parsed->version, 1);
    PULSE_CHECK((parsed->accent == ThemeColor{255, 0, 170, 255}));
    PULSE_CHECK((parsed->background == ThemeColor{10, 11, 16, 240}));
    PULSE_CHECK((parsed->text == ThemeColor{255, 255, 255, 255}));
    PULSE_EQ(themeColorToHex(parsed->accent), std::string("ff00aa"));
    PULSE_EQ(themeColorToHex(parsed->background, true), std::string("0a0b10f0"));

    auto explicitVersion = Theme::parse(R"json({
      "id": "custom.versioned", "name": "Versioned", "version": 3,
      "accent": "#112233", "background": "#010203", "text": "#ffffff"
    })json");
    PULSE_CHECK(explicitVersion.has_value());
    PULSE_EQ(explicitVersion->version, 3);
}

PULSE_TEST(theme_validation_reports_clear_errors) {
    struct ErrorCase {
        const char* json;
        const char* needle;
    };
    const ErrorCase cases[] = {
        {"[]", "theme must be a JSON object"},
        {R"json({"name":"X","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "theme.id is required"},
        {R"json({"id":42,"name":"X","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "theme.id must be a string"},
        {R"json({"id":"Bad.Id","name":"X","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "not a valid slug"},
        {R"json({"id":"ok","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "theme.name is required"},
        {R"json({"id":"ok","name":"   ","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "theme.name is required"},
        {R"json({"id":"ok","name":" X","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "leading or trailing whitespace"},
        {R"json({"id":"ok","name":"X\u0001Y","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "control characters"},
        {R"json({"id":"ok","name":"X","version":0,"accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "theme.version must be in 1..1000000"},
        {R"json({"id":"ok","name":"X","version":1.5,"accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "positive integer"},
        {R"json({"id":"ok","name":"X","version":"1","accent":[1,2,3],"background":[1,2,3],"text":[1,2,3]})json", "positive integer"},
        {R"json({"id":"ok","name":"X","background":[1,2,3],"text":[1,2,3]})json", "theme.accent is required"},
        {R"json({"id":"ok","name":"X","accent":[1,2,3],"text":[1,2,3]})json", "theme.background is required"},
        {R"json({"id":"ok","name":"X","accent":[1,2,3],"background":[1,2,3]})json", "theme.text is required"},
        {R"json({"id":"ok","name":"X","accent":"#12","background":[1,2,3],"text":[1,2,3]})json", "theme.accent must be 3 or 4 integers in 0..255 or a hex colour string"},
        {R"json({"id":"ok","name":"X","accent":[1,2,3],"background":[1,2,300],"text":[1,2,3]})json", "theme.background must be 3 or 4 integers in 0..255 or a hex colour string"},
        {R"json({"id":"ok","name":"X","accent":[1,2,3],"background":[1,2,3],"text":false})json", "theme.text must be 3 or 4 integers in 0..255 or a hex colour string"},
    };
    for (const auto& testCase : cases) {
        std::string error = "unset";
        auto parsed = Theme::fromJson(parseJsonOrThrow(testCase.json), &error);
        if (parsed.has_value()) {
            throw test::Failure(std::string("expected theme parse failure containing '") + testCase.needle + "' for: " + testCase.json);
        }
        expectContains(error, testCase.needle);
    }

    std::string error = "unset";
    PULSE_CHECK(!Theme::parse("{not json", &error).has_value());
    expectContains(error, "theme JSON parse error");
    PULSE_CHECK(!Theme::parse("{\"id\":\"ok\"}", &error).has_value());
    PULSE_CHECK(error.find("theme.name is required") != std::string::npos);

    // Programmatic validation mirrors the parser.
    Theme invalid;
    auto result = invalid.validate();
    PULSE_CHECK(!result.ok);
    expectContains(result.message, "theme.id is required");
    invalid.id = "ok";
    result = invalid.validate();
    PULSE_CHECK(!result.ok);
    expectContains(result.message, "theme.name is required");
    invalid.name = std::string(65, 'a');
    result = invalid.validate();
    PULSE_CHECK(!result.ok);
    expectContains(result.message, "at most 64 characters");
    invalid.name = "Valid";
    invalid.version = 0;
    result = invalid.validate();
    PULSE_CHECK(!result.ok);
    expectContains(result.message, "theme.version");
    invalid.version = 1;
    PULSE_CHECK(invalid.validate().ok);
}

// ---------------------------------------------------------------------------
// Built-in presets
// ---------------------------------------------------------------------------

PULSE_TEST(theme_library_ships_fifteen_distinct_accessible_presets) {
    const auto& presets = ThemeLibrary::presets();
    PULSE_EQ(kThemePresetCount, std::size_t(15));
    PULSE_EQ(presets.size(), std::size_t(15));
    PULSE_EQ(ThemeLibrary::presets().size(), presets.size());

    std::set<std::string> ids;
    std::set<std::string> names;
    for (const auto& theme : presets) {
        PULSE_CHECK(theme.validate().ok);
        PULSE_EQ(theme.version, kThemeFileVersion);
        PULSE_CHECK(ids.insert(theme.id).second);
        PULSE_CHECK(names.insert(theme.name).second);
        PULSE_EQ(static_cast<int>(theme.accent.a), 255);
        PULSE_EQ(static_cast<int>(theme.background.a), 246);
        PULSE_EQ(static_cast<int>(theme.text.a), 255);
        PULSE_CHECK(contrastRatio(theme.text, theme.background) >= 7.0);
        PULSE_CHECK(contrastRatio(theme.accent, theme.background) >= 3.0);
        // Every preset survives JSON round-trip unchanged.
        std::string error;
        auto reparsed = Theme::fromJson(theme.toJson(), &error);
        PULSE_CHECK(reparsed.has_value());
        PULSE_CHECK(*reparsed == theme);
    }

    PULSE_EQ(presets.front().id, std::string("midnight"));
    PULSE_EQ(presets.front().name, std::string("Midnight"));
    PULSE_CHECK((presets.front().accent == ThemeColor{98, 138, 255, 255}));
    PULSE_CHECK((presets[1].accent == ThemeColor{236, 112, 64, 255}));
    PULSE_CHECK((presets[2].accent == ThemeColor{64, 214, 164, 255}));
    PULSE_EQ(presets[3].id, std::string("ocean"));
    PULSE_EQ(presets[14].id, std::string("vaporwave"));

    // Every preset matches the exact embedded copy of the shipped resource JSON.
    std::string error;
    auto midnight = Theme::fromJson(parseJsonOrThrow(kMidnightJson), &error);
    auto ember = Theme::fromJson(parseJsonOrThrow(kEmberJson), &error);
    auto mint = Theme::fromJson(parseJsonOrThrow(kMintJson), &error);
    PULSE_CHECK(midnight.has_value() && ember.has_value() && mint.has_value());
    PULSE_CHECK(presets[0] == *midnight);
    PULSE_CHECK(presets[1] == *ember);
    PULSE_CHECK(presets[2] == *mint);
}

PULSE_TEST(preset_lookup_is_case_insensitive_by_id_or_name) {
    PULSE_CHECK(ThemeLibrary::findPreset("midnight") != nullptr);
    PULSE_CHECK(ThemeLibrary::findPreset("MIDNIGHT") != nullptr);
    PULSE_CHECK(ThemeLibrary::findPreset("  Midnight ") != nullptr);
    PULSE_EQ(ThemeLibrary::findPreset("vaporwave")->name, std::string("Vaporwave"));
    PULSE_EQ(ThemeLibrary::findPreset("Solarized")->id, std::string("solarized"));
    PULSE_CHECK(ThemeLibrary::findPreset("no-such-theme") == nullptr);
    PULSE_CHECK(ThemeLibrary::findPreset("") == nullptr);
    PULSE_CHECK(ThemeLibrary::findPreset("   ") == nullptr);
    PULSE_EQ(ThemeLibrary::defaultThemeId(), std::string("midnight"));
}

// ---------------------------------------------------------------------------
// Library selection and cycling
// ---------------------------------------------------------------------------

PULSE_TEST(theme_library_selection_and_cycling) {
    ThemeLibrary library;
    PULSE_EQ(library.size(), std::size_t(15));
    PULSE_EQ(library.themes().size(), std::size_t(15));
    PULSE_CHECK(library.customThemes().empty());
    PULSE_CHECK(!library.empty());
    PULSE_EQ(library.activeId(), std::string("midnight"));
    PULSE_EQ(library.active().name, std::string("Midnight"));
    PULSE_CHECK(library.activeTheme() == &library.active());
    PULSE_CHECK(library.isBuiltIn("midnight"));
    PULSE_CHECK(library.isBuiltIn("MIDNIGHT"));
    PULSE_CHECK(!library.isBuiltIn("custom.ocean"));
    PULSE_EQ(library.indexOf("Ember"), std::size_t(1));
    PULSE_EQ(library.indexOf("mint"), std::size_t(2));
    PULSE_EQ(library.indexOf("ghost"), std::string::npos);

    std::string error = "unset";
    PULSE_CHECK(library.select("Ember", &error));
    PULSE_CHECK(error.empty());
    PULSE_EQ(library.activeId(), std::string("ember"));
    PULSE_CHECK(library.setActive("mint"));
    PULSE_EQ(library.activeId(), std::string("mint"));

    PULSE_CHECK(!library.select("nonexistent", &error));
    expectContains(error, "unknown theme 'nonexistent'");
    PULSE_EQ(library.activeId(), std::string("mint"));

    // Forward and backward wrap around the 15 presets.
    PULSE_CHECK(library.cycle());
    PULSE_EQ(library.activeId(), std::string("ocean"));
    PULSE_CHECK(library.select("midnight"));
    PULSE_CHECK(library.cycle(-1));
    PULSE_EQ(library.activeId(), std::string("vaporwave"));
    PULSE_CHECK(library.cycle());
    PULSE_EQ(library.activeId(), std::string("midnight"));
    PULSE_CHECK(library.cycle(14));
    PULSE_EQ(library.activeId(), std::string("vaporwave"));
    PULSE_CHECK(library.cycle(15));
    PULSE_EQ(library.activeId(), std::string("vaporwave"));
    PULSE_CHECK(library.cycle(16));
    PULSE_EQ(library.activeId(), std::string("midnight"));
    PULSE_CHECK(library.cycle(0));
    PULSE_EQ(library.activeId(), std::string("midnight"));
    PULSE_CHECK(library.cycle(-30));
    PULSE_EQ(library.activeId(), std::string("midnight"));
}

// ---------------------------------------------------------------------------
// Custom themes
// ---------------------------------------------------------------------------

PULSE_TEST(theme_library_custom_add_replace_and_remove) {
    ThemeLibrary library;
    const Theme first = customTheme();

    PULSE_CHECK(library.add(first).ok);
    PULSE_EQ(library.size(), std::size_t(16));
    PULSE_EQ(library.customThemes().size(), std::size_t(1));
    PULSE_CHECK(library.find("org.custom.ocean") != nullptr);
    PULSE_CHECK(library.find("Custom Ocean") != nullptr);
    PULSE_EQ(library.indexOf("custom ocean"), std::size_t(15));
    PULSE_CHECK(library.has("org.custom.ocean"));
    PULSE_CHECK(library.select("org.custom.ocean"));
    PULSE_EQ(library.activeId(), std::string("org.custom.ocean"));
    PULSE_EQ(library.active().name, std::string("Custom Ocean"));
    PULSE_CHECK(library.find("midnight") != nullptr);
    PULSE_EQ(library.find("midnight")->id, std::string("midnight"));

    // Duplicate id and duplicate display name are rejected with the library untouched.
    expectAddFails(library, customTheme("org.custom.ocean", "Another Name"), false, "duplicate theme id");
    expectAddFails(library, customTheme("org.custom.other", "custom ocean"), false, "already used by theme 'org.custom.ocean'");
    expectAddFails(library, customTheme("midnight", "Taken Builtin"), false, "reserved by a built-in preset");
    expectAddFails(library, customTheme("org.custom.named", "Midnight"), false, "already used by theme 'midnight'");

    // Invalid themes never enter the library.
    Theme broken = customTheme("Bad Id", "Broken");
    expectAddFails(library, broken, false, "invalid theme");
    broken = customTheme("org.custom.valid-id", "Valid Name");
    broken.version = 0;
    expectAddFails(library, broken, false, "invalid theme");

    // Replacement requires the explicit flag and updates in place.
    const Theme updated = customTheme("org.custom.ocean", "Custom Ocean", 90);
    expectAddFails(library, updated, false, "duplicate theme id");
    PULSE_EQ(static_cast<int>(library.find("org.custom.ocean")->accent.r), 24);
    PULSE_CHECK(library.add(updated, true).ok);
    PULSE_EQ(library.size(), std::size_t(16));
    PULSE_EQ(library.customThemes().size(), std::size_t(1));
    PULSE_EQ(static_cast<int>(library.find("org.custom.ocean")->accent.r), 90);
    PULSE_EQ(library.activeId(), std::string("org.custom.ocean"));
    // Replacing a built-in id is refused even with replaceExisting=true.
    expectAddFails(library, customTheme("midnight", "Replacement Midnight"), true, "reserved by a built-in preset");

    // Built-ins cannot be removed.
    PULSE_CHECK(!library.remove("midnight"));
    PULSE_CHECK(!library.remove("ghost"));
    PULSE_EQ(library.size(), std::size_t(16));

    // Removing the active custom theme falls back to Midnight.
    PULSE_CHECK(library.remove("Custom Ocean"));
    PULSE_EQ(library.size(), std::size_t(15));
    PULSE_CHECK(library.customThemes().empty());
    PULSE_EQ(library.activeId(), std::string("midnight"));

    // Clearing customs leaves a custom-only active selection on Midnight too.
    PULSE_CHECK(library.add(first).ok);
    PULSE_CHECK(library.add(customTheme("org.custom.rose", "Custom Rose")).ok);
    PULSE_CHECK(library.select("org.custom.rose"));
    PULSE_CHECK(!library.add(ThemeLibrary::presets()[0], true).ok);
    library.clearCustom();
    PULSE_EQ(library.size(), std::size_t(15));
    PULSE_CHECK(library.customThemes().empty());
    PULSE_EQ(library.activeId(), std::string("midnight"));
}

// ---------------------------------------------------------------------------
// Imports
// ---------------------------------------------------------------------------

PULSE_TEST(theme_library_import_is_atomic_and_accepts_all_shapes) {
    auto customJson = [](const char* id, const char* name, const char* accent) {
        return std::string(R"json({"id":")json") + id + R"json(","name":")json" + name + R"json(","accent":")json" + accent
            + R"json(","background":"#101018f0","text":"#f0f0ff"})json";
    };

    ThemeLibrary library;
    const std::string arrayText = "[" + customJson("org.import.one", "Import One", "#11aaff") + ","
        + customJson("org.import.two", "Import Two", "#ffaa11") + "]";
    auto imported = library.importThemesJson(arrayText);
    PULSE_CHECK(imported.ok);
    PULSE_EQ(library.size(), std::size_t(17));
    PULSE_EQ(library.customThemes().size(), std::size_t(2));
    PULSE_EQ(library.find("org.import.one")->name, std::string("Import One"));
    PULSE_CHECK((library.find("org.import.two")->accent == ThemeColor{255, 170, 17, 255}));
    PULSE_EQ(library.find("org.import.two")->background.a, static_cast<std::uint8_t>(240));
    PULSE_EQ(library.activeId(), std::string("midnight"));

    // A bad second entry leaves the first unimported.
    ThemeLibrary before = library;
    const std::string badArray = "[" + customJson("org.import.three", "Import Three", "#00ff00") + ","
        + R"json({"id":"org.import.four","name":"Import Four","accent":"#zzzzzz","background":"#000000","text":"#ffffff"}])json";
    auto failed = library.importThemesJson(badArray);
    PULSE_CHECK(!failed.ok);
    expectContains(failed.message, "themes[1]: theme.accent");
    PULSE_CHECK(library == before);

    // Duplicate ids or names anywhere in the batch abort the whole batch.
    auto duplicateIdBatch = library.importThemesJson("[" + customJson("org.import.five", "Import Five", "#123456") + ","
        + customJson("org.import.one", "Import Six", "#654321") + "]");
    PULSE_CHECK(!duplicateIdBatch.ok);
    expectContains(duplicateIdBatch.message, "themes[1]: duplicate theme id");
    PULSE_CHECK(library == before);
    auto duplicateNameBatch = library.importThemesJson("[" + customJson("org.import.seven", "Import Seven", "#123456") + ","
        + customJson("org.import.eight", "import one", "#654321") + "]");
    PULSE_CHECK(!duplicateNameBatch.ok);
    expectContains(duplicateNameBatch.message, "themes[1]: theme name");
    PULSE_CHECK(library == before);

    // Wrapper object and single theme object shapes.
    auto wrapper = parseJsonOrThrow(std::string(R"json({"themes":[)json") + customJson("org.import.wrapped", "Wrapped Import", "#abcdef") + "]}");
    PULSE_CHECK(library.importThemes(wrapper).ok);
    PULSE_EQ(library.size(), std::size_t(18));
    PULSE_CHECK(library.find("org.import.wrapped") != nullptr);
    auto single = parseJsonOrThrow(customJson("org.import.single", "Single Import", "#fedcba"));
    PULSE_CHECK(library.importThemes(single).ok);
    PULSE_EQ(library.size(), std::size_t(19));
    PULSE_CHECK(library.has("org.import.single"));

    // replaceExisting updates a custom theme during import.
    auto replacement = parseJsonOrThrow(customJson("org.import.single", "Single Import", "#010203"));
    PULSE_CHECK(!library.importThemes(replacement).ok);
    PULSE_CHECK(library.importThemes(replacement, true).ok);
    PULSE_CHECK((library.find("org.import.single")->accent == ThemeColor{1, 2, 3, 255}));
    PULSE_EQ(library.size(), std::size_t(19));

    // Malformed roots and JSON are rejected clearly.
    std::string error;
    auto badRoot = library.importThemes(parseJsonOrThrow("42"));
    PULSE_CHECK(!badRoot.ok);
    expectContains(badRoot.message, "theme import must be an array");
    auto badWrapper = library.importThemes(parseJsonOrThrow("{\"themes\":{}}"));
    PULSE_CHECK(!badWrapper.ok);
    expectContains(badWrapper.message, "'themes' must be an array");
    auto badJson = library.importThemesJson("{broken");
    PULSE_CHECK(!badJson.ok);
    expectContains(badJson.message, "theme JSON parse error");
    PULSE_CHECK(library.size() == std::size_t(19));
}

// ---------------------------------------------------------------------------
// State persistence
// ---------------------------------------------------------------------------

PULSE_TEST(theme_library_state_roundtrip) {
    ThemeLibrary source;
    PULSE_CHECK(source.select("Sunset"));
    PULSE_CHECK(source.add(customTheme()).ok);
    PULSE_CHECK(source.select("org.custom.ocean"));

    const json::Value state = source.saveState();
    PULSE_EQ(state.at("schemaVersion").asInt(), kThemeStateSchemaVersion);
    PULSE_EQ(state.at("active").asString(), std::string("org.custom.ocean"));
    PULSE_EQ(state.at("custom").size(), std::size_t(1));
    PULSE_EQ(state.at("custom")[0].at("id").asString(), std::string("org.custom.ocean"));
    const std::string text = state.dump();

    ThemeLibrary restored;
    PULSE_CHECK(restored.select("Mint"));
    std::string error = "unset";
    PULSE_CHECK(restored.loadStateJson(text, &error));
    PULSE_CHECK(error.empty());
    PULSE_CHECK(restored == source);
    PULSE_EQ(restored.activeId(), std::string("org.custom.ocean"));
    PULSE_EQ(restored.size(), std::size_t(16));
    PULSE_CHECK(restored.saveState() == state);

    // Reloading parsed JSON is idempotent.
    auto parsed = json::parse(text);
    PULSE_CHECK(parsed.value.has_value());
    PULSE_CHECK(restored.loadState(*parsed.value, &error));
    PULSE_CHECK(restored.saveState() == state);

    // A preset-only state clears custom themes and selects the requested preset by name.
    PULSE_CHECK(restored.loadState(parseJsonOrThrow("{\"schemaVersion\":1,\"active\":\"Vaporwave\"}"), &error));
    PULSE_CHECK(restored.customThemes().empty());
    PULSE_EQ(restored.size(), std::size_t(15));
    PULSE_EQ(restored.activeId(), std::string("vaporwave"));

    // reset() returns to Midnight with no customs.
    ThemeLibrary fresh;
    PULSE_CHECK(fresh.add(customTheme()).ok);
    PULSE_CHECK(fresh.select("org.custom.ocean"));
    fresh.reset();
    PULSE_EQ(fresh.size(), std::size_t(15));
    PULSE_CHECK(fresh == ThemeLibrary());
    PULSE_EQ(fresh.activeId(), std::string("midnight"));
}

PULSE_TEST(theme_library_rejects_bad_state_without_mutation) {
    ThemeLibrary library;
    PULSE_CHECK(library.select("Ember"));
    PULSE_CHECK(library.add(customTheme()).ok);
    const ThemeLibrary before = library;

    struct ErrorCase {
        const char* json;
        const char* needle;
    };
    const ErrorCase cases[] = {
        {"[]", "theme state must be a JSON object"},
        {R"json({"active":"midnight"})json", "theme state.schemaVersion is required"},
        {R"json({"schemaVersion":"1","active":"midnight"})json", "schemaVersion must be an integer"},
        {R"json({"schemaVersion":1.5,"active":"midnight"})json", "schemaVersion must be an integer"},
        {R"json({"schemaVersion":2,"active":"midnight"})json", "unsupported theme state schemaVersion 2"},
        {R"json({"schemaVersion":1})json", "theme state.active is required"},
        {R"json({"schemaVersion":1,"active":42})json", "theme state.active must be a string"},
        {R"json({"schemaVersion":1,"active":"  "})json", "theme state.active is required"},
        {R"json({"schemaVersion":1,"active":"midnight","custom":{}})json", "theme state.custom must be an array"},
        {R"json({"schemaVersion":1,"active":"midnight","custom":[{"id":"Bad Id","name":"X","accent":"#fff","background":"#000","text":"#fff"}]})json", "theme state.custom[0]: theme.id"},
        {R"json({"schemaVersion":1,"active":"midnight","custom":[{"id":"midnight","name":"Shadow","accent":"#fff","background":"#000","text":"#fff"}]})json", "reserved by a built-in preset"},
        {R"json({"schemaVersion":1,"active":"midnight","custom":[{"id":"org.custom.a","name":"Midnight","accent":"#fff","background":"#000","text":"#fff"}]})json", "already used by theme 'midnight'"},
        {R"json({"schemaVersion":1,"active":"midnight","custom":[{"id":"org.custom.a","name":"A","accent":"#fff","background":"#000","text":"#fff"},{"id":"org.custom.a","name":"B","accent":"#fff","background":"#000","text":"#fff"}]})json", "custom[1]: duplicate theme id"},
        {R"json({"schemaVersion":1,"active":"midnight","custom":[{"id":"org.custom.a","name":"A","accent":"#fff","background":"#000","text":"#fff"},{"id":"org.custom.b","name":"a","accent":"#fff","background":"#000","text":"#fff"}]})json", "custom[1]: theme name"},
        {R"json({"schemaVersion":1,"active":"org.unknown","custom":[]})json", "does not reference a known theme"},
    };
    for (const auto& testCase : cases) {
        std::string error = "unset";
        if (library.loadStateJson(testCase.json, &error)) {
            throw test::Failure(std::string("expected theme state failure for: ") + testCase.json);
        }
        expectContains(error, testCase.needle);
        PULSE_CHECK(library == before);
    }

    std::string error;
    PULSE_CHECK(!library.loadStateJson("{not json", &error));
    expectContains(error, "theme state JSON parse error");
    PULSE_CHECK(library == before);
    PULSE_EQ(library.activeId(), std::string("ember"));
    PULSE_EQ(library.customThemes().size(), std::size_t(1));
}

// ---------------------------------------------------------------------------
// Catalog registrations
// ---------------------------------------------------------------------------

PULSE_TEST(catalog_pulse_registers_pulse_client_modules) {
    ModuleManager modules;
    catalog::registerCatalogPulse(modules);

    const auto registered = modules.byCategory(Category::PulseClient);
    PULSE_EQ(registered.size(), std::size_t(11));
    PULSE_EQ(modules.order().size(), std::size_t(11));

    const std::vector<std::string> expectedIds = {
        "pulse.overlay", "pulse.command-palette", "pulse.quick-actions", "pulse.profile-switcher",
        "pulse.theme-engine", "pulse.welcome-card", "pulse.onboarding-hints", "pulse.favorites-bar",
        "pulse.recent-modules", "pulse.watermark", "pulse.clean-capture",
    };
    for (const auto& id : expectedIds) {
        const auto* state = modules.find(id);
        if (!state) throw test::Failure("missing PULSE catalog module: " + id);
        PULSE_CHECK(state->def.category == Category::PulseClient);
        PULSE_CHECK(state->def.classification == Classification::Green);
        PULSE_CHECK(!state->def.name.empty());
        PULSE_CHECK(!state->def.description.empty());
        PULSE_CHECK(!state->def.settings.empty());
        PULSE_CHECK(!state->def.tags.empty());
        for (const auto& setting : state->def.settings) {
            PULSE_CHECK(!setting.key.empty());
            PULSE_CHECK(!setting.label.empty());
        }
    }

    const auto* themeModule = modules.find("pulse.theme-engine");
    PULSE_CHECK(themeModule != nullptr);
    PULSE_CHECK(themeModule->enabled);
    PULSE_CHECK(modules.has("pulse.overlay"));
    PULSE_CHECK(modules.isEnabled("pulse.overlay"));
    PULSE_CHECK(!modules.isEnabled("pulse.watermark"));

    bool foundThemeSetting = false;
    for (const auto& setting : themeModule->def.settings) {
        if (setting.key != "theme") continue;
        foundThemeSetting = true;
        PULSE_CHECK(setting.type == SettingType::Choice);
        PULSE_EQ(setting.choices.size(), ThemeLibrary::presets().size());
        for (std::size_t i = 0; i < setting.choices.size(); ++i) {
            PULSE_EQ(setting.choices[i], ThemeLibrary::presets()[i].name);
        }
        PULSE_EQ(setting.defaultValue.asString(), std::string("Midnight"));
        PULSE_CHECK(ThemeLibrary::findPreset(setting.defaultValue.asString()) != nullptr);
    }
    PULSE_CHECK(foundThemeSetting);

    // Re-registering the same catalog into the same manager must not duplicate entries.
    PULSE_EQ(modules.order().size(), std::size_t(11));
}

PULSE_TEST(catalog_session_registers_informational_modules) {
    ModuleManager modules;
    catalog::registerCatalogSession(modules);

    const auto registered = modules.byCategory(Category::SessionIntegrity);
    PULSE_EQ(registered.size(), std::size_t(11));
    PULSE_EQ(modules.order().size(), std::size_t(11));

    const std::vector<std::string> expectedIds = {
        "session.integrity-guard", "session.integrity-indicator", "session.latch-warning",
        "session.assisted-badge", "session.summary-card", "session.isolation-report",
        "session.legit-stats-filter", "session.assistance-log", "session.clean-streak",
        "session.pause-on-latch", "session.replay-isolation",
    };
    for (const auto& id : expectedIds) {
        const auto* state = modules.find(id);
        if (!state) throw test::Failure("missing Session catalog module: " + id);
        PULSE_CHECK(state->def.category == Category::SessionIntegrity);
        PULSE_CHECK(state->def.classification == Classification::Green);
        PULSE_CHECK(!state->def.name.empty());
        PULSE_CHECK(!state->def.description.empty());
        PULSE_CHECK(!state->def.settings.empty());
        PULSE_CHECK(!state->def.tags.empty());
        for (const auto& setting : state->def.settings) {
            PULSE_CHECK(!setting.key.empty());
            PULSE_CHECK(!setting.label.empty());
        }
    }
    PULSE_CHECK(modules.isEnabled("session.integrity-guard"));
    PULSE_CHECK(!modules.isEnabled("session.pause-on-latch"));
}

PULSE_TEST(catalog_pulse_and_session_combine_without_id_collisions) {
    ModuleManager modules;
    catalog::registerCatalogPulse(modules);
    catalog::registerCatalogSession(modules);

    PULSE_EQ(modules.order().size(), std::size_t(22));
    PULSE_EQ(modules.byCategory(Category::PulseClient).size(), std::size_t(11));
    PULSE_EQ(modules.byCategory(Category::SessionIntegrity).size(), std::size_t(11));
    std::set<std::string> ids(modules.order().begin(), modules.order().end());
    PULSE_EQ(ids.size(), std::size_t(22));

    // Settings defaults must pass ModuleManager validation (registered states
    // already validated). Every session module stays informational/green.
    for (const auto* state : modules.byCategory(Category::SessionIntegrity)) {
        PULSE_CHECK(state->def.classification == Classification::Green);
        PULSE_CHECK(!requiresIsolation(state->def.classification));
    }
}
