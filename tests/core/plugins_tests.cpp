#include "TestHarness.hpp"

#include "core/Modules.hpp"
#include "plugins/BuiltinExtensions.hpp"
#include "plugins/PluginManager.hpp"

#include <algorithm>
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

#define EXPECT_FAIL(result, needle) \
    do { \
        const auto& pulseResult = (result); \
        PULSE_CHECK(!pulseResult.ok); \
        expectContains(pulseResult.message, (needle)); \
    } while (false)

PluginDependency dependency(std::string id, std::string constraint = "*") {
    PluginDependency dep;
    dep.id = std::move(id);
    auto parsed = VersionConstraint::parse(constraint);
    PULSE_CHECK(parsed.has_value());
    dep.constraint = *parsed;
    return dep;
}

PluginManifest makeManifest(std::string id, std::string version = "1.0.0") {
    PluginManifest manifest;
    manifest.id = std::move(id);
    manifest.name = "Test Plugin";
    auto parsed = SemVer::parse(version);
    PULSE_CHECK(parsed.has_value());
    manifest.version = *parsed;
    manifest.apiVersion = kPluginApiVersion;
    manifest.description = "Test manifest";
    manifest.author = "PULSE Tests";
    manifest.clientVersion = *VersionConstraint::parse(">=0.1.0");
    manifest.entry.type = "declarative";
    manifest.entry.path = "plugins/test/entry.json";
    return manifest;
}

ExtensionDescriptor makeExtension(ExtensionKind kind, std::string key, std::string name = "Test Extension") {
    ExtensionDescriptor descriptor;
    descriptor.kind = kind;
    descriptor.key = std::move(key);
    descriptor.displayName = std::move(name);
    return descriptor;
}

const char* kValidManifestText = R"JSON({
  "id": "org.example.theme",
  "name": "Example Theme",
  "version": "1.2.3",
  "apiVersion": 1,
  "description": "A declarative theme example",
  "author": "Example Author",
  "clientVersion": ">=0.1.0",
  "geodeVersion": ">=6.2.1",
  "gameVersion": ">=2.2091.0",
  "dependencies": [
    {"id": "org.example.base", "version": "^1.0.0"},
    "org.example.util"
  ],
  "permissions": ["ui.theme", "storage.read"],
  "entry": {"type": "declarative", "path": "plugins/example/theme.json"},
  "extensions": [
    {"kind": "theme", "key": "org.example.theme.palette", "displayName": "Palette", "schemaVersion": 1, "payload": {"accent": "#37F2C8"}}
  ]
})JSON";

} // namespace

// ---------------------------------------------------------------------------
// SemVer and constraints
// ---------------------------------------------------------------------------

PULSE_TEST(semver_parse_compare_and_format) {
    auto version = SemVer::parse("1.2.3");
    PULSE_CHECK(version.has_value());
    PULSE_EQ(version->major, 1);
    PULSE_EQ(version->minor, 2);
    PULSE_EQ(version->patch, 3);
    PULSE_EQ(version->toString(), std::string("1.2.3"));
    PULSE_CHECK(SemVer::parse("0.0.0").has_value());
    PULSE_CHECK(SemVer::parse("10.20.30").has_value());
    PULSE_CHECK(SemVer::parse("2147483647.0.0").has_value());

    const char* invalid[] = {
        "", "1", "1.2", "1.2.3.4", "1.2.3-rc.1", "1.2.3+meta", "v1.2.3", "01.2.3", "1.02.3", "1.2.03",
        "1.2.x", "-1.2.3", "1.2.3 ", " 1.2.3", "1..2", "1.2.", ".1.2.3", "2147483648.0.0", "1,2,3"
    };
    for (const char* text : invalid) {
        PULSE_CHECK(!SemVer::parse(text).has_value());
    }

    PULSE_CHECK((SemVer{1, 2, 3} == SemVer{1, 2, 3}));
    PULSE_CHECK((SemVer{1, 2, 3} != SemVer{1, 2, 4}));
    PULSE_CHECK((SemVer{1, 2, 3} < SemVer{1, 2, 4}));
    PULSE_CHECK((SemVer{1, 2, 3} < SemVer{1, 3, 0}));
    PULSE_CHECK((SemVer{1, 2, 3} < SemVer{2, 0, 0}));
    PULSE_CHECK((SemVer{2, 0, 0} > SemVer{1, 9, 9}));
    PULSE_CHECK((SemVer{1, 2, 3} <= SemVer{1, 2, 3}));
    PULSE_CHECK((SemVer{1, 2, 3} >= SemVer{1, 2, 3}));
}

PULSE_TEST(version_constraint_parse_and_match) {
    auto any = VersionConstraint::parse("*");
    PULSE_CHECK(any.has_value());
    PULSE_CHECK(any->isAny());
    PULSE_CHECK(any->matches(SemVer{0, 0, 0}));
    PULSE_CHECK(any->matches(SemVer{99, 1, 2}));
    PULSE_EQ(any->toString(), std::string("*"));

    auto exact = VersionConstraint::parse(" 1.2.3 ");
    PULSE_CHECK(exact.has_value());
    PULSE_CHECK(exact->matches(SemVer{1, 2, 3}));
    PULSE_CHECK(!exact->matches(SemVer{1, 2, 4}));
    auto equals = VersionConstraint::parse("= 1.2.3");
    PULSE_CHECK(equals.has_value());
    PULSE_CHECK(*equals == *exact);

    auto ge = VersionConstraint::parse(">=1.2.0");
    PULSE_CHECK(ge.has_value());
    PULSE_CHECK(ge->matches(SemVer{1, 2, 0}));
    PULSE_CHECK(ge->matches(SemVer{1, 9, 9}));
    PULSE_CHECK(ge->matches(SemVer{2, 0, 0}));
    PULSE_CHECK(!ge->matches(SemVer{1, 1, 9}));

    auto gt = VersionConstraint::parse(">1.2.0");
    PULSE_CHECK(gt.has_value());
    PULSE_CHECK(!gt->matches(SemVer{1, 2, 0}));
    PULSE_CHECK(gt->matches(SemVer{1, 2, 1}));

    auto le = VersionConstraint::parse("<=1.2.0");
    PULSE_CHECK(le.has_value());
    PULSE_CHECK(le->matches(SemVer{1, 2, 0}));
    PULSE_CHECK(le->matches(SemVer{1, 0, 0}));
    PULSE_CHECK(!le->matches(SemVer{1, 2, 1}));

    auto lt = VersionConstraint::parse("<1.2.0");
    PULSE_CHECK(lt.has_value());
    PULSE_CHECK(lt->matches(SemVer{1, 1, 9}));
    PULSE_CHECK(!lt->matches(SemVer{1, 2, 0}));

    // Caret: same major, at least the given version, including for major 0.
    auto caret = VersionConstraint::parse("^1.2.0");
    PULSE_CHECK(caret.has_value());
    PULSE_CHECK(caret->matches(SemVer{1, 2, 0}));
    PULSE_CHECK(caret->matches(SemVer{1, 9, 7}));
    PULSE_CHECK(!caret->matches(SemVer{1, 1, 9}));
    PULSE_CHECK(!caret->matches(SemVer{2, 0, 0}));
    auto caretZero = VersionConstraint::parse("^0.2.3");
    PULSE_CHECK(caretZero.has_value());
    PULSE_CHECK(caretZero->matches(SemVer{0, 2, 3}));
    PULSE_CHECK(caretZero->matches(SemVer{0, 9, 0}));
    PULSE_CHECK(!caretZero->matches(SemVer{0, 2, 2}));
    PULSE_CHECK(!caretZero->matches(SemVer{1, 0, 0}));

    // Tilde: same major and minor, at least the given version.
    auto tilde = VersionConstraint::parse("~1.2.0");
    PULSE_CHECK(tilde.has_value());
    PULSE_CHECK(tilde->matches(SemVer{1, 2, 0}));
    PULSE_CHECK(tilde->matches(SemVer{1, 2, 9}));
    PULSE_CHECK(!tilde->matches(SemVer{1, 3, 0}));
    PULSE_CHECK(!tilde->matches(SemVer{1, 1, 9}));

    for (std::string_view text : {"", "1.2", ">=", ">>1.2.3", "^1.2", "1.2.3 extra", "==1.2.3", "~x", "1.2.3.4", "~>1.2.3"}) {
        PULSE_CHECK(!VersionConstraint::parse(text).has_value());
    }

    for (const auto& constraint : {*any, *exact, *ge, *gt, *le, *lt, *caret, *tilde}) {
        auto reparsed = VersionConstraint::parse(constraint.toString());
        PULSE_CHECK(reparsed.has_value());
        PULSE_CHECK(*reparsed == constraint);
    }
}

