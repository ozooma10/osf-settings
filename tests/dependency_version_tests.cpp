#include "Diagnostics/ModIssue.h"
#include "Settings/SettingsJson.h"
#include "Settings/SettingsSchema.h"
#include "Settings/SettingsStore.h"

#include <chrono>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>
#include <nlohmann/json.hpp>

int TestDependencyVersions()
{
    using namespace OSFSettings;
    using Json = nlohmann::ordered_json;
    int checks{};
    const auto check = [&](bool passed, const char* message) {
        if (!passed) throw std::runtime_error(message);
        ++checks;
    };
    const auto version = [](const char* text) { return *SettingsVersion::Parse(text); };
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    std::string error;
    const auto parse = [&](const Json& source, std::string_view id = "sample") {
        return SettingsJson::ParseSchema(source, id, error);
    };

    check(version("1.10.0") > version("1.9.0"), "minor versions compare numerically");
    check(version("1.9.10") > version("1.9.2"), "patch versions compare numerically");
    check(version("2.0.0") > version("1.65535.65535"), "major versions take precedence");
    for (const auto* text : { "0.0.0", "1.0.0", "65535.65535.65535" }) {
        const auto parsedVersion = SettingsVersion::Parse(text);
        check(parsedVersion && parsedVersion->String() == text, "valid release versions round-trip");
    }
    const Json minimal = {{ "groups", Json::object() }};
    for (const auto& invalid : { Json(nullptr), Json(true), Json(1.2), Json(1), Json::array(), Json::object(),
        Json(""), Json("1"), Json("1.2"), Json("1.2.3.4"), Json("1..3"), Json("1.2."), Json(".2.3"),
        Json("01.2.3"), Json("1.02.3"), Json("1.2.03"), Json("-1.2.3"), Json("+1.2.3"),
        Json("1.2.3-beta"), Json("1.2.3+build"), Json("v1.2.3"), Json(" 1.2.3"), Json("1.2.3 "),
        Json("65536.0.0"), Json("1.99999999999999999999.0"), Json(std::string("1.2.3\0", 6)) }) {
        auto malformed = minimal;
        malformed["version"] = invalid;
        check(!parse(malformed) && has(error, "version"), "malformed release versions report a schema error");
    }
    auto legacy = minimal;
    legacy["expectedSettingsVersion"] = "9.9.9";
    const auto legacyParsed = parse(legacy);
    check(legacyParsed && legacyParsed->dependencies.at("osfsettings").minimum == version("9.9.9"),
        "a 1.1 expectedSettingsVersion is read as the osfsettings dependency");
    legacy["dependencies"] = {{ "osfsettings", "1.2.0" }};
    check(parse(legacy)->dependencies.at("osfsettings").minimum == version("1.2.0"), "an explicit osfsettings dependency wins");
    legacy["expectedSettingsVersion"] = "1.2";
    check(!parse(legacy) && has(error, "expectedSettingsVersion"), "a malformed expectedSettingsVersion still fails, as in 1.1");

    const Json document ={{ "title", "First mod" }, { "version", "1.0.0" }, { "nexusModId", 42 },
        { "dependencies", {{ "osfui", "2.1.0" }} }, { "groups", Json::object() }};
    const auto parsed = parse(document);
    check(parsed && parsed->version == version("1.0.0") && parsed->nexusModId == 42 &&
        parsed->dependencies.size() == 1 && parsed->dependencies.at("osfui").minimum == version("2.1.0"),
        "own version, Nexus ID and dependencies load");

    for (const auto* id : { "../outside", "bad/id", "con", "internal" }) {
        auto invalid = document;
        invalid["dependencies"] = {{ id, "1.0.0" }};
        check(!parse(invalid), "invalid dependency mod IDs are rejected");
    }
    for (const auto& bad : { Json("v2.1.0"), Json("2.1.0-beta"), Json("2.01.0"), Json(2), Json("**"), Json::array(),
        Json{{ "version", "2.1" }}, Json{{ "nexusModId", -1 }}, Json{{ "nexusModId", "17711" }}, Json{{ "minimum", "2.0.0" }} }) {
        auto invalid = document;
        invalid["dependencies"]["osfui"] = bad;
        check(!parse(invalid), "invalid dependency versions are rejected");
    }
    auto forms = document;
    forms["dependencies"] = {{ "anyversion", "*" }, { "linked", {{ "version", "2.0.0" }, { "nexusModId", 17711 }} },
        { "linkedany", {{ "nexusModId", 5 }} }, { "empty", Json::object() }};
    const auto formsParsed = parse(forms);
    check(formsParsed && !formsParsed->dependencies.at("anyversion").minimum && !formsParsed->dependencies.at("empty").minimum &&
        formsParsed->dependencies.at("linked").minimum == version("2.0.0") && formsParsed->dependencies.at("linked").nexusModId == 17711 &&
        !formsParsed->dependencies.at("linkedany").minimum && formsParsed->dependencies.at("linkedany").nexusModId == 5,
        "\"*\" and the object form load, with an optional version and Nexus ID");
    {
        ModSettings any{ .schema = *formsParsed };
        any.schema.dependencies = {{ "anyversion", {} }, { "linked", { version("2.0.0"), false, 17711 } }};
        std::vector<ModSettings> stackAny{ any };
        auto found = DependencyIssues(stackAny);
        const auto byId = [&](const char* id) { return std::ranges::find(found, std::string("dependency:") + id, &ModIssue::id); };
        check(found.size() == 2 && byId("anyversion")->nextSteps == "Install anyversion." && byId("anyversion")->requiredVersion.empty() &&
            byId("anyversion")->nexusModId == 0 && byId("linked")->nexusModId == 17711 && byId("linked")->requiredVersion == "2.0.0",
            "a missing any-version dependency asks only for installation, and a consumer's Nexus ID links a missing provider");
        ModSettings installed;
        installed.schema.id = "anyversion";
        installed.schema.version = version("0.1.0");
        ModSettings linkedProvider;
        linkedProvider.schema.id = linkedProvider.schema.title = "linked";
        linkedProvider.schema.version = version("1.0.0");
        stackAny.push_back(installed);
        stackAny.push_back(linkedProvider);
        found = DependencyIssues(stackAny);
        check(found.size() == 1 && found[0].id == "dependency:linked" && found[0].nexusModId == 17711,
            "any installed version satisfies \"*\", and an outdated provider without its own ID uses the consumer's");
        stackAny.back().schema.nexusModId = 99;
        check(DependencyIssues(stackAny)[0].nexusModId == 99, "a provider's own Nexus ID wins over a consumer's");
    }
    for (const auto& bad : { Json(-1), Json(1.5), Json(4294967296ULL) }) {
        auto invalid = document;
        invalid["nexusModId"] = bad;
        check(!parse(invalid), "invalid Nexus IDs are rejected");
    }
    const auto plain = parse(Json{{ "groups", Json::object() }});
    check(plain && !plain->version && plain->dependencies.empty(), "manifests without the new fields still load");

    auto second = document;
    second["title"] = "Second mod";
    second["dependencies"]["osfui"] = "2.10.0";
    const Json provider = {{ "title", "OSF UI" }, { "version", "2.0.0" }, { "nexusModId", 17711 }, { "groups", Json::object() }};
    std::vector<ModSettings> mods{ { .schema = *parsed }, { .schema = *parse(second, "second") }, { .schema = *parse(provider, "osfui") } };
    auto issues = DependencyIssues(mods);
    check(issues.size() == 1 && issues[0].id == "dependency:osfui" && issues[0].nexusModId == 17711 &&
        issues[0].title == "OSF UI update recommended", "an old provider is reported with its own mod page");
    check(issues[0].affectedMods == std::vector<std::string>{ "First mod", "Second mod" } && has(issues[0].nextSteps, "2.10.0") &&
        issues[0].installedVersion == "2.0.0" && issues[0].reason.empty() && !issues[0].note.empty(),
        "all unmet consumers are attributed and the highest version is requested");
    mods.back().schema.version = version("2.1.0");
    issues = DependencyIssues(mods);
    check(issues.size() == 1 && issues[0].affectedMods == std::vector<std::string>{ "Second mod" }, "satisfied consumers are omitted");
    for (const auto* current : { "2.10.0", "3.0.0" }) {
        mods.back().schema.version = version(current);
        check(DependencyIssues(mods).empty(), "equal and newer providers have no warning");
    }
    mods.back().schema.version.reset();
    check(DependencyIssues(mods).empty(), "an unversioned provider cannot be compared and is not reported");
    mods.pop_back();
    issues = DependencyIssues(mods);
    check(issues.size() == 1 && issues[0].title == "osfui is missing" && issues[0].nexusModId == 0 &&
        has(issues[0].nextSteps, "2.10.0") && has(issues[0].reason, "osfui.json"), "a missing provider is reported by id");
    check(DependencyIssues({}).empty(), "no declarations produces no warnings");

    // OSF Settings is an ordinary dependency once the running version is stamped on its manifest.
    std::ifstream builtIn("data/SFSE/Plugins/OSF/Settings/schemas/osfsettings.json");
    std::vector<ModSettings> stack{ { .schema = *SettingsJson::ParseSchema(builtIn, "osfsettings", error) } };
    stack.back().schema.version = version("1.1.2");
    auto consumer = document;
    consumer["dependencies"] = {{ "osfsettings", "1.2.0" }};
    stack.push_back({ .schema = *parse(consumer) });
    issues = DependencyIssues(stack);
    check(issues.size() == 1 && issues[0].id == "dependency:osfsettings" && issues[0].title == "OSF Settings update recommended" &&
        issues[0].installedVersion == "1.1.2" && has(issues[0].nextSteps, "1.2.0"), "an old OSF Settings is reported like any provider");
    stack.front().schema.version = version("1.2.0");
    check(DependencyIssues(stack).empty(), "a current OSF Settings satisfies its consumers");

    // Releases already on Nexus: OSF UI 2.0 ships an unversioned manifest, OSF Animation 1.4 ships none.
    const auto unversionedUI = *parse(Json{{ "title", "OSF UI" }, { "groups", Json::object() }}, "osfui");
    const auto stampedIssues = [&](const char* ui, const char* animation, const ModSchema* manifest) {
        std::vector<const ModSchema*> schemas{ &stack.front().schema };
        if (manifest) schemas.push_back(manifest);
        std::vector<LoadedPlugin> plugins{ { "osfsettings", "OSF Settings", 18326, version("1.3.1"), std::nullopt } };
        if (ui) plugins.push_back({ "osfui", "OSF UI", 17711, version(ui), version("2.1.1") });
        if (animation) plugins.push_back({ "osf.animation.engine", "OSF Animation", 17457, version(animation), version("2.1.0") });
        const auto storage = StampLoadedPlugins(schemas, plugins);
        return DependencyIssues(schemas, {});
    };
    issues = stampedIssues("2.0.0", "1.4.0", &unversionedUI);
    check(issues.size() == 2 && issues[0].id == "dependency:osf.animation.engine" && issues[0].installedVersion == "1.4.0" &&
        issues[0].requiredVersion == "2.1.0" && issues[0].nexusModId == 17457 && issues[0].title == "OSF Animation update recommended",
        "an old plugin without a manifest is reported from its DLL release");
    check(issues[1].id == "dependency:osfui" && issues[1].installedVersion == "2.0.0" && issues[1].requiredVersion == "2.1.1" &&
        issues[1].nexusModId == 17711 && issues[1].affectedMods == std::vector<std::string>{ "OSF Settings" },
        "an old plugin with an unversioned manifest is reported with a Nexus link");
    check(stampedIssues("2.1.0", "2.0.0", &unversionedUI).size() == 2, "previous releases below the new floor are reported");
    check(stampedIssues("2.1.1", "2.1.0", &unversionedUI).empty(), "current plugins have no warning");
    check(stampedIssues(nullptr, nullptr, nullptr).empty(), "plugins that are not loaded are not reported as missing");

    DependencyVersions retained;
    auto future = consumer;
    future["dependencies"]["osfsettings"] = "2.0.0";
    future["groups"]["General"] = Json::array({{{"key", "new"}, {"type", "future-control"}, {"default", true}}});
    check(!SettingsJson::ParseSchema(future, "future", error, &retained) && retained.at("osfsettings").minimum == version("2.0.0"),
        "unsupported controls retain validated dependency metadata");
    auto newerFormat = future;
    newerFormat["schemaVersion"] = 2;
    check(!SettingsJson::ParseSchema(newerFormat, "future", error, &retained) &&
        has(error, "schemaVersion") && retained.at("osfsettings").minimum == version("2.0.0"),
        "unsupported schema formats retain update guidance");
    std::istringstream duplicate(R"({"groups":{"General":[],"General":[]},"dependencies":{"osfsettings":"2.0.0"}})");
    check(!SettingsJson::ParseSchema(duplicate, "future", error, &retained) && has(error, "duplicate group"),
        "duplicate groups fail as soon as they are read");
    auto malformedDependencies = future;
    for (const char* ambiguous : {
        R"({"dependencies":{"osfui":"2.0.0","osfui":"1.0.0"},"groups":{}})",
        R"({"dependencies":{"osfui":"2.0.0"},"dependencies":{"osfui":"1.0.0"},"groups":{}})" }) {
        std::istringstream input(ambiguous);
        check(!SettingsJson::ParseSchema(input, "future", error, &retained) && has(error, "duplicate dependenc") && retained.empty(),
            "ambiguous dependency metadata fails without publishing either version");
    }
    malformedDependencies["dependencies"]["osfui"] = "invalid";
    check(!SettingsJson::ParseSchema(malformedDependencies, "future", error, &retained) && retained.empty(),
        "invalid dependency metadata does not leak a partially validated map");
    retained["stale"] = { version("1.0.0") };
    std::istringstream malformedJson(R"({"dependencies":{"osfsettings":"2.0.0"},)");
    check(!SettingsJson::ParseSchema(malformedJson, "future", error, &retained) && retained.empty(),
        "malformed JSON clears previous metadata without inventing dependencies");
    retained["stale"] = { version("1.0.0") };
    check(SettingsJson::ParseSchema(Json{{"groups", Json::object()}}, "plain", error, &retained).has_value() && retained.empty(),
        "omitted dependencies clear previous metadata");

    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() /
        ("osf-dependencies-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        fs::path root;
        ~Cleanup() {
            std::error_code ignored;
            for (const auto* path : {"schemas/osfsettings.json", "schemas/future.json", "schemas", ""})
                fs::remove(root / path, ignored);
        }
    } cleanup{root};
    fs::create_directories(root / "schemas");
    { std::ofstream out(root / "schemas/osfsettings.json"); out << R"({"version":"1.2.0","groups":{}})"; }
    { std::ofstream out(root / "schemas/future.json"); out << future; }
    SettingsStore failedStore;
    failedStore.LoadAll(root / "schemas", root / "values");
    check(failedStore.Mods().size() == 1 && failedStore.LoadErrors().size() == 1 &&
        failedStore.LoadErrors()[0].dependencies.at("osfsettings").minimum == version("2.0.0"),
        "file discovery retains a failed consumer's dependencies");
    issues = DependencyIssues(failedStore.Mods(), failedStore.LoadErrors());
    check(issues.size() == 1 && issues[0].id == "dependency:osfsettings" &&
        issues[0].affectedMods == std::vector<std::string>{ "future.json" } && issues[0].requiredVersion == "2.0.0" &&
        SchemaLoadIssues(failedStore.LoadErrors()).size() == 1,
        "a broken consumer reports both its schema error and actionable update guidance");
    auto satisfied = failedStore.Mods();
    satisfied[0].schema.version = version("2.0.0");
    check(DependencyIssues(satisfied, failedStore.LoadErrors()).empty(), "failed consumers do not warn about satisfied dependencies");
    ModSettings dependent;
    dependent.schema.id = dependent.schema.title = "pack";
    dependent.schema.dependencies["future"] = { version("1.0.0") };
    satisfied.push_back(dependent);
    check(DependencyIssues(satisfied).size() == 1 && DependencyIssues(satisfied, failedStore.LoadErrors()).empty(),
        "a provider whose settings file failed to load is not reported as missing");
    { std::ofstream out(root / "schemas/future.json"); out << R"({"groups":{}})"; }
    failedStore.LoadAll(root / "schemas", root / "values");
    check(failedStore.LoadErrors().empty() && DependencyIssues(failedStore.Mods(), failedStore.LoadErrors()).empty(),
        "repairing and reloading a schema removes its obsolete dependency warnings");

    for (const auto* file : { "examples/dependencies/osf-stack.json", "examples/dependencies/sample-pack.json" }) {
        std::ifstream input(file);
        check(SettingsJson::ParseSchema(input, std::filesystem::path(file).stem().string(), error).has_value(),
            "shipped dependency examples load through the source parser");
    }
    return checks;
}