PULSE_TEST(extension_kind_names_are_canonical_and_forgiving) {
    PULSE_EQ(extensionKindName(ExtensionKind::Module), std::string_view("module"));
    PULSE_EQ(extensionKindName(ExtensionKind::EditorTool), std::string_view("editor-tool"));
    PULSE_EQ(extensionKindName(ExtensionKind::PracticeChallenge), std::string_view("practice-challenge"));
    PULSE_EQ(extensionKindName(ExtensionKind::ReplayAnalyzer), std::string_view("replay-analyzer"));
    PULSE_EQ(extensionKindName(ExtensionKind::StatisticsProvider), std::string_view("statistics-provider"));
    PULSE_EQ(extensionKindName(ExtensionKind::UiComponent), std::string_view("ui-component"));

    PULSE_CHECK(extensionKindFromString("module") == ExtensionKind::Module);
    PULSE_CHECK(extensionKindFromString("Category") == ExtensionKind::Category);
    PULSE_CHECK(extensionKindFromString("LABEL") == ExtensionKind::Label);
    PULSE_CHECK(extensionKindFromString("theme") == ExtensionKind::Theme);
    PULSE_CHECK(extensionKindFromString("editor-tool") == ExtensionKind::EditorTool);
    PULSE_CHECK(extensionKindFromString("EditorTool") == ExtensionKind::EditorTool);
    PULSE_CHECK(extensionKindFromString("practice_challenge") == ExtensionKind::PracticeChallenge);
    PULSE_CHECK(extensionKindFromString("replay-analyzer") == ExtensionKind::ReplayAnalyzer);
    PULSE_CHECK(extensionKindFromString("statisticsProvider") == ExtensionKind::StatisticsProvider);
    PULSE_CHECK(extensionKindFromString("ui-component") == ExtensionKind::UiComponent);
    PULSE_CHECK(!extensionKindFromString("bogus").has_value());
    PULSE_CHECK(!extensionKindFromString("").has_value());
}

// ---------------------------------------------------------------------------
// Manifest parsing and validation
// ---------------------------------------------------------------------------

PULSE_TEST(manifest_parse_full_document_and_roundtrip) {
    auto parsed = parseJsonOrThrow(kValidManifestText);
    std::string error;
    auto manifest = PluginManifest::fromJson(parsed, &error);
    PULSE_CHECK(manifest.has_value());
    PULSE_CHECK(error.empty());
    PULSE_EQ(manifest->id, std::string("org.example.theme"));
    PULSE_EQ(manifest->name, std::string("Example Theme"));
    PULSE_EQ(manifest->version.toString(), std::string("1.2.3"));
    PULSE_EQ(manifest->apiVersion, kPluginApiVersion);
    PULSE_EQ(manifest->author, std::string("Example Author"));
    PULSE_CHECK(manifest->clientVersion == *VersionConstraint::parse(">=0.1.0"));
    PULSE_CHECK(manifest->geodeVersion == *VersionConstraint::parse(">=6.2.1"));
    PULSE_CHECK(manifest->gameVersion == *VersionConstraint::parse(">=2.2091.0"));
    PULSE_EQ(manifest->dependencies.size(), std::size_t(2));
    PULSE_EQ(manifest->dependencies[0].id, std::string("org.example.base"));
    PULSE_CHECK(manifest->dependencies[0].constraint.op == ConstraintOperator::Caret);
    PULSE_EQ(manifest->dependencies[1].id, std::string("org.example.util"));
    PULSE_CHECK(manifest->dependencies[1].constraint.isAny());
    PULSE_EQ(manifest->permissions.size(), std::size_t(2));
    PULSE_EQ(manifest->entry.path, std::string("plugins/example/theme.json"));
    PULSE_EQ(manifest->extensions.size(), std::size_t(1));
    PULSE_CHECK(manifest->extensions[0].kind == ExtensionKind::Theme);
    PULSE_EQ(manifest->extensions[0].key, std::string("org.example.theme.palette"));
    PULSE_EQ(manifest->extensions[0].payload.at("accent").asString(), std::string("#37F2C8"));

    const std::string firstDump = manifest->toJson().dump();
    auto reparsed = PluginManifest::fromJson(parseJsonOrThrow(firstDump), &error);
    PULSE_CHECK(reparsed.has_value());
    PULSE_EQ(reparsed->toJson().dump(), firstDump);
    PULSE_EQ(reparsed->toJson().at("extensions")[0].at("kind").asString(), std::string("theme"));

    // String shorthand for entry and dependency objects with "constraint".
    auto shorthand = parseJsonOrThrow(R"({
        "id": "org.example.short",
        "name": "Short",
        "version": "0.1.0",
        "apiVersion": 1,
        "author": "Tester",
        "dependencies": [{"id": "org.example.base", "constraint": "~1.2.0"}],
        "entry": "plugins/short/main.json"
    })");
    auto shortManifest = PluginManifest::fromJson(shorthand, &error);
    PULSE_CHECK(shortManifest.has_value());
    PULSE_EQ(shortManifest->entry.type, std::string("declarative"));
    PULSE_EQ(shortManifest->entry.path, std::string("plugins/short/main.json"));
    PULSE_CHECK(shortManifest->dependencies[0].constraint == *VersionConstraint::parse("~1.2.0"));
    PULSE_CHECK(shortManifest->clientVersion.isAny());
}

PULSE_TEST(manifest_validation_reports_clear_errors) {
    struct ErrorCase {
        const char* json;
        const char* needle;
    };
    const ErrorCase cases[] = {
        {R"({"name":"x","version":"1.0.0","apiVersion":1,"author":"a"})", "manifest.id is required"},
        {R"({"id":"nodot","name":"x","version":"1.0.0","apiVersion":1,"author":"a"})", "not a valid reverse-DNS id"},
        {R"({"id":"Org.Example","name":"x","version":"1.0.0","apiVersion":1,"author":"a"})", "not a valid reverse-DNS id"},
        {R"({"id":"org..example","name":"x","version":"1.0.0","apiVersion":1,"author":"a"})", "not a valid reverse-DNS id"},
        {R"({"id":"org.example","version":"1.0.0","apiVersion":1,"author":"a"})", "manifest.name is required"},
        {R"({"id":"org.example","name":"x","apiVersion":1,"author":"a"})", "manifest.version is required"},
        {R"({"id":"org.example","name":"x","version":"1.2","apiVersion":1,"author":"a"})", "not valid semver"},
        {R"({"id":"org.example","name":"x","version":"0.0.0","apiVersion":1,"author":"a"})", "greater than 0.0.0"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","author":"a"})", "manifest.apiVersion is required"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":2,"author":"a"})", "apiVersion 2 is not supported"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":"1","author":"a"})", "apiVersion must be an integer"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1})", "manifest.author is required"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","clientVersion":"=>1.0.0"})", "not a valid version constraint"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","dependencies":{}})", "dependencies must be an array"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","dependencies":[{"version":"*"}]})", "dependencies[0].id is required"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","dependencies":[{"id":"org.example","version":"*"}]})", "cannot depend on itself"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","dependencies":[{"id":"org.dep","version":"*"},{"id":"org.dep","version":"^1.0.0"}]})", "duplicate dependency"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","dependencies":[{"id":"org.dep","version":"bad"}]})", "not a valid version constraint"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","permissions":["Bad Permission"]})", "invalid permission"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","permissions":["ui.theme","ui.theme"]})", "duplicate permission"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","entry":{"type":"native","path":"x.json"}})", "declarative plugins only"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","entry":{"type":"declarative","path":"../escape.json"}})", "must not contain '..'"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","entry":{"type":"declarative","path":"/abs.json"}})", "relative path"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","entry":{"type":"declarative","path":"bin/mod.dll"}})", "native binary"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","extensions":[{"kind":"bogus","key":"org.example.k","displayName":"K"}]})", "is not supported"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","extensions":[{"kind":"theme","key":"org.example.k","displayName":"K","schemaVersion":2}]})", "unsupported schemaVersion 2"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","extensions":[{"kind":"theme","key":"org.example.k"}]})", "displayName is required"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","extensions":[{"kind":"theme","key":"Bad Key","displayName":"K"}]})", "extension.key"},
        {R"({"id":"org.example","name":"x","version":"1.0.0","apiVersion":1,"author":"a","extensions":[{"kind":"theme","key":"org.example.k","displayName":"K"},{"kind":"label","key":"org.example.k","displayName":"L"}]})", "duplicate extension key"},
    };

    for (const auto& testCase : cases) {
        auto parsed = parseJsonOrThrow(testCase.json);
        std::string error;
        auto manifest = PluginManifest::fromJson(parsed, &error);
        if (manifest.has_value()) {
            throw test::Failure(std::string("expected manifest failure containing '") + testCase.needle + "' for: " + testCase.json);
        }
        expectContains(error, testCase.needle);
    }

    std::string error;
    PULSE_CHECK(!PluginManifest::fromJson(json::Value::array(), &error).has_value());
    expectContains(error, "must be a JSON object");

    // Programmatic validation of the same invariants.
    PluginManifest blank;
    EXPECT_FAIL(blank.validate(), "manifest.id is required");
    auto withSelfDependency = makeManifest("org.example.self");
    withSelfDependency.dependencies.push_back(dependency("org.example.self", "*"));
    EXPECT_FAIL(withSelfDependency.validate(), "cannot depend on itself");
    auto duplicateExtensions = makeManifest("org.example.dupext");
    duplicateExtensions.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.example.dupext.a"));
    duplicateExtensions.extensions.push_back(makeExtension(ExtensionKind::Label, "org.example.dupext.a", "Again"));
    EXPECT_FAIL(duplicateExtensions.validate(), "duplicate extension key");
    auto nativeEntry = makeManifest("org.example.native");
    nativeEntry.entry.type = "native";
    EXPECT_FAIL(nativeEntry.validate(), "declarative plugins only");
    EXPECT_FAIL(validateExtensionDescriptor(makeExtension(ExtensionKind::Theme, "Bad Key", "Bad")), "extension.key");
    PULSE_CHECK(validateExtensionDescriptor(makeExtension(ExtensionKind::Theme, "org.example.bad", "Bad")).ok);
    auto wrongSchema = makeExtension(ExtensionKind::Theme, "org.example.schema", "Schema");
    wrongSchema.schemaVersion = 99;
    EXPECT_FAIL(validateExtensionDescriptor(wrongSchema), "unsupported schemaVersion 99");
    PULSE_CHECK(isValidPluginId("org.example.plugin-1"));
    PULSE_CHECK(!isValidPluginId("org"));
    PULSE_CHECK(!isValidPluginId("org.-bad"));
    PULSE_CHECK(!isValidExtensionKey("BadKey"));
    PULSE_CHECK(isValidPermission("ui.theme"));
    PULSE_CHECK(isKnownPermission("replay.read"));
    PULSE_CHECK(!isKnownPermission("custom.permission"));
    PULSE_CHECK(isValidPermission("custom.permission"));
}

PULSE_TEST(manifest_compatibility_against_runtime_versions) {
    auto parsed = parseJsonOrThrow(kValidManifestText);
    auto manifest = PluginManifest::fromJson(parsed);
    PULSE_CHECK(manifest.has_value());

    RuntimeEnvironment defaults;
    PULSE_CHECK((defaults.clientVersion == SemVer{0, 1, 0}));
    PULSE_CHECK(!defaults.geodeVersion.has_value());
    PULSE_CHECK(!defaults.gameVersion.has_value());
    auto unknownRuntime = manifest->checkCompatibility(defaults);
    EXPECT_FAIL(unknownRuntime, "requires Geode >=6.2.1");
    expectContains(unknownRuntime.message, "Geode version is unknown");
    expectContains(unknownRuntime.message, "requires game >=2.2091.0");
    expectContains(unknownRuntime.message, "game version is unknown");

    RuntimeEnvironment current;
    current.geodeVersion = SemVer{6, 2, 1};
    current.gameVersion = SemVer{2, 2091, 0};
    PULSE_CHECK(manifest->checkCompatibility(current).ok);

    RuntimeEnvironment newer;
    newer.geodeVersion = SemVer{6, 3, 0};
    newer.gameVersion = SemVer{2, 2092, 1};
    PULSE_CHECK(manifest->checkCompatibility(newer).ok);

    RuntimeEnvironment outdated;
    outdated.geodeVersion = SemVer{6, 1, 0};
    outdated.gameVersion = SemVer{2, 2000, 0};
    auto mismatch = manifest->checkCompatibility(outdated);
    EXPECT_FAIL(mismatch, "requires Geode >=6.2.1 but runtime Geode is 6.1.0");
    expectContains(mismatch.message, "requires game >=2.2091.0 but runtime game is 2.2000.0");

    auto clientRequirement = makeManifest("org.example.client", "1.0.0");
    clientRequirement.clientVersion = *VersionConstraint::parse(">=0.2.0");
    EXPECT_FAIL(clientRequirement.checkCompatibility(defaults), "requires client >=0.2.0 but runtime client is 0.1.0");
    clientRequirement.clientVersion = *VersionConstraint::parse("^0.1.0");
    PULSE_CHECK(clientRequirement.checkCompatibility(defaults).ok);
    // Caret only pins the major component, including for major 0.
    clientRequirement.clientVersion = *VersionConstraint::parse("^0.0.1");
    PULSE_CHECK(clientRequirement.checkCompatibility(defaults).ok);
    clientRequirement.clientVersion = *VersionConstraint::parse("~0.2.0");
    EXPECT_FAIL(clientRequirement.checkCompatibility(defaults), "requires client ~0.2.0");

    auto wrongApi = makeManifest("org.example.api", "1.0.0");
    wrongApi.apiVersion = 2;
    EXPECT_FAIL(wrongApi.validate(), "apiVersion 2 is not supported");
    EXPECT_FAIL(wrongApi.checkCompatibility(defaults), "apiVersion 2 is not supported");
    PULSE_CHECK(manifest->validate().ok);
}

// ---------------------------------------------------------------------------
// Registration, duplicates and extension collisions
// ---------------------------------------------------------------------------

PULSE_TEST(register_plugin_and_reject_duplicate_ids) {
    PluginManager manager;
    auto manifest = makeManifest("org.test.alpha", "1.2.0");
    manifest.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.test.alpha.palette", "Alpha Palette"));
    auto first = manager.registerPlugin(manifest);
    PULSE_CHECK(first.ok);
    PULSE_CHECK(manager.has("org.test.alpha"));
    PULSE_CHECK(manager.find("org.test.alpha") != nullptr);
    PULSE_CHECK(!manager.isEnabled("org.test.alpha"));
    PULSE_EQ(manager.list().size(), std::size_t(1));
    PULSE_EQ(manager.enabledPlugins().size(), std::size_t(0));
    PULSE_EQ(manager.find("org.test.alpha")->extensions.size(), std::size_t(1));
    PULSE_EQ(manager.findExtension("org.test.alpha.palette")->displayName, std::string("Alpha Palette"));

    auto duplicate = manager.registerPlugin(makeManifest("org.test.alpha", "9.9.9"));
    EXPECT_FAIL(duplicate, "duplicate plugin id");
    PULSE_EQ(manager.list().size(), std::size_t(1));
    PULSE_EQ(manager.find("org.test.alpha")->manifest.version.toString(), std::string("1.2.0"));
    // The failed attempt is recorded in the id's diagnostics and report.
    bool sawDuplicateError = false;
    for (const auto& entry : manager.diagnostics("org.test.alpha")) {
        if (entry.severity == DiagnosticSeverity::Error && entry.code == "plugin.duplicateId") sawDuplicateError = true;
    }
    PULSE_CHECK(sawDuplicateError);
    expectContains(manager.report("org.test.alpha"), "duplicate plugin id");
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.beta", "1.0.0")).ok);
    PULSE_EQ(manager.list().size(), std::size_t(2));
    PULSE_EQ(manager.list()[0]->manifest.id, std::string("org.test.alpha"));
    PULSE_EQ(manager.list()[1]->manifest.id, std::string("org.test.beta"));
}

PULSE_TEST(extension_key_collisions_and_schema_validation_are_atomic) {
    PluginManager manager;
    auto first = makeManifest("org.test.first");
    first.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.test.shared.one", "First"));
    PULSE_CHECK(manager.registerPlugin(first).ok);

    auto second = makeManifest("org.test.second");
    auto collision = manager.registerPlugin(second, {makeExtension(ExtensionKind::Label, "org.test.shared.one", "Second")});
    EXPECT_FAIL(collision, "extension key 'org.test.shared.one' is already owned by plugin 'org.test.first'");
    PULSE_CHECK(!manager.has("org.test.second"));
    PULSE_EQ(manager.extensionOwner("org.test.shared.one"), std::string("org.test.first"));

    auto third = makeManifest("org.test.third");
    auto duplicateWithin = manager.registerPlugin(third, {
        makeExtension(ExtensionKind::Theme, "org.test.third.a"),
        makeExtension(ExtensionKind::Label, "org.test.third.a", "Again")
    });
    EXPECT_FAIL(duplicateWithin, "declares duplicate extension key 'org.test.third.a'");
    PULSE_CHECK(!manager.has("org.test.third"));

    auto fourth = makeManifest("org.test.fourth");
    auto badSchema = makeExtension(ExtensionKind::Theme, "org.test.fourth.a");
    badSchema.schemaVersion = 2;
    EXPECT_FAIL(manager.registerPlugin(fourth, {badSchema}), "unsupported schemaVersion 2");
    PULSE_CHECK(!manager.has("org.test.fourth"));
    PULSE_CHECK(manager.findExtension("org.test.fourth.a") == nullptr);

    auto fifth = makeManifest("org.test.fifth");
    fifth.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.test.fifth.a"));
    EXPECT_FAIL(manager.registerPlugin(fifth, {makeExtension(ExtensionKind::Label, "org.test.fifth.a", "Dup")}),
        "declares duplicate extension key 'org.test.fifth.a'");
    PULSE_CHECK(!manager.has("org.test.fifth"));

    auto sixth = makeManifest("org.test.sixth");
    auto badManifest = sixth;
    badManifest.entry.type = "native";
    EXPECT_FAIL(manager.registerPlugin(badManifest), "declarative plugins only");
    PULSE_CHECK(!manager.has("org.test.sixth"));

    PULSE_EQ(manager.list().size(), std::size_t(1));
    PULSE_CHECK(manager.extensionOwner("org.test.third.a").empty());
    PULSE_CHECK(manager.extensionOwner("org.test.none").empty());
}

PULSE_TEST(extension_lookup_and_kind_filtering) {
    PluginManager manager;
    auto first = makeManifest("org.test.ext-a");
    first.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.test.ext-a.palette", "Palette"));
    first.extensions.push_back(makeExtension(ExtensionKind::ReplayAnalyzer, "org.test.ext-a.consistency", "Consistency"));
    auto second = makeManifest("org.test.ext-b");
    second.extensions.push_back(makeExtension(ExtensionKind::ReplayAnalyzer, "org.test.ext-b.consistency", "Other"));
    second.extensions.push_back(makeExtension(ExtensionKind::Module, "org.test.ext-b.module", "Module"));
    PULSE_CHECK(manager.registerPlugin(first).ok);
    PULSE_CHECK(manager.registerPlugin(second).ok);

    const auto* palette = manager.findExtension("org.test.ext-a.palette");
    PULSE_CHECK(palette != nullptr);
    PULSE_CHECK(palette->kind == ExtensionKind::Theme);
    PULSE_EQ(palette->displayName, std::string("Palette"));
    PULSE_EQ(palette->schemaVersion, kExtensionSchemaVersion);
    PULSE_CHECK(manager.findExtension("org.test.missing") == nullptr);
    PULSE_EQ(manager.extensionOwner("org.test.ext-b.consistency"), std::string("org.test.ext-b"));

    auto analyzers = manager.extensionsOfKind(ExtensionKind::ReplayAnalyzer);
    PULSE_EQ(analyzers.size(), std::size_t(2));
    PULSE_EQ(analyzers[0].first, std::string("org.test.ext-a"));
    PULSE_EQ(analyzers[0].second->key, std::string("org.test.ext-a.consistency"));
    PULSE_EQ(analyzers[1].first, std::string("org.test.ext-b"));
    PULSE_EQ(manager.extensionsOfKind(ExtensionKind::Module).size(), std::size_t(1));
    PULSE_EQ(manager.extensionsOfKind(ExtensionKind::EditorTool).size(), std::size_t(0));
}

// ---------------------------------------------------------------------------
// Dependency ordering
// ---------------------------------------------------------------------------

PULSE_TEST(load_order_places_dependencies_first_and_ties_deterministically) {
    PluginManager manager;
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.e")).ok);
    auto c = makeManifest("org.test.c");
    c.dependencies.push_back(dependency("org.test.b", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(c).ok);
    auto b = makeManifest("org.test.b");
    b.dependencies.push_back(dependency("org.test.a", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(b).ok);
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.a")).ok);
    auto d = makeManifest("org.test.d");
    d.dependencies.push_back(dependency("org.test.a", ">=1.0.0"));
    PULSE_CHECK(manager.registerPlugin(d).ok);

    const std::vector<std::string> expected = {
        "org.test.e", "org.test.a", "org.test.b", "org.test.c", "org.test.d"
    };
    const auto order = manager.loadOrder();
    PULSE_EQ(order.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) PULSE_EQ(order[i], expected[i]);

    // Every dependency appears before its dependents.
    for (const auto& id : order) {
        const auto* record = manager.find(id);
        PULSE_CHECK(record != nullptr);
        for (const auto& dep : record->manifest.dependencies) {
            const auto depPos = std::find(order.begin(), order.end(), dep.id);
            const auto selfPos = std::find(order.begin(), order.end(), id);
            PULSE_CHECK(depPos < selfPos);
        }
    }

    PULSE_EQ(manager.dependents("org.test.a").size(), std::size_t(3));
    PULSE_EQ(manager.dependents("org.test.a", false).size(), std::size_t(2));
    PULSE_EQ(manager.dependents("org.test.b").size(), std::size_t(1));
    PULSE_EQ(manager.dependents("org.test.d").size(), std::size_t(0));
    PULSE_EQ(manager.dependents("org.test.unknown").size(), std::size_t(0));
}

PULSE_TEST(missing_dependency_blocks_enable_until_installed_and_enabled) {
    PluginManager manager;
    auto plugin = makeManifest("org.test.needs-ghost");
    plugin.dependencies.push_back(dependency("org.test.ghost", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(plugin).ok);
    PULSE_CHECK(!manager.isEnabled("org.test.needs-ghost"));

    auto blocked = manager.enablePlugin("org.test.needs-ghost");
    EXPECT_FAIL(blocked, "missing dependency 'org.test.ghost' (requires ^1.0.0)");
    PULSE_CHECK(!manager.isEnabled("org.test.needs-ghost"));
    expectContains(manager.report("org.test.needs-ghost"), "missing dependency 'org.test.ghost'");
    PULSE_CHECK(!manager.diagnostics("org.test.needs-ghost").empty());

    // Installing the dependency while it is still disabled is not enough.
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.ghost", "1.5.0")).ok);
    auto disabled = manager.enablePlugin("org.test.needs-ghost");
    EXPECT_FAIL(disabled, "dependency 'org.test.ghost' is disabled");
    PULSE_CHECK(!manager.isEnabled("org.test.needs-ghost"));

    PULSE_CHECK(manager.enablePlugin("org.test.ghost").ok);
    PULSE_CHECK(manager.enablePlugin("org.test.needs-ghost").ok);
    PULSE_CHECK(manager.isEnabled("org.test.ghost"));
    PULSE_CHECK(manager.isEnabled("org.test.needs-ghost"));
    PULSE_CHECK(manager.enablePlugin("org.test.needs-ghost").ok); // idempotent
    PULSE_EQ(manager.enabledPlugins().size(), std::size_t(2));
}

PULSE_TEST(incompatible_dependency_version_and_runtime_block_enable) {
    PluginManager manager;
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.dep", "1.5.0")).ok);
    auto app = makeManifest("org.test.app");
    app.dependencies.push_back(dependency("org.test.dep", "^2.0.0"));
    PULSE_CHECK(manager.registerPlugin(app).ok);
    PULSE_CHECK(manager.enablePlugin("org.test.dep").ok);

    auto badVersion = manager.enablePlugin("org.test.app");
    EXPECT_FAIL(badVersion, "dependency 'org.test.dep' version 1.5.0 does not satisfy '^2.0.0'");
    PULSE_CHECK(!manager.isEnabled("org.test.app"));

    auto exact = makeManifest("org.test.app-exact");
    exact.dependencies.push_back(dependency("org.test.dep", "1.5.0"));
    PULSE_CHECK(manager.registerPlugin(exact).ok);
    PULSE_CHECK(manager.enablePlugin("org.test.app-exact").ok);

    auto satisfiedByCaret = makeManifest("org.test.app-caret");
    satisfiedByCaret.dependencies.push_back(dependency("org.test.dep", "^1.2.0"));
    PULSE_CHECK(manager.registerPlugin(satisfiedByCaret).ok);
    PULSE_CHECK(manager.enablePlugin("org.test.app-caret").ok);

    // Runtime compatibility of a dependency is re-checked when enabling a dependent.
    PluginManager runtimeManager;
    auto geodeDep = makeManifest("org.test.geode-dep", "1.0.0");
    geodeDep.geodeVersion = *VersionConstraint::parse(">=6.2.1");
    geodeDep.gameVersion = *VersionConstraint::parse(">=2.2091.0");
    auto geodeApp = makeManifest("org.test.geode-app", "1.0.0");
    geodeApp.dependencies.push_back(dependency("org.test.geode-dep", "^1.0.0"));
    PULSE_CHECK(runtimeManager.registerPlugin(geodeDep).ok);
    PULSE_CHECK(runtimeManager.registerPlugin(geodeApp).ok);

    auto noRuntime = runtimeManager.enablePlugin("org.test.geode-dep");
    EXPECT_FAIL(noRuntime, "requires Geode >=6.2.1");
    expectContains(noRuntime.message, "Geode version is unknown");
    auto appNoRuntime = runtimeManager.enablePlugin("org.test.geode-app");
    EXPECT_FAIL(appNoRuntime, "dependency 'org.test.geode-dep' is incompatible with the runtime");

    RuntimeEnvironment full;
    full.geodeVersion = SemVer{6, 2, 1};
    full.gameVersion = SemVer{2, 2091, 0};
    runtimeManager.setRuntimeEnvironment(full);
    PULSE_CHECK(runtimeManager.enablePlugin("org.test.geode-dep").ok);
    PULSE_CHECK(runtimeManager.enablePlugin("org.test.geode-app").ok);

    // Downgrading the runtime makes the enabled dependency incompatible for a
    // newly enabled dependent.
    RuntimeEnvironment old;
    old.geodeVersion = SemVer{6, 0, 0};
    old.gameVersion = SemVer{2, 1000, 0};
    runtimeManager.setRuntimeEnvironment(old);
    auto lateApp = makeManifest("org.test.geode-late", "1.0.0");
    lateApp.dependencies.push_back(dependency("org.test.geode-dep", "^1.0.0"));
    PULSE_CHECK(runtimeManager.registerPlugin(lateApp).ok);
    auto lateResult = runtimeManager.enablePlugin("org.test.geode-late");
    EXPECT_FAIL(lateResult, "dependency 'org.test.geode-dep' is incompatible with the runtime");
    expectContains(lateResult.message, "requires Geode >=6.2.1 but runtime Geode is 6.0.0");
    PULSE_CHECK(!runtimeManager.isEnabled("org.test.geode-late"));
}

PULSE_TEST(dependency_cycles_are_rejected_and_leave_no_partial_state) {
    PluginManager manager;
    auto a = makeManifest("org.test.cycle-a");
    a.dependencies.push_back(dependency("org.test.cycle-b", "*"));
    a.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.test.cycle-a.theme"));
    PULSE_CHECK(manager.registerPlugin(a).ok);

    auto b = makeManifest("org.test.cycle-b");
    b.dependencies.push_back(dependency("org.test.cycle-a", "*"));
    b.extensions.push_back(makeExtension(ExtensionKind::Label, "org.test.cycle-b.label"));
    auto cycle = manager.registerPlugin(b);
    EXPECT_FAIL(cycle, "dependency cycle detected");
    expectContains(cycle.message, "org.test.cycle-b -> org.test.cycle-a -> org.test.cycle-b");
    PULSE_CHECK(!manager.has("org.test.cycle-b"));
    PULSE_CHECK(manager.findExtension("org.test.cycle-b.label") == nullptr);
    PULSE_EQ(manager.list().size(), std::size_t(1));

    PluginManager threeNode;
    auto x = makeManifest("org.test.x");
    x.dependencies.push_back(dependency("org.test.y"));
    PULSE_CHECK(threeNode.registerPlugin(x).ok);
    auto y = makeManifest("org.test.y");
    y.dependencies.push_back(dependency("org.test.z"));
    PULSE_CHECK(threeNode.registerPlugin(y).ok);
    auto z = makeManifest("org.test.z");
    z.dependencies.push_back(dependency("org.test.x"));
    auto threeCycle = threeNode.registerPlugin(z);
    EXPECT_FAIL(threeCycle, "dependency cycle detected");
    expectContains(threeCycle.message, "org.test.z -> org.test.x -> org.test.y -> org.test.z");
    PULSE_CHECK(!threeNode.has("org.test.z"));
    PULSE_EQ(threeNode.list().size(), std::size_t(2));

    // Self-dependency is rejected even earlier, by manifest validation.
    auto self = makeManifest("org.test.self");
    self.dependencies.push_back(dependency("org.test.self"));
    EXPECT_FAIL(manager.registerPlugin(self), "cannot depend on itself");
    PULSE_CHECK(!manager.has("org.test.self"));
}

// ---------------------------------------------------------------------------
// Enable / disable cascade, uninstall, permissions
// ---------------------------------------------------------------------------

PULSE_TEST(enable_disable_cascade_is_dependency_aware) {
    PluginManager manager;
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.base", "1.0.0")).ok);
    auto mid = makeManifest("org.test.mid", "1.0.0");
    mid.dependencies.push_back(dependency("org.test.base", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(mid).ok);
    auto top = makeManifest("org.test.top", "1.0.0");
    top.dependencies.push_back(dependency("org.test.mid", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(top).ok);
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.solo", "1.0.0")).ok);

    // Enabling without dependencies enabled fails in dependency order.
    EXPECT_FAIL(manager.enablePlugin("org.test.top"), "dependency 'org.test.mid' is disabled");
    EXPECT_FAIL(manager.enablePlugin("org.test.mid"), "dependency 'org.test.base' is disabled");
    for (const auto& id : manager.loadOrder()) PULSE_CHECK(manager.enablePlugin(id).ok);
    PULSE_EQ(manager.enabledPlugins().size(), std::size_t(4));

    auto refused = manager.disablePlugin("org.test.base", false);
    EXPECT_FAIL(refused, "enabled dependents: org.test.mid, org.test.top");
    PULSE_CHECK(manager.isEnabled("org.test.base"));
    PULSE_CHECK(manager.isEnabled("org.test.mid"));
    PULSE_CHECK(manager.isEnabled("org.test.top"));

    auto cascaded = manager.disablePlugin("org.test.base");
    PULSE_CHECK(cascaded.ok);
    expectContains(cascaded.message, "disabled dependents:");
    expectContains(cascaded.message, "org.test.mid");
    expectContains(cascaded.message, "org.test.top");
    PULSE_CHECK(!manager.isEnabled("org.test.base"));
    PULSE_CHECK(!manager.isEnabled("org.test.mid"));
    PULSE_CHECK(!manager.isEnabled("org.test.top"));
    PULSE_CHECK(manager.isEnabled("org.test.solo"));

    PULSE_CHECK(manager.enablePlugin("org.test.base").ok);
    PULSE_CHECK(manager.enablePlugin("org.test.mid").ok);
    PULSE_CHECK(manager.enablePlugin("org.test.top").ok);

    // Disabling a middle dependency disables only its dependents.
    auto midDisabled = manager.disablePlugin("org.test.mid");
    PULSE_CHECK(midDisabled.ok);
    expectContains(midDisabled.message, "org.test.top");
    PULSE_CHECK(manager.isEnabled("org.test.base"));
    PULSE_CHECK(!manager.isEnabled("org.test.mid"));
    PULSE_CHECK(!manager.isEnabled("org.test.top"));
    PULSE_CHECK(manager.isEnabled("org.test.solo"));

    EXPECT_FAIL(manager.enablePlugin("org.test.top"), "dependency 'org.test.mid' is disabled");
    PULSE_CHECK(manager.disablePlugin("org.test.mid").ok); // already disabled: idempotent
    EXPECT_FAIL(manager.enablePlugin("org.test.unknown"), "not registered");
    EXPECT_FAIL(manager.disablePlugin("org.test.unknown"), "not registered");
}

PULSE_TEST(uninstall_requires_cascade_for_dependents_and_frees_keys) {
    PluginManager manager;
    auto base = makeManifest("org.test.base", "1.0.0");
    base.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.test.base.theme", "Base Theme"));
    PULSE_CHECK(manager.registerPlugin(base).ok);
    auto mid = makeManifest("org.test.mid", "1.0.0");
    mid.dependencies.push_back(dependency("org.test.base", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(mid).ok);
    auto top = makeManifest("org.test.top", "1.0.0");
    top.dependencies.push_back(dependency("org.test.mid", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(top).ok);
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.solo", "1.0.0")).ok);
    for (const auto& id : manager.loadOrder()) PULSE_CHECK(manager.enablePlugin(id).ok);

    auto refused = manager.uninstallPlugin("org.test.base");
    EXPECT_FAIL(refused, "required by");
    expectContains(refused.message, "org.test.mid");
    expectContains(refused.message, "org.test.top");
    PULSE_CHECK(manager.has("org.test.base"));
    PULSE_CHECK(manager.findExtension("org.test.base.theme") != nullptr);

    auto removed = manager.uninstallPlugin("org.test.base", true);
    PULSE_CHECK(removed.ok);
    PULSE_CHECK(!manager.has("org.test.base"));
    PULSE_CHECK(!manager.has("org.test.mid"));
    PULSE_CHECK(!manager.has("org.test.top"));
    PULSE_CHECK(manager.has("org.test.solo"));
    PULSE_CHECK(manager.findExtension("org.test.base.theme") == nullptr);
    PULSE_CHECK(manager.extensionOwner("org.test.base.theme").empty());
    PULSE_CHECK(manager.diagnostics("org.test.base").empty());

    // Extension key is reusable after uninstall.
    auto replacement = makeManifest("org.test.replacement", "1.0.0");
    replacement.extensions.push_back(makeExtension(ExtensionKind::Theme, "org.test.base.theme", "Replacement Theme"));
    PULSE_CHECK(manager.registerPlugin(replacement).ok);
    PULSE_EQ(manager.extensionOwner("org.test.base.theme"), std::string("org.test.replacement"));
    PULSE_CHECK(manager.findExtension("org.test.base.theme") != nullptr);

    // Uninstalling a leaf plugin works without cascade and unregistering an
    // unknown id fails.
    PULSE_CHECK(manager.uninstallPlugin("org.test.solo").ok);
    PULSE_CHECK(!manager.has("org.test.solo"));
    EXPECT_FAIL(manager.uninstallPlugin("org.test.ghost"), "not registered");
}

PULSE_TEST(permission_declarations_and_has_permission) {
    PluginManager manager;
    auto plugin = makeManifest("org.test.perms", "1.0.0");
    plugin.permissions = {"ui.theme", "custom.permission"};
    PULSE_CHECK(manager.registerPlugin(plugin).ok);

    PULSE_CHECK(manager.declaresPermission("org.test.perms", "ui.theme"));
    PULSE_CHECK(manager.declaresPermission("org.test.perms", "custom.permission"));
    PULSE_CHECK(!manager.declaresPermission("org.test.perms", "storage.read"));
    PULSE_CHECK(!manager.declaresPermission("org.test.unknown", "ui.theme"));
    // Disabled plugins declare but do not hold permissions.
    PULSE_CHECK(!manager.hasPermission("org.test.perms", "ui.theme"));
    PULSE_CHECK(!manager.hasPermission("org.test.perms", "custom.permission"));
    PULSE_CHECK(!manager.hasPermission("org.test.perms", "storage.read"));
    PULSE_CHECK(!manager.hasPermission("org.test.unknown", "ui.theme"));
    PULSE_EQ(manager.permissionsOf("org.test.perms").size(), std::size_t(2));
    PULSE_EQ(manager.permissionsOf("org.test.unknown").size(), std::size_t(0));

    PULSE_CHECK(manager.enablePlugin("org.test.perms").ok);
    PULSE_CHECK(manager.hasPermission("org.test.perms", "ui.theme"));
    PULSE_CHECK(manager.hasPermission("org.test.perms", "custom.permission"));
    PULSE_CHECK(!manager.hasPermission("org.test.perms", "ui.overlay"));
    PULSE_CHECK(!manager.hasPermission("org.test.perms", ""));

    PULSE_CHECK(manager.disablePlugin("org.test.perms").ok);
    PULSE_CHECK(!manager.hasPermission("org.test.perms", "ui.theme"));
    PULSE_CHECK(manager.declaresPermission("org.test.perms", "ui.theme"));
    expectContains(manager.report("org.test.perms"), "Permissions: ui.theme, custom.permission");
}

// ---------------------------------------------------------------------------
// Diagnostics and reports
// ---------------------------------------------------------------------------

PULSE_TEST(diagnostics_report_and_log_bound) {
    PluginManager manager;
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.diag", "1.0.0")).ok);
    expectContains(manager.report("org.test.diag"), "Status: disabled");
    expectContains(manager.report("org.test.diag"), "plugin.registered");
    expectContains(manager.report("org.test.missing"), "not registered");
    expectContains(manager.report("org.test.missing"), "Diagnostics (0)");
    PULSE_CHECK(manager.diagnostics("org.test.missing").empty());

    manager.clearDiagnostics("org.test.diag");
    PULSE_CHECK(manager.diagnostics("org.test.diag").empty());
    expectContains(manager.report("org.test.diag"), "Diagnostics (0)");

    for (int i = 0; i < 70; ++i) {
        PULSE_CHECK(manager.enablePlugin("org.test.diag").ok);
        PULSE_CHECK(manager.disablePlugin("org.test.diag").ok);
    }
    const auto& entries = manager.diagnostics("org.test.diag");
    PULSE_EQ(entries.size(), PluginManager::kMaxDiagnosticsPerPlugin);
    for (std::size_t i = 1; i < entries.size(); ++i) {
        PULSE_CHECK(entries[i].sequence > entries[i - 1].sequence);
    }
    expectContains(manager.report("org.test.diag"), "Diagnostics (");

    const auto before = manager.systemDiagnostics().size();
    EXPECT_FAIL(manager.enablePlugin("org.test.unknown"), "not registered");
    PULSE_CHECK(manager.systemDiagnostics().size() > before);
    PULSE_CHECK(manager.systemDiagnostics().back().severity == DiagnosticSeverity::Error);
    PULSE_CHECK(manager.systemDiagnostics().back().code == "plugin.notFound");
    expectContains(formatDiagnostic(manager.systemDiagnostics().back()), "[ERROR] (plugin.notFound)");
}

PULSE_TEST(register_from_json_tracks_manifest_and_diagnostics) {
    PluginManager manager;
    auto manifestJson = parseJsonOrThrow(R"({
      "id": "org.test.json",
      "name": "JSON Plugin",
      "version": "1.0.0",
      "apiVersion": 1,
      "author": "Tester",
      "permissions": ["ui.theme"],
      "extensions": [{"kind": "theme", "key": "org.test.json.theme", "displayName": "Theme"}]
    })");
    auto registered = manager.registerFromJson(manifestJson);
    PULSE_CHECK(registered.ok);
    PULSE_CHECK(manager.has("org.test.json"));
    PULSE_CHECK(manager.findExtension("org.test.json.theme") != nullptr);
    PULSE_CHECK(manager.enablePlugin("org.test.json").ok);
    PULSE_CHECK(manager.hasPermission("org.test.json", permissions::kUiTheme));

    auto badVersion = parseJsonOrThrow(R"({"id":"org.test.bad","name":"Bad","version":"nope","apiVersion":1,"author":"Tester"})");
    auto badResult = manager.registerFromJson(badVersion);
    EXPECT_FAIL(badResult, "not valid semver");
    PULSE_CHECK(!manager.has("org.test.bad"));
    PULSE_CHECK(!manager.diagnostics("org.test.bad").empty());
    expectContains(manager.report("org.test.bad"), "not valid semver");

    auto emptyId = parseJsonOrThrow(R"({"name":"Bad","version":"1.0.0","apiVersion":1,"author":"Tester"})");
    EXPECT_FAIL(manager.registerFromJson(emptyId), "manifest.id is required");
    PULSE_CHECK(!manager.systemDiagnostics().empty());

    auto invalidExtension = parseJsonOrThrow(R"({
      "id": "org.test.badext", "name": "Bad Ext", "version": "1.0.0", "apiVersion": 1, "author": "Tester",
      "extensions": [{"kind": "theme", "key": "org.test.badext.theme", "displayName": "Theme", "schemaVersion": 7}]
    })");
    EXPECT_FAIL(manager.registerFromJson(invalidExtension), "unsupported schemaVersion 7");
    PULSE_CHECK(!manager.has("org.test.badext"));
}

// ---------------------------------------------------------------------------
// State persistence
// ---------------------------------------------------------------------------

PULSE_TEST(registry_state_persistence_roundtrip) {
    PluginManager source;
    PULSE_CHECK(source.registerPlugin(makeManifest("org.test.a", "1.0.0")).ok);
    auto b = makeManifest("org.test.b", "1.0.0");
    b.dependencies.push_back(dependency("org.test.a", "^1.0.0"));
    PULSE_CHECK(source.registerPlugin(b).ok);
    auto c = makeManifest("org.test.c", "1.0.0");
    c.dependencies.push_back(dependency("org.test.b", "^1.0.0"));
    PULSE_CHECK(source.registerPlugin(c).ok);
    PULSE_CHECK(source.registerPlugin(makeManifest("org.test.solo", "1.0.0")).ok);
    PULSE_CHECK(source.enablePlugin("org.test.a").ok);
    PULSE_CHECK(source.enablePlugin("org.test.b").ok);
    PULSE_CHECK(source.enablePlugin("org.test.solo").ok);

    const auto state = source.saveState();
    PULSE_EQ(state.at("schemaVersion").asInt(), kPluginStateSchemaVersion);
    PULSE_EQ(state.at("plugins").size(), std::size_t(4));
    PULSE_CHECK(state.at("plugins").at("org.test.a").at("enabled").asBool());
    PULSE_CHECK(state.at("plugins").at("org.test.b").at("enabled").asBool());
    PULSE_CHECK(!state.at("plugins").at("org.test.c").at("enabled").asBool());
    PULSE_CHECK(state.at("plugins").at("org.test.solo").at("enabled").asBool());
    PULSE_CHECK(state.at("plugins").at("org.test.missing").isNull());

    const std::string text = state.dump();
    PluginManager restored;
    // Register everything in reverse order: dependency order must still win.
    const auto records = source.list();
    for (auto it = records.rbegin(); it != records.rend(); ++it) {
        PULSE_CHECK(restored.registerPlugin((*it)->manifest).ok);
    }
    std::string error = "unset";
    PULSE_CHECK(restored.loadStateJson(text, &error));
    PULSE_CHECK(error.empty());
    PULSE_CHECK(restored.isEnabled("org.test.a"));
    PULSE_CHECK(restored.isEnabled("org.test.b"));
    PULSE_CHECK(!restored.isEnabled("org.test.c"));
    PULSE_CHECK(restored.isEnabled("org.test.solo"));
    PULSE_CHECK(restored.saveState() == state);

    // Loading the parsed document again is idempotent.
    auto parsedState = json::parse(text);
    PULSE_CHECK(parsedState.value.has_value());
    PULSE_CHECK(restored.loadState(*parsedState.value, &error));
    PULSE_CHECK(restored.saveState() == state);
}

PULSE_TEST(load_state_enforces_dependencies_and_reports_unknown_ids) {
    PluginManager manager;
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.a", "1.0.0")).ok);
    auto b = makeManifest("org.test.b", "1.0.0");
    b.dependencies.push_back(dependency("org.test.a", "^1.0.0"));
    PULSE_CHECK(manager.registerPlugin(b).ok);

    // b requested enabled while a requested disabled: b must stay disabled.
    auto state = parseJsonOrThrow(R"({
      "schemaVersion": 1,
      "plugins": {
        "org.test.a": {"enabled": false},
        "org.test.b": {"enabled": true},
        "org.test.ghost": {"enabled": true}
      }
    })");
    std::string error;
    PULSE_CHECK(manager.loadState(state, &error));
    PULSE_CHECK(error.empty());
    PULSE_CHECK(!manager.isEnabled("org.test.a"));
    PULSE_CHECK(!manager.isEnabled("org.test.b"));
    bool sawBlockedEnable = false;
    for (const auto& entry : manager.diagnostics("org.test.b")) {
        if (entry.severity == DiagnosticSeverity::Error && entry.code == "enable.dependencies") sawBlockedEnable = true;
    }
    PULSE_CHECK(sawBlockedEnable);
    bool sawUnknown = false;
    for (const auto& entry : manager.systemDiagnostics()) {
        if (entry.severity == DiagnosticSeverity::Warning && entry.code == "state.unknownPlugin"
            && entry.message.find("org.test.ghost") != std::string::npos) {
            sawUnknown = true;
        }
    }
    PULSE_CHECK(sawUnknown);

    // Registering in reverse order still enables both in dependency order.
    PluginManager reverse;
    PULSE_CHECK(reverse.registerPlugin(b).ok);
    PULSE_CHECK(reverse.registerPlugin(makeManifest("org.test.a", "1.0.0")).ok);
    auto enableBoth = parseJsonOrThrow(R"({
      "schemaVersion": 1,
      "plugins": {
        "org.test.a": {"enabled": true},
        "org.test.b": {"enabled": true}
      }
    })");
    PULSE_CHECK(reverse.loadState(enableBoth, &error));
    PULSE_CHECK(reverse.isEnabled("org.test.a"));
    PULSE_CHECK(reverse.isEnabled("org.test.b"));

    // Loading a state with everything disabled turns previously enabled plugins off.
    PULSE_CHECK(reverse.loadState(parseJsonOrThrow(R"({"schemaVersion":1,"plugins":{}})"), &error));
    PULSE_CHECK(!reverse.isEnabled("org.test.a"));
    PULSE_CHECK(!reverse.isEnabled("org.test.b"));
}

PULSE_TEST(load_state_rejects_malformed_documents_without_mutation) {
    PluginManager manager;
    PULSE_CHECK(manager.registerPlugin(makeManifest("org.test.a", "1.0.0")).ok);
    PULSE_CHECK(manager.enablePlugin("org.test.a").ok);

    struct ErrorCase {
        const char* json;
        const char* needle;
    };
    const ErrorCase cases[] = {
        {"[]", "must be a JSON object"},
        {"{}", "schemaVersion is required"},
        {R"({"schemaVersion":"1","plugins":{}})", "schemaVersion must be an integer"},
        {R"({"schemaVersion":1.5,"plugins":{}})", "schemaVersion must be an integer"},
        {R"({"schemaVersion":2,"plugins":{}})", "unsupported plugin state schemaVersion 2"},
        {R"({"schemaVersion":1})", "requires a 'plugins' object"},
        {R"({"schemaVersion":1,"plugins":[]})", "'plugins' must be an object"},
        {R"({"schemaVersion":1,"plugins":{"org.test.a":true}})", "must be an object"},
        {R"({"schemaVersion":1,"plugins":{"org.test.a":{}}})", "missing 'enabled'"},
        {R"({"schemaVersion":1,"plugins":{"org.test.a":{"enabled":"yes"}}})", "must be a boolean"},
    };
    for (const auto& testCase : cases) {
        std::string error;
        if (manager.loadStateJson(testCase.json, &error)) {
            throw test::Failure(std::string("expected state load failure for: ") + testCase.json);
        }
        expectContains(error, testCase.needle);
        PULSE_CHECK(manager.isEnabled("org.test.a"));
    }

    std::string error;
    PULSE_CHECK(!manager.loadStateJson("{not json", &error));
    expectContains(error, "JSON parse error");
    PULSE_CHECK(manager.isEnabled("org.test.a"));
    expectContains(manager.systemDiagnostics().back().code, "state.invalid");
}

// ---------------------------------------------------------------------------
// Module bridge
// ---------------------------------------------------------------------------

PULSE_TEST(module_extensions_build_and_register_with_prefix) {
    PluginManager manager;
    auto plugin = makeManifest("org.test.modules", "1.0.0");
    auto module = makeExtension(ExtensionKind::Module, "org.test.modules.consistency", "Module Consistency");
    module.payload = parseJsonOrThrow(R"({
        "description": "Measures timing consistency",
        "category": "statistics",
        "classification": "yellow",
        "defaultEnabled": false,
        "defaultKeybind": "Ctrl+Shift+M",
        "tags": ["plugins", "replay"],
        "settings": [
            {"key": "window", "label": "Window", "type": "int", "default": 240, "min": 60, "max": 1200, "step": 60, "unit": "ticks"},
            {"key": "strict", "type": "bool", "default": true},
            {"key": "threshold", "type": "float", "default": 0.75, "min": 0.0, "max": 1.0, "step": 0.05},
            {"key": "mode", "type": "choice", "default": "mean", "choices": ["mean", "median"]},
            {"key": "hotkey", "type": "keybind", "default": "Ctrl+K"}
        ]
    })");
    plugin.extensions.push_back(module);
    plugin.extensions.push_back(makeExtension(ExtensionKind::Label, "org.test.modules.label", "Module Label"));
    PULSE_CHECK(manager.registerPlugin(plugin).ok);

    std::vector<ModuleDef> candidates;
    std::string error = "unset";
    PULSE_CHECK(manager.moduleCandidates("org.test.modules", candidates, &error).ok);
    PULSE_CHECK(error.empty());
    PULSE_EQ(candidates.size(), std::size_t(1));
    const auto& candidate = candidates[0];
    PULSE_EQ(candidate.id, std::string("plugin.org.test.modules.consistency"));
    PULSE_EQ(candidate.name, std::string("Module Consistency"));
    PULSE_EQ(candidate.description, std::string("Measures timing consistency"));
    PULSE_CHECK(candidate.category == Category::Statistics);
    PULSE_CHECK(candidate.classification == Classification::Yellow);
    PULSE_CHECK(!candidate.defaultEnabled);
    PULSE_EQ(candidate.defaultKeybind, std::string("Ctrl+Shift+M"));
    PULSE_EQ(candidate.tags.size(), std::size_t(2));
    PULSE_EQ(candidate.settings.size(), std::size_t(5));
    PULSE_CHECK(candidate.settings[0].type == SettingType::Int);
    PULSE_CHECK(candidate.settings[0].defaultValue.isInt());
    PULSE_EQ(candidate.settings[0].defaultValue.asInt(), 240);
    PULSE_NEAR(candidate.settings[0].minValue, 60.0, 1e-9);
    PULSE_NEAR(candidate.settings[0].maxValue, 1200.0, 1e-9);
    PULSE_NEAR(candidate.settings[0].step, 60.0, 1e-9);
    PULSE_EQ(candidate.settings[0].unit, std::string("ticks"));
    PULSE_CHECK(candidate.settings[1].type == SettingType::Bool);
    PULSE_CHECK(candidate.settings[1].defaultValue.asBool());
    PULSE_CHECK(candidate.settings[2].type == SettingType::Float);
    PULSE_NEAR(candidate.settings[2].defaultValue.asDouble(), 0.75, 1e-9);
    PULSE_CHECK(candidate.settings[3].type == SettingType::Choice);
    PULSE_EQ(candidate.settings[3].defaultValue.asString(), std::string("mean"));
    PULSE_EQ(candidate.settings[3].choices.size(), std::size_t(2));
    PULSE_CHECK(candidate.settings[4].type == SettingType::Keybind);
    PULSE_EQ(candidate.settings[4].defaultValue.asString(), std::string("Ctrl+K"));

    auto plain = makeManifest("org.test.plain");
    auto plainModule = makeExtension(ExtensionKind::Module, "org.test.plain.simple", "Simple");
    plainModule.payload = parseJsonOrThrow(R"({"name": "Simple Module"})");
    plain.extensions.push_back(plainModule);
    PULSE_CHECK(manager.registerPlugin(plain).ok);
    PULSE_CHECK(manager.moduleCandidates("org.test.plain", candidates).ok);
    PULSE_EQ(candidates.size(), std::size_t(1));
    PULSE_EQ(candidates[0].id, std::string("plugin.org.test.plain.simple"));
    PULSE_EQ(candidates[0].name, std::string("Simple Module"));
    PULSE_CHECK(candidates[0].category == Category::Plugins);
    PULSE_CHECK(candidates[0].classification == Classification::Green);
    PULSE_CHECK(candidates[0].settings.empty());

    ModuleManager modules;
    std::size_t registeredCount = 99;
    auto submitted = manager.submitModuleDefinitions("org.test.modules", modules, &registeredCount, &error);
    PULSE_CHECK(submitted.ok);
    PULSE_CHECK(error.empty());
    PULSE_EQ(registeredCount, std::size_t(1));
    const auto* state = modules.find("plugin.org.test.modules.consistency");
    PULSE_CHECK(state != nullptr);
    PULSE_EQ(state->def.name, std::string("Module Consistency"));
    PULSE_EQ(state->def.description, std::string("Measures timing consistency"));
    PULSE_EQ(state->values.at("window").asInt(), 240);
    PULSE_EQ(state->values.at("mode").asString(), std::string("mean"));
    PULSE_CHECK(state->values.at("strict").asBool());
    PULSE_CHECK(!modules.has("plugin.org.test.plain.simple"));

    // Re-submitting is rejected during preflight and registers nothing new.
    PULSE_EQ(modules.order().size(), std::size_t(1));
    auto again = manager.submitModuleDefinitions("org.test.modules", modules, &registeredCount, &error);
    EXPECT_FAIL(again, "already registered");
    expectContains(error, "already registered");
    PULSE_EQ(registeredCount, std::size_t(0));
    PULSE_EQ(modules.order().size(), std::size_t(1));

    // Plugins without Module extensions return an empty candidate list.
    PluginManager themeManager;
    PULSE_CHECK(builtin::registerExamplePlugins(themeManager).ok);
    PULSE_CHECK(themeManager.moduleCandidates(builtin::kThemePluginId, candidates).ok);
    PULSE_CHECK(candidates.empty());
    auto noModules = themeManager.submitModuleDefinitions(builtin::kThemePluginId, modules, &registeredCount, &error);
    PULSE_CHECK(noModules.ok);
    PULSE_EQ(registeredCount, std::size_t(0));
    PULSE_CHECK(!modules.has("plugin.org.test.plain.simple"));
    PULSE_EQ(modules.order().size(), std::size_t(1));
}

PULSE_TEST(module_submission_preflights_before_registering_anything) {
    PluginManager manager;
    auto plugin = makeManifest("org.test.multi");
    auto firstModule = makeExtension(ExtensionKind::Module, "org.test.multi.first", "First");
    firstModule.payload = parseJsonOrThrow(R"({"name": "First Module"})");
    auto secondModule = makeExtension(ExtensionKind::Module, "org.test.multi.second", "Second");
    secondModule.payload = parseJsonOrThrow(R"({"name": "Second Module"})");
    plugin.extensions = {firstModule, secondModule};
    PULSE_CHECK(manager.registerPlugin(plugin).ok);

    ModuleManager modules;
    ModuleDef existing;
    existing.id = "plugin.org.test.multi.second";
    existing.name = "Already Here";
    PULSE_CHECK(modules.registerModule(existing));

    std::size_t registeredCount = 99;
    std::string error;
    auto submitted = manager.submitModuleDefinitions("org.test.multi", modules, &registeredCount, &error);
    EXPECT_FAIL(submitted, "module 'plugin.org.test.multi.second' is already registered");
    expectContains(error, "module 'plugin.org.test.multi.second' is already registered");
    PULSE_EQ(registeredCount, std::size_t(0));
    PULSE_CHECK(!modules.has("plugin.org.test.multi.first"));
    PULSE_EQ(modules.order().size(), std::size_t(1));
    PULSE_CHECK(!manager.isEnabled("org.test.multi"));
    PULSE_CHECK(!manager.diagnostics("org.test.multi").empty());

    // Submitting for an unknown plugin fails cleanly.
    auto unknown = manager.submitModuleDefinitions("org.test.unknown", modules, &registeredCount, &error);
    EXPECT_FAIL(unknown, "not registered");
    PULSE_EQ(registeredCount, std::size_t(0));
}

PULSE_TEST(module_payload_validation_reports_clear_errors) {
    struct BadModule {
        const char* suffix;
        const char* extensionName;
        const char* payload;
        const char* needle;
    };
    const BadModule cases[] = {
        {"payload-nonobject", "Non Object", "[1,2,3]", "payload must be an object"},
        {"bad-category", "Bad Category", R"({"category":"nope"})", "unknown category slug"},
        {"bad-classification", "Bad Classification", R"({"classification":"red"})", "unknown classification"},
        {"bad-type", "Bad Type", R"({"settings":[{"key":"x","type":"nope"}]})", "is unknown"},
        {"bad-choice-default", "Bad Choice Default", R"({"settings":[{"key":"x","type":"choice","choices":["a","b"],"default":"c"}]})", "is not one of its choices"},
        {"missing-choice-default", "Missing Choice Default", R"({"settings":[{"key":"x","type":"choice","choices":["a"]}]})", "default is required for choice"},
        {"duplicate-setting", "Duplicate Setting", R"({"settings":[{"key":"x","type":"bool"},{"key":"x","type":"bool"}]})", "duplicate setting key"},
        {"missing-bounds", "Missing Bounds", R"({"settings":[{"key":"x","type":"float","min":1.0}]})", "both 'min' and 'max'"},
        {"bad-bounds-order", "Bad Bounds Order", R"({"settings":[{"key":"x","type":"float","min":2.0,"max":1.0}]})", "greater than or equal"},
        {"bounds-on-bool", "Bounds On Bool", R"({"settings":[{"key":"x","type":"bool","min":0,"max":1}]})", "only apply to int and float"},
        {"bad-int-default", "Bad Int Default", R"({"settings":[{"key":"x","type":"int","default":1.5}]})", "default must be an integer"},
        {"bad-bool-default", "Bad Bool Default", R"({"settings":[{"key":"x","type":"bool","default":"yes"}]})", "default must be a boolean"},
        {"int-out-of-range", "Int Out Of Range", R"({"settings":[{"key":"x","type":"int","default":5,"min":10,"max":20}]})", "default 5 is outside [10, 20]"},
        {"bad-tags", "Bad Tags", R"({"tags":"nope"})", "'tags' must be an array"},
        {"bad-settings", "Bad Settings", R"({"settings":{}})", "'settings' must be an array"},
        {"bad-setting-key", "Bad Setting Key", R"({"settings":[{"key":"Bad Key","type":"bool"}]})", "is invalid"},
        {"bad-step", "Bad Step", R"({"settings":[{"key":"x","type":"float","default":1.0,"step":-1}]})", "non-negative"},
    };

    for (const auto& testCase : cases) {
        PluginManager manager;
        const std::string pluginId = std::string("org.test.bad.") + testCase.suffix;
        auto plugin = makeManifest(pluginId);
        auto extension = makeExtension(ExtensionKind::Module, pluginId + ".module", testCase.extensionName);
        extension.payload = parseJsonOrThrow(testCase.payload);
        plugin.extensions.push_back(extension);
        PULSE_CHECK(manager.registerPlugin(plugin).ok);

        std::vector<ModuleDef> candidates;
        std::string error;
        auto result = manager.moduleCandidates(pluginId, candidates, &error);
        if (result.ok) {
            throw test::Failure(std::string("expected module payload failure for ") + testCase.suffix);
        }
        expectContains(error, testCase.needle);
        expectContains(result.message, testCase.needle);
        PULSE_CHECK(candidates.empty());
        PULSE_CHECK(!manager.diagnostics(pluginId).empty());

        ModuleManager modules;
        std::size_t count = 77;
        auto submitted = manager.submitModuleDefinitions(pluginId, modules, &count, &error);
        PULSE_CHECK(!submitted.ok);
        PULSE_EQ(count, std::size_t(0));
        PULSE_EQ(modules.order().size(), std::size_t(0));
    }

    PluginManager manager;
    std::vector<ModuleDef> candidates;
    std::string error;
    EXPECT_FAIL(manager.moduleCandidates("org.test.unknown", candidates, &error), "not registered");
    PULSE_CHECK(candidates.empty());
}

// ---------------------------------------------------------------------------
// Built-in reference plugins
// ---------------------------------------------------------------------------

PULSE_TEST(builtin_example_theme_and_analyzer_plugins) {
    PluginManager manager;
    auto registered = builtin::registerExamplePlugins(manager);
    PULSE_CHECK(registered.ok);
    PULSE_CHECK(manager.has(builtin::kThemePluginId));
    PULSE_CHECK(manager.has(builtin::kAnalyzerPluginId));
    PULSE_CHECK(builtin::registerExamplePlugins(manager).ok); // idempotent
    PULSE_EQ(manager.list().size(), std::size_t(2));

    const auto* theme = manager.find(builtin::kThemePluginId);
    PULSE_CHECK(theme != nullptr);
    PULSE_CHECK((theme->manifest.version == SemVer{1, 0, 0}));
    PULSE_EQ(theme->manifest.author, std::string("PULSE Built-ins"));
    PULSE_CHECK(theme->manifest.checkCompatibility(RuntimeEnvironment{}).ok);
    PULSE_EQ(theme->extensions.size(), std::size_t(1));
    PULSE_CHECK(theme->extensions[0].kind == ExtensionKind::Theme);
    PULSE_EQ(theme->extensions[0].key, std::string("org.pulse.builtin.theme.neon.palette"));
    PULSE_EQ(theme->extensions[0].payload.at("palette").at("accent").asString(), std::string("#37F2C8"));

    const auto themes = manager.extensionsOfKind(ExtensionKind::Theme);
    PULSE_EQ(themes.size(), std::size_t(1));
    PULSE_EQ(themes[0].first, std::string(builtin::kThemePluginId));
    const auto analyzers = manager.extensionsOfKind(ExtensionKind::ReplayAnalyzer);
    PULSE_EQ(analyzers.size(), std::size_t(1));
    PULSE_EQ(analyzers[0].first, std::string(builtin::kAnalyzerPluginId));
    PULSE_EQ(analyzers[0].second->payload.at("windowTicks").asInt(), 240);
    const auto stats = manager.extensionsOfKind(ExtensionKind::StatisticsProvider);
    PULSE_EQ(stats.size(), std::size_t(1));
    PULSE_EQ(stats[0].second->payload.at("scope").asString(), std::string("unassisted-only"));
    PULSE_CHECK(manager.findExtension("org.pulse.builtin.analyzer.summary.consistency") != nullptr);
    PULSE_CHECK(manager.findExtension("org.pulse.builtin.analyzer.summary.metrics") != nullptr);

    PULSE_CHECK(!manager.hasPermission(builtin::kThemePluginId, permissions::kUiTheme));
    PULSE_CHECK(manager.enablePlugin(builtin::kThemePluginId).ok);
    PULSE_CHECK(manager.hasPermission(builtin::kThemePluginId, permissions::kUiTheme));
    PULSE_CHECK(!manager.hasPermission(builtin::kThemePluginId, permissions::kReplayRead));
    PULSE_CHECK(manager.enablePlugin(builtin::kAnalyzerPluginId).ok);
    PULSE_CHECK(manager.hasPermission(builtin::kAnalyzerPluginId, permissions::kReplayRead));
    PULSE_CHECK(manager.hasPermission(builtin::kAnalyzerPluginId, permissions::kAnalyticsRead));

    // Both example manifests survive a JSON round-trip.
    std::string error;
    auto parsedTheme = PluginManifest::fromJson(builtin::themeManifest().toJson(), &error);
    PULSE_CHECK(parsedTheme.has_value());
    PULSE_EQ(parsedTheme->extensions.size(), std::size_t(1));
    auto parsedAnalyzer = PluginManifest::fromJson(builtin::analyzerManifest().toJson(), &error);
    PULSE_CHECK(parsedAnalyzer.has_value());
    PULSE_EQ(parsedAnalyzer->extensions.size(), std::size_t(2));
    PULSE_EQ(builtin::themeExtensions().size(), std::size_t(1));
    PULSE_EQ(builtin::analyzerExtensions().size(), std::size_t(2));

    // Enabled state survives persistence for the reference plugins.
    PluginManager restored;
    PULSE_CHECK(builtin::registerExamplePlugins(restored).ok);
    PULSE_CHECK(restored.loadState(manager.saveState(), &error));
    PULSE_CHECK(restored.isEnabled(builtin::kThemePluginId));
    PULSE_CHECK(restored.isEnabled(builtin::kAnalyzerPluginId));
    expectContains(manager.report(builtin::kAnalyzerPluginId), "Replay Consistency Analyzer");
    expectContains(manager.report(builtin::kAnalyzerPluginId), "Status: enabled");
    expectContains(manager.report(builtin::kAnalyzerPluginId), "replay-analyzer:org.pulse.builtin.analyzer.summary.consistency");
}


