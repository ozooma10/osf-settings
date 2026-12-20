#include "Settings/SettingsJson.h"
#include "Menu/FloatSlider.h"
#include "Settings/SettingsStore.h"
#include "Settings/ThemeStore.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <latch>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#endif

// This suite tests persistence, not the game's keyboard-name table. The authored
// learning fixture has one F4 key default; fail on unexpected engine lookups.
namespace OSFSettings
{
    std::optional<std::uint32_t> KeyCodeFromName(std::string_view name)
    {
        if (name == "F4") return 0x73;
        throw std::runtime_error("unexpected key-name lookup in storage fixture");
    }
    bool IsBindableKey(std::uint32_t code) { return code == 0x73; }
}

namespace
{
    namespace fs = std::filesystem;
    using Json = nlohmann::ordered_json;
    using OSFSettings::SettingValue;
    int checks{};
    int failures{};

    void Check(bool condition, const char* message)
    {
        ++checks;
        if (!condition) {
            ++failures;
            std::cerr << "FAIL: " << message << '\n';
        }
    }



    void Reject(const Json& document, std::string_view expectedError)
    {
        std::string error;
        const auto schema = OSFSettings::SettingsJson::ParseSchema(document, "learning", error);
        ++checks;
        if (schema || error.find(expectedError) == std::string::npos) {
            ++failures;
            std::cerr << "FAIL: expected rejection containing '" << expectedError << "', got '" << error << "'\n";
        }
    }

    void Write(const fs::path& path, const std::string& text)
    {
        std::ofstream output(path);
        output << text;
        output.close();
        if (!output) throw std::runtime_error("could not write test fixture: " + path.string());
    }

    std::string Read(const fs::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("could not read test fixture: " + path.string());
        return { std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
    }

    void TestIntegers(const Json& example)
    {
        auto schema = example;

        schema["groups"]["General"].push_back({ { "key", "counter" }, { "type", "int" }, { "default", 0 } });
        std::string error;
        const auto parsed = OSFSettings::SettingsJson::ParseSchema(schema, "learning", error);
        Check(parsed.has_value() && error.empty(), "a schema can mix booleans and integers");
        if (!parsed) return;
        const auto* limit = parsed->FindSetting("notificationLimit");
        const auto* integer = limit ? std::get_if<OSFSettings::IntDefinition>(&limit->definition) : nullptr;
        Check(integer && integer->defaultValue == 3 && integer->minimum == 1 && integer->maximum == 10,
            "integer definition, default, and inclusive bounds are loaded");

        const std::vector<Json> invalidDefaults{ true, 3.0, 3.5, "3", nullptr, 0, 11,
            std::numeric_limits<std::uint64_t>::max() };
        for (const auto& value : invalidDefaults) {
            auto document = schema;
            document["groups"]["General"][1]["default"] = value;
            Reject(document, "default must be an integer within its bounds");
        }
        auto document = schema;
        document["groups"]["General"][1].erase("default");
        Reject(document, "default must be an integer within its bounds");
        document = schema;
        document["groups"]["General"][1]["min"] = 11;
        Reject(document, "min must not exceed max");
        for (const auto* bound : { "min", "max" }) {
            for (const auto& value : std::vector<Json>{ true, 1.0, "1", nullptr, std::numeric_limits<std::uint64_t>::max() }) {
                document = schema;
                document["groups"]["General"][1][bound] = value;
                Reject(document, std::string(bound) + " must be a signed 64-bit integer");
            }
        }
        const std::int64_t exactValues[]{ std::numeric_limits<std::int64_t>::min(),
            -9007199254740993LL, 0, 9007199254740993LL, std::numeric_limits<std::int64_t>::max() };
        for (const auto value : exactValues) {
            document = schema;
            auto& setting = document["groups"]["General"][1];
            setting.erase("min"); setting.erase("max"); setting["default"] = value;
            const auto unbounded = OSFSettings::SettingsJson::ParseSchema(Json::parse(document.dump()), "learning", error);
            Check(unbounded && unbounded->FindSetting("notificationLimit")->DefaultValue() == SettingValue{ value },
                "unbounded defaults preserve signed 64-bit integers, including values beyond double precision");
        }
        for (const auto* absent : { "min", "max" }) {
            document = schema;
            document["groups"]["General"][1].erase(absent);
            Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "each integer bound is optional");
        }
        document = schema;
        document["groups"]["General"][1]["min"] = 3;
        document["groups"]["General"][1]["max"] = 3;
        Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "equal bounds allow their one valid integer");

        const auto run = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto root = fs::current_path() / "build" / "tests" / "integers" / run;
        const auto schemas = root / "schemas";
        const auto values = root / "values";
        const auto valuesFile = values / "learning.json";
        fs::create_directories(schemas);
        Write(schemas / "learning.json", schema.dump(2));
        OSFSettings::SettingsStore store;
        store.LoadAll(schemas, values);
        Check(store.LoadErrors().empty() && store.GetValue("learning", "notificationLimit") == SettingValue{ std::int64_t{3} } &&
            store.GetValue("learning", "counter") == SettingValue{ std::int64_t{0} }, "integer defaults load without a saved file");
        Check(!store.Set("learning", "notificationLimit", false).ok() &&
            !store.Set("learning", "notifications", std::int64_t{1}).ok() && !fs::exists(values),
            "boolean and integer settings reject each other's value types without writing");
        OSFSettings::SettingsStore restarted;
        for (const std::int64_t value : { 1, 10, 7 }) {
            Check(store.Set("learning", "notificationLimit", value).ok(), "integer edits accept both bounds and an interior value");
            restarted.LoadAll(schemas, values);
            Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notificationLimit") == SettingValue{ value },
                "accepted integer edits survive reloading");
        }
        const auto committed = Read(valuesFile);
        for (const auto value : { SettingValue{ true }, SettingValue{ std::int64_t{0} }, SettingValue{ std::int64_t{11} } }) {
            const auto result = store.Set("learning", "notificationLimit", value);
            Check(!result.ok() && !result.error.empty() && Read(valuesFile) == committed &&
                store.GetValue("learning", "notificationLimit") == SettingValue{ std::int64_t{7} },
                "invalid integer edits preserve both the live value and saved file");
        }
        for (const auto value : exactValues) {
            Check(store.Set("learning", "counter", value).ok(), "the native store accepts the full signed 64-bit range");
            restarted.LoadAll(schemas, values);
            const auto saved = Json::parse(Read(valuesFile));
            Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "counter") == SettingValue{ value } &&
                saved["values"]["counter"].is_number_integer() && saved["values"]["counter"].get<std::int64_t>() == value,
                "JSON saving and loading preserve all integer bits");
        }
        Check(store.Set("learning", "notifications", false).ok(), "booleans can still be saved in a mixed mod");
        restarted.LoadAll(schemas, values);
        Check(restarted.GetValue("learning", "notificationLimit") == SettingValue{ std::int64_t{7} } &&
            restarted.GetValue("learning", "counter") == SettingValue{ std::numeric_limits<std::int64_t>::max() } &&
            restarted.GetValue("learning", "notifications") == SettingValue{ false }, "saving a boolean preserves neighboring integers");
        for (const auto& value : invalidDefaults) {
            const Json saved = { { "formatVersion", 1 }, { "values", { { "notificationLimit", value }, { "notifications", false } } } };
            Write(valuesFile, saved.dump());
            restarted.LoadAll(schemas, values);
            Check(restarted.GetValue("learning", "notificationLimit") == SettingValue{ std::int64_t{3} } &&
                restarted.GetValue("learning", "notifications") == SettingValue{ false } &&
                restarted.LoadErrors().size() == 1 && restarted.LoadErrors()[0].file == valuesFile && !restarted.LoadErrors()[0].schema &&
                restarted.LoadErrors()[0].message.find("notificationLimit") != std::string::npos && Read(valuesFile) == saved.dump(),
                "invalid saved integers retain defaults, report their key as a values error, and preserve valid neighbors and the file");
        }
        Write(valuesFile, Json{ { "formatVersion", 1 }, { "values", { { "notifications", false } } } }.dump());
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notificationLimit") == SettingValue{ std::int64_t{3} },
            "an integer missing from saved values retains its default");
        std::cout << "Integer probe: default=3, bounds=1..10, exact signed 64-bit save/reload verified\n";
    }

    void TestPreviews()
    {
        std::string error;
        const Json valid = {
            { "title", "Ray Tracing" },
            { "groups", {
                { "Lighting", {
                    {
                        { "key", "rtReflections" }, { "type", "bool" }, { "default", false },
                        { "preview", { { "false", "Textures\\RT\\Reflections_Off.DDS" }, { "true", "textures/rt/reflections_on.dds" } } }
                    },
                    {
                        { "key", "rtMultiBool" }, { "type", "bool" }, { "default", false },
                        { "preview", {
                            { "false", Json::array({
                                Json{ { "path", "Textures\\RT\\NA_Off.dds" }, { "label", "New Atlantis" } },
                                "textures/rt/neon_off.dds"
                            }) },
                            { "true", Json{ { "path", "textures/rt/na_on.dds" }, { "label", "New Atlantis" } } }
                        } }
                    },
                    {
                        { "key", "rtShadows" }, { "type", "bool" }, { "default", true },
                        { "preview", { { "true", "interface/rt/shadows_on.dds" } } }
                    },
                    {
                        { "key", "giQuality" }, { "type", "enum" }, { "default", "medium" },
                        { "options", { { "less", "Less" }, { "medium", "Medium" }, { "maximum", "Maximum" } } },
                        { "preview", {
                            { "less", "textures/rt/gi_low.dds" },
                            { "maximum", Json::array({
                                Json{ { "path", "Interface\\RT\\GI_Max_NA.dds" }, { "label", "New Atlantis" } },
                                Json{ { "path", "textures/rt/gi_max_neon.dds" }, { "label", "Neon" } }
                            }) }
                        } }
                    },
                    { { "key", "exposure" }, { "type", "int" }, { "default", 0 }, { "min", -5 }, { "max", 5 }, { "preview", "textures/rt/exposure.dds" } },
                    { { "key", "exposureMulti" }, { "type", "int" }, { "default", 0 }, { "min", -5 }, { "max", 5 },
                        { "preview", Json::array({
                            Json{ { "path", "textures/rt/day.dds" }, { "label", "Daytime" } },
                            "interface/rt/night.dds"
                        }) } },
                    { { "key", "bounceGain" }, { "type", "float" }, { "default", 1.0 }, { "preview", "interface/rt/gain.dds" } },
                    { { "key", "preset" }, { "type", "string" }, { "default", "cinematic" }, { "preview", "textures/rt/preset.dds" } },
                    { { "key", "toggleKey" }, { "type", "key" }, { "default", "F4" }, { "preview", "textures/rt/key.dds" } },
                    { { "key", "staticBool" }, { "type", "bool" }, { "default", true }, { "preview", "textures/rt/static_bool.dds" } },
                    { { "key", "staticEnum" }, { "type", "enum" }, { "default", "a" }, { "options", { "a", "b" } }, { "preview", "textures/rt/static_enum.dds" } }
                } }
            } }
        };
        const auto parsed = OSFSettings::SettingsJson::ParseSchema(valid, "rtmod", error);
        Check(parsed.has_value() && error.empty(), "valid static, per-value, and multi-image preview paths parse across all setting types");
        if (parsed) {
            const auto* refl = parsed->FindSetting("rtReflections");
            const auto* reflBool = refl ? std::get_if<OSFSettings::BoolDefinition>(&refl->definition) : nullptr;
            Check(refl && refl->preview.empty() && reflBool &&
                reflBool->previewFalse.size() == 1 && reflBool->previewFalse[0].path == "Textures/RT/Reflections_Off.DDS" && reflBool->previewFalse[0].label.empty() &&
                reflBool->previewTrue.size() == 1 && reflBool->previewTrue[0].path == "textures/rt/reflections_on.dds" && reflBool->previewTrue[0].label.empty(),
                "bool per-value previews normalize backslashes and populate previewFalse/previewTrue");

            const auto* multiBool = parsed->FindSetting("rtMultiBool");
            const auto* multiBoolDef = multiBool ? std::get_if<OSFSettings::BoolDefinition>(&multiBool->definition) : nullptr;
            Check(multiBoolDef && multiBoolDef->previewFalse.size() == 2 &&
                multiBoolDef->previewFalse[0].path == "Textures/RT/NA_Off.dds" && multiBoolDef->previewFalse[0].label == "New Atlantis" &&
                multiBoolDef->previewFalse[1].path == "textures/rt/neon_off.dds" && multiBoolDef->previewFalse[1].label.empty() &&
                multiBoolDef->previewTrue.size() == 1 && multiBoolDef->previewTrue[0].path == "textures/rt/na_on.dds" &&
                multiBoolDef->previewTrue[0].label == "New Atlantis",
                "bool preview maps support arrays and labeled preview entry objects");

            const auto* shadows = parsed->FindSetting("rtShadows");
            const auto* shadowsBool = shadows ? std::get_if<OSFSettings::BoolDefinition>(&shadows->definition) : nullptr;
            Check(shadowsBool && shadowsBool->previewFalse.empty() &&
                shadowsBool->previewTrue.size() == 1 && shadowsBool->previewTrue[0].path == "interface/rt/shadows_on.dds",
                "bool preview maps may specify only one branch");

            const auto* gi = parsed->FindSetting("giQuality");
            const auto* giEnum = gi ? std::get_if<OSFSettings::EnumDefinition>(&gi->definition) : nullptr;
            Check(gi && gi->preview.empty() && giEnum && giEnum->options.size() == 3 &&
                giEnum->options[0].preview.size() == 1 && giEnum->options[0].preview[0].path == "textures/rt/gi_low.dds" &&
                giEnum->options[1].preview.empty() &&
                giEnum->options[2].preview.size() == 2 &&
                giEnum->options[2].preview[0].path == "Interface/RT/GI_Max_NA.dds" && giEnum->options[2].preview[0].label == "New Atlantis" &&
                giEnum->options[2].preview[1].path == "textures/rt/gi_max_neon.dds" && giEnum->options[2].preview[1].label == "Neon",
                "enum per-value previews support both single paths and multi-scene arrays");

            const auto* expMulti = parsed->FindSetting("exposureMulti");
            Check(expMulti && expMulti->preview.size() == 2 &&
                expMulti->preview[0].path == "textures/rt/day.dds" && expMulti->preview[0].label == "Daytime" &&
                expMulti->preview[1].path == "interface/rt/night.dds" && expMulti->preview[1].label.empty(),
                "static preview arrays preserve paths and optional labels");

            Check(parsed->FindSetting("exposure")->preview.size() == 1 && parsed->FindSetting("exposure")->preview[0].path == "textures/rt/exposure.dds" &&
                parsed->FindSetting("bounceGain")->preview.size() == 1 && parsed->FindSetting("bounceGain")->preview[0].path == "interface/rt/gain.dds" &&
                parsed->FindSetting("preset")->preview.size() == 1 && parsed->FindSetting("preset")->preview[0].path == "textures/rt/preset.dds" &&
                parsed->FindSetting("toggleKey")->preview.size() == 1 && parsed->FindSetting("toggleKey")->preview[0].path == "textures/rt/key.dds" &&
                parsed->FindSetting("staticBool")->preview.size() == 1 && parsed->FindSetting("staticBool")->preview[0].path == "textures/rt/static_bool.dds" &&
                parsed->FindSetting("staticEnum")->preview.size() == 1 && parsed->FindSetting("staticEnum")->preview[0].path == "textures/rt/static_enum.dds",
                "static string previews are supported on all six setting types");
        }

        const auto single = [](Json control) {
            return Json{ { "groups", { { "General", Json::array({ std::move(control) }) } } } };
        };

        Reject(single({ { "type", "action" }, { "id", "rebuild" }, { "label", "Rebuild" }, { "preview", "textures/rt/a.dds" } }),
            "actions do not have a preview");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", 42 } }),
            "preview must be");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", Json::object() } }),
            "preview map must not be empty");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", Json::array() } }),
            "preview array must not be empty");
        {
            Json tooMany = Json::array();
            for (int i = 0; i < 33; ++i) tooMany.push_back("textures/rt/img_" + std::to_string(i) + ".dds");
            Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", std::move(tooMany) } }),
                "at most 32 images");
        }
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true },
            { "preview", Json::array({ Json{ { "path", "textures/rt/a.dds" }, { "extra", "bad" } } }) } }),
            "preview entry has an unknown field");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true },
            { "preview", Json::array({ Json{ { "label", "Missing path" } } }) } }),
            "preview entry must include a path");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true },
            { "preview", Json::array({ Json{ { "path", "textures/rt/a.dds" }, { "label", "Line1\nLine2" } } }) } }),
            "preview label must be single-line UTF-8");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true },
            { "preview", Json::array({ Json{ { "path", "textures/rt/a.dds" }, { "label", 123 } } }) } }),
            "preview label must be a string");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true },
            { "preview", { { "true", Json::array() } } } }),
            "preview array must not be empty");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", { { "on", "textures/rt/a.dds" } } } }),
            "bool preview keys must be");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", { { "true", 123 } } } }),
            "preview must be a relative .dds path");
        Reject(single({ { "key", "e" }, { "type", "enum" }, { "default", "a" }, { "options", { "a", "b" } },
            { "preview", { { "c", "textures/rt/a.dds" } } } }), "preview key does not match an option");
        Reject(single({ { "key", "e" }, { "type", "enum" }, { "default", "a" }, { "options", { "a", "b" } },
            { "preview", { { "A", "textures/rt/a.dds" } } } }), "preview key does not match an option");
        Reject(single({ { "key", "e" }, { "type", "enum" }, { "default", "a" }, { "options", { "a", "b" } },
            { "preview", Json::object() } }), "preview map must not be empty");
        Reject(single({ { "key", "n" }, { "type", "int" }, { "default", 1 }, { "preview", { { "1", "textures/rt/a.dds" } } } }),
            "preview object is only supported for bool and enum settings");
        Reject(single({ { "key", "f" }, { "type", "float" }, { "default", 1.0 }, { "preview", { { "1", "textures/rt/a.dds" } } } }),
            "preview object is only supported for bool and enum settings");
        Reject(single({ { "key", "s" }, { "type", "string" }, { "default", "x" }, { "preview", { { "x", "textures/rt/a.dds" } } } }),
            "preview object is only supported for bool and enum settings");
        Reject(single({ { "key", "k" }, { "type", "key" }, { "default", "F4" }, { "preview", { { "F4", "textures/rt/a.dds" } } } }),
            "preview object is only supported for bool and enum settings");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", "textures/rt/a.png" } }),
            "preview must be a relative .dds path");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", "meshes/rt/a.dds" } }),
            "preview must be a relative .dds path");
        Reject(single({ { "key", "b" }, { "type", "bool" }, { "default", true }, { "preview", "textures/.dds" } }),
            "preview must be a relative .dds path");

        // Stream parser must also reject duplicate keys inside preview objects and entry objects,
        // while allowing multiple preview entry objects inside arrays.
        std::istringstream dupPreview(R"({
            "groups": { "General": [{
                "key": "b", "type": "bool", "default": true,
                "preview": { "true": "textures/rt/a.dds", "true": "textures/rt/b.dds" }
            }] }
        })");
        error.clear();
        Check(!OSFSettings::SettingsJson::ParseSchema(dupPreview, "rtmod", error) &&
            error.find("duplicate preview key") != std::string::npos,
            "duplicate keys inside a preview object are rejected");

        std::istringstream dupEntryField(R"({
            "groups": { "General": [{
                "key": "b", "type": "bool", "default": true,
                "preview": { "true": [{ "path": "textures/rt/a.dds", "path": "textures/rt/b.dds" }] }
            }] }
        })");
        error.clear();
        Check(!OSFSettings::SettingsJson::ParseSchema(dupEntryField, "rtmod", error) &&
            error.find("duplicate preview field") != std::string::npos,
            "duplicate fields inside a preview entry object are rejected");

        std::istringstream multiEntryStream(R"({
            "groups": { "General": [{
                "key": "b", "type": "bool", "default": true,
                "preview": {
                    "false": [
                        { "path": "textures/rt/na_off.dds", "label": "New Atlantis" },
                        { "path": "textures/rt/neon_off.dds", "label": "Neon" }
                    ],
                    "true": [
                        { "path": "textures/rt/na_on.dds", "label": "New Atlantis" },
                        { "path": "textures/rt/neon_on.dds", "label": "Neon" }
                    ]
                }
            }] }
        })");
        error.clear();
        const auto parsedStream = OSFSettings::SettingsJson::ParseSchema(multiEntryStream, "rtmod", error);
        Check(parsedStream.has_value() && error.empty(),
            "stream parser accepts repeated path/label keys across distinct preview entry objects");

        std::istringstream staticArrayStream(R"({
            "groups": { "General": [{
                "key": "exposure", "type": "float", "default": 0.0,
                "preview": [
                    { "path": "textures/rt/na.dds", "label": "New Atlantis" },
                    { "path": "textures/rt/neon.dds", "label": "Neon" }
                ]
            }] }
        })");
        error.clear();
        const auto parsedStaticArray = OSFSettings::SettingsJson::ParseSchema(staticArrayStream, "rtmod", error);
        Check(parsedStaticArray.has_value() && error.empty() &&
            parsedStaticArray->FindSetting("exposure")->preview.size() == 2,
            "stream parser accepts top-level static preview arrays with multiple labeled objects");

        std::istringstream dupStaticArrayField(R"({
            "groups": { "General": [{
                "key": "exposure", "type": "float", "default": 0.0,
                "preview": [
                    { "path": "textures/rt/na.dds", "path": "textures/rt/neon.dds" }
                ]
            }] }
        })");
        error.clear();
        Check(!OSFSettings::SettingsJson::ParseSchema(dupStaticArrayField, "rtmod", error) &&
            error.find("duplicate preview field") != std::string::npos,
            "duplicate fields inside a top-level static preview array object are rejected");

        std::istringstream dupSingleEntryField(R"({
            "groups": { "General": [{
                "key": "b", "type": "bool", "default": true,
                "preview": { "true": { "path": "textures/rt/a.dds", "path": "textures/rt/b.dds" } }
            }] }
        })");
        error.clear();
        Check(!OSFSettings::SettingsJson::ParseSchema(dupSingleEntryField, "rtmod", error) &&
            error.find("duplicate preview field") != std::string::npos,
            "duplicate fields inside a single preview entry object in a map are rejected");
    }

    void TestFloatSlider(const Json& example)
    {
        std::string error;
        const auto schema = OSFSettings::SettingsJson::ParseSchema(example, "learning", error);
        const auto* setting = schema ? schema->FindSetting("notificationVolume") : nullptr;
        const auto* definition = setting ? std::get_if<OSFSettings::FloatDefinition>(&setting->definition) : nullptr;
        Check(definition && definition->defaultValue == 0.75 && definition->step == 0.05, "the shipped float has its declared default and step");
        if (!definition) return;
        const auto slider = OSFSettings::MakeFloatSlider(*definition);
        Check(slider && slider->minimum == 0 && slider->maximum == 100 && slider->step == 5 &&
            slider->scale == 100 && slider->steps == 20 && slider->decimals == 2, "volume uses twenty exact 0.05 increments and two decimal places");
        if (!slider) return;
        for (std::uint32_t position = 0; position <= slider->steps; ++position) {
            const double value = static_cast<double>(slider->minimum + position * slider->step) / static_cast<double>(slider->scale);
            Check(OSFSettings::IsValidValue(*setting, SettingValue{value}) && value == static_cast<double>(position) / 20.0,
                "every sample slider position is a valid canonical decimal, including both bounds");
        }
        const auto make = [](double minimum, double maximum, double step) {
            OSFSettings::FloatDefinition value;
            value.minimum = minimum; value.maximum = maximum; value.step = step;
            return OSFSettings::MakeFloatSlider(value);
        };
        const auto negative = make(-0.15, 0.35, 0.1);
        Check(negative && negative->minimum == -15 && negative->maximum == 35 && negative->step == 10 && negative->steps == 5,
            "negative decimal offsets are preserved even when more precise than the step");
        const auto partial = make(0.0, 1.0, 0.3);
        Check(partial && partial->steps == 4 && partial->minimum + (partial->steps - 1) * partial->step == 9 && partial->maximum == 10,
            "a non-divisible range ends with a shorter final step to its exact maximum");
        Check(make(0.0, 0.07, 0.01)->steps == 7, "binary division noise does not add an eighth step");
        Check(make(0.0, 1.0, 2.0)->steps == 1, "a step larger than the range still allows both endpoints");
        Check(make(0.0, 0.000000005, 0.000000001)->steps == 5, "nine-place decimal steps are supported");
        Check(make(0.0, 4294967295.0, 1.0)->steps == std::numeric_limits<std::uint32_t>::max(), "the vanilla uint32 step limit is supported");
        Check(!make(0.0, 4294967296.0, 1.0), "ranges exceeding the vanilla step count remain read-only");
        Check(!make(0.0, 1.0, 0.0000000001), "finer than nine-place decimal steps remain read-only");
        Check(!make(-9007199254740991.0, 9007199254740991.0, 9007199254740991.0), "scaled spans must also fit AS3's exact integer range");
        Check(!make(900719925474098.0, 900719925474099.0, 0.1), "steps smaller than double precision at the bounds remain read-only");
        Check(!make(1.0, 1.0, 0.1) && !make(2.0, 1.0, 0.1), "fixed and reversed ranges do not create sliders");
        Check(!make(0.0, 1.0, 0.0) && !make(0.0, 1.0, -1.0) && !make(0.0, 1.0, std::numeric_limits<double>::infinity()),
            "invalid increments do not create sliders");
        Check(!OSFSettings::MakeFloatSlider(OSFSettings::FloatDefinition{}), "unbounded floats do not create sliders");
        Check(OSFSettings::IsValidValue(*setting, SettingValue{0.733}), "editor increments do not reject an existing off-step value");
    }

    void TestFloats(const Json& example)
    {
        auto schema = example;
        const auto gainIndex = schema["groups"]["General"].size();
        schema["groups"]["General"].push_back({ { "key", "gain" }, { "type", "float" },
            { "default", 0.75 }, { "min", 0 }, { "max", 1.0 } });
        schema["groups"]["General"].push_back({ { "key", "scale" }, { "type", "float" }, { "default", 0.0 } });
        std::string error;
        const auto parsed = OSFSettings::SettingsJson::ParseSchema(schema, "learning", error);
        Check(parsed.has_value() && error.empty(), "a schema can mix booleans, integers, and floats");
        if (!parsed) return;
        const auto* gain = parsed->FindSetting("gain");
        const auto* floating = gain ? std::get_if<OSFSettings::FloatDefinition>(&gain->definition) : nullptr;
        Check(floating && floating->defaultValue == 0.75 && floating->minimum == 0.0 && floating->maximum == 1.0 && floating->step == 0.1,
            "float definition, decimal default, and numeric inclusive bounds are loaded");
        if (!gain) return;

        const auto nan = std::numeric_limits<double>::quiet_NaN();
        const auto infinity = std::numeric_limits<double>::infinity();
        for (const auto& step : std::vector<Json>{ 0, -0.1, true, "0.1", nullptr, nan, infinity, -infinity }) {
            auto document = schema;
            document["groups"]["General"][gainIndex]["step"] = step;
            Reject(document, "step must");
        }
        const std::vector<Json> invalidDefaults{ true, "0.5", nullptr, -0.01, 1.01, Json::array(), Json::object(), nan, infinity, -infinity };
        for (const auto& value : invalidDefaults) {
            auto document = schema;
            document["groups"]["General"][gainIndex]["default"] = value;
            Reject(document, "default must be a finite number within its bounds");
        }
        auto document = schema;
        document["groups"]["General"][gainIndex].erase("default");
        Reject(document, "default must be a finite number within its bounds");
        document = schema;
        document["groups"]["General"][gainIndex]["min"] = 2.0;
        Reject(document, "min must not exceed max");
        for (const auto* bound : { "min", "max" }) {
            for (const auto& value : std::vector<Json>{ true, "1", nullptr, nan, infinity, -infinity }) {
                document = schema;
                document["groups"]["General"][gainIndex][bound] = value;
                Reject(document, std::string(bound) + " must be a finite number");
            }
            document = schema;
            document["groups"]["General"][gainIndex].erase(bound);
            Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "each float bound is optional");
        }
        document = schema;
        auto& fixed = document["groups"]["General"][gainIndex];
        fixed["min"] = 0.75; fixed["max"] = 0.75;
        Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "equal bounds allow their one valid float");
        document = schema;
        auto& negative = document["groups"]["General"][gainIndex];
        negative["default"] = -0.75; negative["min"] = -1; negative["max"] = -0.5;
        Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "float ranges and defaults can be negative");
        for (const auto* literal : { "0", "1", "1.0", "1e0", "0.1" }) {
            document = schema;
            const auto value = Json::parse(literal);
            document["groups"]["General"][gainIndex]["default"] = value;
            const auto decoded = OSFSettings::SettingsJson::ParseSchema(document, "learning", error);
            Check(decoded && decoded->FindSetting("gain")->DefaultValue() == SettingValue{ value.get<double>() },
                "integer, decimal, and exponent JSON defaults become doubles for float definitions");
        }
        document = schema;
        document["groups"]["General"][gainIndex + 1]["default"] = std::numeric_limits<std::uint64_t>::max();
        const auto wide = OSFSettings::SettingsJson::ParseSchema(document, "learning", error);
        Check(wide && wide->FindSetting("scale")->DefaultValue() == SettingValue{ static_cast<double>(std::numeric_limits<std::uint64_t>::max()) },
            "float JSON decoding is not limited by signed integer storage");

        const auto run = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto root = fs::current_path() / "build" / "tests" / "floats" / run;
        const auto schemas = root / "schemas";
        const auto values = root / "values";
        const auto valuesFile = values / "learning.json";
        fs::create_directories(schemas);
        Write(schemas / "learning.json", schema.dump(2));
        OSFSettings::SettingsStore store;
        store.LoadAll(schemas, values);
        Check(store.LoadErrors().empty() && store.GetValue("learning", "gain") == SettingValue{0.75} &&
            store.GetValue("learning", "scale") == SettingValue{0.0}, "bounded and unbounded float defaults load without a saved file");
        Check(!store.Set("learning", "gain", true).ok() && !store.Set("learning", "gain", std::int64_t{1}).ok() &&
            !store.Set("learning", "notifications", 1.0).ok() && !store.Set("learning", "notificationLimit", 3.0).ok() && !fs::exists(values),
            "native edits require the declared variant type, even for integral doubles");
        OSFSettings::SettingsStore restarted;
        for (const double value : { 0.0, 1.0, 0.1, std::nextafter(0.1, 1.0), 0.625 }) {
            Check(store.Set("learning", "gain", value).ok(), "float edits accept both bounds and interior decimal values");
            restarted.LoadAll(schemas, values);
            Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "gain") == SettingValue{value},
                "accepted float edits survive reload without rounding to a nearby double");
        }
        const auto committed = Read(valuesFile);
        for (const auto value : { SettingValue{true}, SettingValue{std::int64_t{1}}, SettingValue{std::nextafter(0.0, -1.0)},
            SettingValue{std::nextafter(1.0, 2.0)}, SettingValue{nan}, SettingValue{infinity}, SettingValue{-infinity} }) {
            const auto result = store.Set("learning", "gain", value);
            Check(!result.ok() && !result.error.empty() && Read(valuesFile) == committed &&
                store.GetValue("learning", "gain") == SettingValue{0.625}, "invalid float edits preserve the live value and saved file");
        }
        for (const double value : { nan, infinity, -infinity }) {
            Check(!store.Set("learning", "scale", value).ok(), "unbounded float settings also reject non-finite edits");
            Check(!OSFSettings::SettingsJson::SaveValues(valuesFile, { { "gain", value } }, error) &&
                error.find("value must be finite: gain") != std::string::npos && Read(valuesFile) == committed,
                "serialization rejects non-finite doubles before JSON can replace them with null");
        }
        for (const double value : { -std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
            std::numeric_limits<double>::min(), std::numeric_limits<double>::denorm_min(), -std::numeric_limits<double>::denorm_min(),
            std::nextafter(1.0, 2.0), -0.125, 0.0, 0.1 }) {
            Check(store.Set("learning", "scale", value).ok(), "unbounded float edits accept finite extremes and small fractions");
            restarted.LoadAll(schemas, values);
            const auto saved = Json::parse(Read(valuesFile));
            Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "scale") == SettingValue{value} &&
                saved["values"]["scale"].is_number_float() && saved["values"]["scale"].get<double>() == value,
                "finite doubles round trip as JSON numbers, including subnormal values");
        }
        Check(store.Set("learning", "notifications", false).ok() && store.Set("learning", "notificationLimit", std::int64_t{7}).ok(),
            "booleans and integers can still be edited beside floats");
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notifications") == SettingValue{false} &&
            restarted.GetValue("learning", "notificationLimit") == SettingValue{std::int64_t{7}} &&
            restarted.GetValue("learning", "gain") == SettingValue{0.625} && restarted.GetValue("learning", "scale") == SettingValue{0.1},
            "saving boolean and integer neighbors preserves decimal values");
        for (const auto* literal : { "0", "1", "1.0", "1e0", "0.1" }) {
            const auto value = Json::parse(literal);
            const Json saved = { { "formatVersion", 1 }, { "values", { { "gain", value } } } };
            Write(valuesFile, saved.dump());
            restarted.LoadAll(schemas, values);
            Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "gain") == SettingValue{value.get<double>()},
                "saved JSON integer and decimal literals load as doubles for float settings");
        }
        for (const auto& value : std::vector<Json>{ true, "0.5", nullptr, -0.01, 1.01, Json::array(), Json::object() }) {
            const Json saved = { { "formatVersion", 1 }, { "values", { { "gain", value }, { "notifications", false }, { "notificationLimit", 7 } } } };
            Write(valuesFile, saved.dump());
            restarted.LoadAll(schemas, values);
            Check(restarted.GetValue("learning", "gain") == SettingValue{0.75} && restarted.GetValue("learning", "notifications") == SettingValue{false} &&
                restarted.GetValue("learning", "notificationLimit") == SettingValue{std::int64_t{7}} && restarted.LoadErrors().size() == 1 &&
                restarted.LoadErrors()[0].file == valuesFile && restarted.LoadErrors()[0].message.find("gain") != std::string::npos && Read(valuesFile) == saved.dump(),
                "invalid saved floats retain defaults, report their key, and preserve valid neighbors and the file");
        }
        for (const auto* literal : { "NaN", "Infinity", "1e400" }) {
            const auto saved = std::string("{\"formatVersion\":1,\"values\":{\"gain\":") + literal + "}}";
            Write(valuesFile, "{\"formatVersion\":1,\"settings\":{\"learning\":" + saved + "}}");
            restarted.LoadAll(schemas, values);
            Check(restarted.GetValue("learning", "gain") == SettingValue{0.75} && restarted.LoadErrors().size() == 1 && Read(valuesFile) == "{\"formatVersion\":1,\"settings\":{\"learning\":" + saved + "}}",
                "malformed or overflowing JSON numbers are rejected without rewriting the file");
        }
        Write(valuesFile, Json{ { "formatVersion", 1 }, { "values", { { "notifications", false } } } }.dump());
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "gain") == SettingValue{0.75}, "an absent saved float retains its default");
        std::cout << "Float probe: default=0.75, bounds=0..1, finite validation and decimal save/reload verified\n";
    }

    void TestEnums(const Json& example)
    {
        auto schema = example;
        const auto& settings = schema["groups"]["General"];
        const auto modeEntry = std::ranges::find_if(settings, [](const Json& setting) { return setting["key"] == "notificationMode"; });
        const auto modeIndex = static_cast<std::size_t>(std::distance(settings.begin(), modeEntry));
        std::string error;
        const auto parsed = OSFSettings::SettingsJson::ParseSchema(schema, "learning", error);
        Check(parsed.has_value() && error.empty(), "a schema can mix enums with booleans, integers, and floats");
        if (!parsed) return;
        const auto* mode = parsed->FindSetting("notificationMode");
        const auto* enumeration = mode ? std::get_if<OSFSettings::EnumDefinition>(&mode->definition) : nullptr;
        Check(enumeration && enumeration->defaultValue.value == "normal" && mode->DefaultValue() == SettingValue{ OSFSettings::EnumValue{"normal"} },
            "enum defaults retain typed option identities");
        Check(enumeration && enumeration->options.size() == 3 &&
            enumeration->options[0].value == "quiet" && enumeration->options[0].label == "Quiet" &&
            enumeration->options[1].value == "normal" && enumeration->options[1].label == "Normal" &&
            enumeration->options[2].value == "verbose" && enumeration->options[2].label == "Verbose",
            "enum options preserve authored order and pair each value with its label");
        if (!enumeration) return;

        auto document = schema;
        document["groups"]["General"][modeIndex]["options"] = { "quiet", "normal", "verbose" };
        auto decoded = OSFSettings::SettingsJson::ParseSchema(document, "learning", error);
        Check(decoded && std::get<OSFSettings::EnumDefinition>(decoded->FindSetting("notificationMode")->definition).options[0].value == "quiet" &&
            std::get<OSFSettings::EnumDefinition>(decoded->FindSetting("notificationMode")->definition).options[0].label == "quiet",
            "string array options use each string as both value and label");
        document = schema;
        document["groups"]["General"][modeIndex]["options"] = { { "quiet", "" }, { "normal", "Same label" }, { "verbose", "Same label" } };
        decoded = OSFSettings::SettingsJson::ParseSchema(document, "learning", error);
        Check(decoded && std::get<OSFSettings::EnumDefinition>(decoded->FindSetting("notificationMode")->definition).options[0].label == "quiet",
            "empty labels use the option value and display labels need not be unique");
        document = schema;
        auto& emptyOption = document["groups"]["General"][modeIndex];
        emptyOption["default"] = "";
        emptyOption["options"] = { { "", "Use scene" }, { "normal", "Normal" } };
        decoded = OSFSettings::SettingsJson::ParseSchema(document, "learning", error);
        Check(decoded && decoded->FindSetting("notificationMode")->DefaultValue() == SettingValue{ OSFSettings::EnumValue{} } &&
            std::get<OSFSettings::EnumDefinition>(decoded->FindSetting("notificationMode")->definition).options[0].label == "Use scene",
            "empty enum values retain their label and may be the default");
        emptyOption["options"] = { "", "normal" };
        Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "enum arrays also accept an empty option value");
        emptyOption["options"] = { "", "" };
        Reject(document, "duplicate option");
        document = schema;
        auto& single = document["groups"]["General"][modeIndex];
        single["options"] = { { "normal", "Normal" } };
        Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "an enum object can have a single option");
        single["options"] = { "normal" };
        Check(OSFSettings::SettingsJson::ParseSchema(document, "learning", error).has_value(), "an enum array can have a single option");
        std::istringstream duplicateOptions(R"({"groups":{"General":[
            {"key":"mode","type":"enum","default":"normal","options":{"normal":"Normal","normal":"Repeated"}}
        ]}})");
        Check(!OSFSettings::SettingsJson::ParseSchema(duplicateOptions, "learning", error) && error == "duplicate option: normal",
            "duplicate source option values cannot silently overwrite labels");
        document = schema;
        document["groups"]["General"][modeIndex].erase("options");
        Reject(document, "options must be a non-empty array or object");
        for (const auto& options : std::vector<Json>{ Json::array(), Json::object(), nullptr, true, 1, "quiet" }) {
            document = schema;
            document["groups"]["General"][modeIndex]["options"] = options;
            Reject(document, "options must be a non-empty array or object");
        }
        for (const auto& option : std::vector<Json>{ true, 1, 1.0, nullptr, Json::array(), Json::object() }) {
            document = schema;
            document["groups"]["General"][modeIndex]["options"] = Json::array({ option, "normal" });
            Reject(document, "each option must be a string");
        }
        document = schema;
        document["groups"]["General"][modeIndex]["options"] = { "normal", "normal" };
        Reject(document, "duplicate option");
        document = schema;
        document["groups"]["General"][modeIndex]["options"][std::string("bad\0option", 10)] = "Invalid";
        Reject(document, "option value must not contain NUL");
        document = schema;
        document["groups"]["General"][modeIndex]["options"] = { "normal", std::string("bad\0option", 10) };
        Reject(document, "option value must not contain NUL");
        document = schema;
        document["groups"]["General"][modeIndex]["optionLabels"] = { "Quiet", "Normal", "Verbose" };
        Reject(document, "optionLabels is no longer supported; use an options object");
        for (const auto& label : std::vector<Json>{ nullptr, true, 1, Json::array(), Json::object() }) {
            document = schema;
            document["groups"]["General"][modeIndex]["options"]["quiet"] = label;
            Reject(document, "each option label must be a string");
        }
        document = schema;
        document["groups"]["General"][modeIndex].erase("default");
        Reject(document, "default must be a string matching an option");
        const std::vector<Json> invalidValues{ true, 1, 1.0, nullptr, "", "Normal", "removed", Json::array(), Json::object() };
        for (const auto& value : invalidValues) {
            document = schema;
            document["groups"]["General"][modeIndex]["default"] = value;
            Reject(document, "default must be a string matching an option");
        }

        const auto run = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto root = fs::current_path() / "build" / "tests" / "enums" / run;
        const auto schemas = root / "schemas";
        const auto schemaFile = schemas / "learning.json";
        const auto values = root / "values";
        const auto valuesFile = values / "learning.json";
        fs::create_directories(schemas);
        Write(schemaFile, schema.dump(2));
        OSFSettings::SettingsStore store;
        store.LoadAll(schemas, values);
        Check(store.LoadErrors().empty() && store.GetValue("learning", "notificationMode") == mode->DefaultValue(),
            "enum defaults load without a saved file");
        Check(!store.Set("learning", "notifications", std::string{"true"}).ok() &&
            !store.Set("learning", "notificationLimit", std::string{"3"}).ok() &&
            !store.Set("learning", "notificationVolume", std::string{"0.75"}).ok() && !fs::exists(values),
            "text values do not enable string coercion for other types");
        OSFSettings::SettingsStore restarted;
        for (const auto* value : { "quiet", "normal", "verbose" }) {
            Check(store.Set("learning", "notificationMode", OSFSettings::EnumValue{value}).ok(), "each declared enum option can be selected");
            restarted.LoadAll(schemas, values);
            const auto saved = Json::parse(Read(valuesFile));
            Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notificationMode") == SettingValue{ OSFSettings::EnumValue{value} } &&
                saved["values"]["notificationMode"].is_string() && saved["values"]["notificationMode"] == value,
                "enum saving and reloading preserve the option string");
        }
        const auto committed = Read(valuesFile);
        for (const auto& value : std::vector<SettingValue>{ true, std::int64_t{1}, 1.0,
            std::string{"normal"}, OSFSettings::EnumValue{}, OSFSettings::EnumValue{"Normal"}, OSFSettings::EnumValue{"removed"} }) {
            const auto result = store.Set("learning", "notificationMode", value);
            Check(!result.ok() && !result.error.empty() && Read(valuesFile) == committed &&
                store.GetValue("learning", "notificationMode") == SettingValue{ OSFSettings::EnumValue{"verbose"} },
                "wrong types, display labels, and unknown enum values preserve the live value and saved file");
        }
        Check(store.Set("learning", "notifications", false).ok() && store.Set("learning", "notificationLimit", std::int64_t{7}).ok() &&
            store.Set("learning", "notificationVolume", 0.5).ok(), "all four setting types can be saved together");
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notificationMode") == SettingValue{ OSFSettings::EnumValue{"verbose"} } &&
            restarted.GetValue("learning", "notifications") == SettingValue{ false } &&
            restarted.GetValue("learning", "notificationLimit") == SettingValue{ std::int64_t{7} } &&
            restarted.GetValue("learning", "notificationVolume") == SettingValue{ 0.5 }, "mixed edits preserve neighboring values and types");

        const auto savedSelection = Read(valuesFile);
        document = schema;
        auto& reordered = document["groups"]["General"][modeIndex];
        reordered["options"] = { { "verbose", "Detailed" }, { "quiet", "Minimal" }, { "normal", "Standard" } };
        Write(schemaFile, document.dump(2));
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notificationMode") == SettingValue{ OSFSettings::EnumValue{"verbose"} } &&
            Read(valuesFile) == savedSelection, "reordering options and changing labels preserve the saved selection without rewriting it");
        reordered["options"] = { "quiet", "normal" };
        Write(schemaFile, document.dump(2));
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().size() == 1 && restarted.GetValue("learning", "notificationMode") == mode->DefaultValue() &&
            restarted.GetValue("learning", "notifications") == SettingValue{ false } && Read(valuesFile) == savedSelection,
            "a removed option falls back to the default and reports an error while preserving the file and valid neighbors");

        Write(schemaFile, schema.dump(2));
        for (const auto& value : invalidValues) {
            const Json saved = { { "formatVersion", 1 }, { "values", { { "notificationMode", value }, { "notifications", false } } } };
            Write(valuesFile, saved.dump());
            restarted.LoadAll(schemas, values);
            Check(restarted.GetValue("learning", "notificationMode") == mode->DefaultValue() &&
                restarted.GetValue("learning", "notifications") == SettingValue{ false } && restarted.LoadErrors().size() == 1 &&
                restarted.LoadErrors()[0].file == valuesFile && restarted.LoadErrors()[0].message.find("notificationMode") != std::string::npos &&
                Read(valuesFile) == saved.dump(), "invalid saved enums retain defaults, report their path and key, and preserve valid neighbors and the file");
        }

        document = schema;
        document["groups"]["General"][modeIndex]["options"][""] = "Use scene";
        Write(schemaFile, document.dump(2));
        Write(valuesFile, R"({"formatVersion":1,"values":{}})");
        store.LoadAll(schemas, values);
        const auto emptyChoice = store.Set("learning", "notificationMode", OSFSettings::EnumValue{});
        Check(store.LoadErrors().empty() && emptyChoice.ok(),
            "an empty enum choice can be saved when it is a declared non-default option");
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notificationMode") == SettingValue{ OSFSettings::EnumValue{} } &&
            Json::parse(Read(valuesFile))["values"]["notificationMode"] == "",
            "an explicitly saved empty enum value survives reload without becoming the default");
    }

    void TestStore(const Json& example, const fs::path& examplePath)
    {
        // Keep generated fixtures under build so the walkthrough can inspect them.
        const auto run = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto root = fs::current_path() / "build" / "tests" / "checkpoint1" / run;
        const auto schemas = root / "schemas";
        const auto values = root / "values";
        fs::create_directories(schemas);

        OSFSettings::SettingsStore store;
        store.LoadAll(schemas, values);
        Check(store.Mods().empty() && store.LoadErrors().empty(), "an empty directory is valid");

        Write(schemas / "learning.json", example.dump(2));
        Write(schemas / "broken.json", "{ malformed json");
        Write(schemas / "ignored.txt", "not a schema");
        auto document = example;
        document["id"] = "unsupported";
        document["schemaVersion"] = 2;
        Write(schemas / "unsupported.json", document.dump());
        document = example;
        document["id"] = "learning";
        Write(schemas / "mismatch.json", document.dump());

        store.LoadAll(schemas, values);
        Check(store.Mods().size() == 1 && store.LoadErrors().size() == 3,
            "valid schemas survive malformed, unsupported, and mismatched neighboring files");
        Check(std::ranges::all_of(store.LoadErrors(), &OSFSettings::SettingsLoadError::schema), "rejected schema files are marked as schema errors");
        Check(store.GetValue("learning", "notifications") == SettingValue{ true }, "the store owns the true default");
        Check(!store.GetValue("missing", "notifications").has_value(), "unknown mod returns no value");
        Check(!store.GetValue("learning", "missing").has_value(), "unknown key returns no value");
        Check(!store.GetValue("learning", "Notifications").has_value(), "setting keys are case-sensitive");

        document = example;
        document["groups"]["General"][0]["default"] = false;
        Write(schemas / "learning.json", document.dump());
        store.LoadAll(schemas, values);
        Check(store.Mods().size() == 1 && store.GetValue("learning", "notifications") == SettingValue{ false },
            "reloading replaces defaults without duplicating mods; false is not a missing value");

        store.LoadAll(root / "missing", values);
        Check(store.Mods().empty() && store.LoadErrors().size() == 1 && store.LoadErrors()[0].schema,
            "a missing directory reports a schema error and clears stale values");
        store.LoadAll(schemas / "learning.json", values);
        Check(store.Mods().empty() && store.LoadErrors().size() == 1, "a file is not accepted as the schema directory");

        store.LoadAll(examplePath.parent_path(), values);
        Check(store.LoadErrors().empty() && store.GetValue("learning", "notifications") == SettingValue{ true },
            "the actual shipped schema loads through the production store");
        if (const auto value = store.GetValue("learning", "notifications")) {
            std::cout << "Schema probe: learning / notifications = " << std::boolalpha << std::get<bool>(*value) << " (schema default)\n";
        }
    }

    void TestPersistence(const Json& example)
    {
        const auto run = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto root = fs::current_path() / "build" / "tests" / "checkpoint2" / run;
        const auto schemas = root / "schemas";
        const auto values = root / "values";
        const auto valuesFile = values / "learning.json";
        const auto temporary = values / "learning.json.tmp";
        fs::create_directories(schemas);

        auto schema = example;
        schema["groups"]["General"].push_back({ { "key", "quiet" }, { "type", "bool" }, { "default", false } });
        Write(schemas / "learning.json", schema.dump(2));
        const auto originalSchema = Read(schemas / "learning.json");
        schema["id"] = "other";
        Write(schemas / "other.json", schema.dump(2));

        OSFSettings::SettingsStore store;
        store.LoadAll(schemas, values);
        Check(store.LoadErrors().empty() && store.GetValue("learning", "notifications") == SettingValue{ true },
            "missing saved values use schema defaults without an error");
        Check(!fs::exists(values), "loading does not create values files or directories");
        const auto missingMod = store.Set("missing", "notifications", false);
        const auto missingKey = store.Set("learning", "missing", false);
        Check(!missingMod.ok() && !missingMod.error.empty() && !missingKey.ok() && !missingKey.error.empty(),
            "setting an unknown mod or key reports an error");
        Check(!fs::exists(values), "rejected edits do not write any files");
        const auto disabled = store.Set("learning", "notifications", false);
        Check(disabled.ok() && disabled.error.empty() && store.GetValue("learning", "notifications") == SettingValue{ false },
            "a successful save publishes the new boolean");
        const auto saved = Json::parse(Read(valuesFile));
        Check(saved["formatVersion"] == 1 && saved["values"] == Json{{ "notifications", false }},
            "the values file contains the version and only explicit overrides for this mod");
        Check(store.GetValue("other", "notifications") == SettingValue{ true } && !fs::exists(values / "other.json"),
            "saving one mod does not change another mod");
        Check(Read(schemas / "learning.json") == originalSchema && std::get<bool>(store.Mods()[0].schema.FindSetting("notifications")->DefaultValue()),
            "saving changes neither the authored schema nor its in-memory default");

        OSFSettings::SettingsStore restarted;
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notifications") == SettingValue{ false },
            "a fresh store reads the saved false override");
        std::cout << "Persistence probe: default=true, saved=" << std::boolalpha << saved["values"]["notifications"].get<bool>()
                  << ", reloaded=" << std::get<bool>(restarted.GetValue("learning", "notifications").value()) << '\n';

        Check(store.Set("learning", "quiet", true).ok() && store.Set("other", "notifications", false).ok(),
            "other settings and mods can be saved independently");
        restarted.LoadAll(schemas, values);
        Check(restarted.GetValue("learning", "notifications") == SettingValue{ false } && restarted.GetValue("learning", "quiet") == SettingValue{ true } &&
            restarted.GetValue("other", "notifications") == SettingValue{ false } && restarted.GetValue("other", "quiet") == SettingValue{ false },
            "saving another key preserves its neighbor and keeps mod values separate");
        Check(store.Set("learning", "notifications", true).ok(), "a value can be changed back to true");
        restarted.LoadAll(schemas, values);
        Check(restarted.GetValue("learning", "notifications") == SettingValue{ true }, "a saved true value also survives reload");

        // A leftover temporary file from an interrupted write is never loaded.
        Write(temporary, "incomplete write");
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notifications") == SettingValue{ true },
            "reload uses the committed file and ignores a leftover temporary file");
        Check(store.Set("learning", "notifications", false).ok() && fs::exists(temporary) && Read(temporary) == "incomplete write",
            "successful edits leave unrelated stale temporary files untouched");
        fs::remove(temporary); // Only the stale file created by this fixture.

        const auto committed = Read(valuesFile);
#ifdef _WIN32
        // Denying delete sharing makes the actual Windows replacement fail.
        const auto locked = ::CreateFileW(valuesFile.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Check(locked != INVALID_HANDLE_VALUE, "the replacement-failure fixture can lock the saved file");
        if (locked != INVALID_HANDLE_VALUE) {
            const auto failedReplace = store.Set("learning", "notifications", true);
            ::CloseHandle(locked);
            Check(!failedReplace.ok() && !failedReplace.error.empty() && store.GetValue("learning", "notifications") == SettingValue{ false },
                "failed atomic replacement leaves the live value unchanged");
            Check(Read(valuesFile) == committed, "failed atomic replacement preserves the old file");
            Check(store.Set("learning", "notifications", true).ok(), "saving can be retried after the replacement failure is removed");
        }
        const auto reader = ::CreateFileW(valuesFile.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Check(reader != INVALID_HANDLE_VALUE, "a short-lived reader opens the committed save");
        if (reader != INVALID_HANDLE_VALUE) {
            std::latch started(1);
            std::thread release([reader, &started] {
                started.count_down();
                ::Sleep(4);
                ::CloseHandle(reader);
            });
            started.wait();
            const auto savedAfterRead = store.Set("learning", "notifications", false);
            release.join();
            Check(savedAfterRead.ok() && Json::parse(Read(valuesFile))["values"]["notifications"] == false,
                "a short-lived read lock allows the same save to finish atomically");
        }
        const auto attributes = ::GetFileAttributesW(valuesFile.c_str());
        Check(::SetFileAttributesW(valuesFile.c_str(), attributes | FILE_ATTRIBUTE_READONLY), "the save fixture can be made read-only");
        const auto readOnly = store.Set("learning", "notifications", true);
        ::SetFileAttributesW(valuesFile.c_str(), attributes);
        Check(!readOnly.ok() && store.GetValue("learning", "notifications") == SettingValue{ false } && Read(valuesFile) == committed,
            "a permanently read-only file preserves both the saved bytes and the previous value");
#endif

        const auto blocked = root / "blocked";
        Write(blocked, "this is a file, not a directory");
        restarted.LoadAll(schemas, blocked / "values");
        const auto failedDirectory = restarted.Set("learning", "notifications", false);
        Check(!failedDirectory.ok() && !failedDirectory.error.empty() && restarted.GetValue("learning", "notifications") == SettingValue{ true },
            "failure to create the values directory preserves the live default");

        const Json mixed = { { "formatVersion", 1 }, { "values", { { "notifications", "false" }, { "quiet", true }, { "removed", 123 } } } };
        Write(valuesFile, mixed.dump());
        restarted.LoadAll(schemas, values);
        Check(restarted.GetValue("learning", "notifications") == SettingValue{ true } && restarted.GetValue("learning", "quiet") == SettingValue{ true } &&
            !restarted.GetValue("learning", "removed").has_value(), "only known, correctly typed saved values override defaults");
        Check(restarted.LoadErrors().size() == 1 && restarted.LoadErrors()[0].file == valuesFile &&
            restarted.LoadErrors()[0].message.find("notifications") != std::string::npos,
            "a wrong-type saved boolean reports its path and key");
        Write(valuesFile, Json{ { "formatVersion", 1 }, { "values", { { "quiet", true } } } }.dump());
        restarted.LoadAll(schemas, values);
        Check(restarted.LoadErrors().empty() && restarted.GetValue("learning", "notifications") == SettingValue{ true } &&
            restarted.GetValue("learning", "quiet") == SettingValue{ true }, "settings absent from a saved file keep their defaults");

        const std::vector<Json> invalidFiles{
            Json::array(), Json::object(),
            { { "formatVersion", 2 }, { "values", { { "notifications", false } } } },
            { { "formatVersion", 1.0 }, { "values", Json::object() } },
            { { "formatVersion", "1" }, { "values", Json::object() } },
            { { "formatVersion", true }, { "values", Json::object() } },
            { { "formatVersion", 1 }, { "values", Json::array() } },
            { { "formatVersion", 1 } }
        };
        for (const auto& invalid : invalidFiles) {
            Write(valuesFile, invalid.dump());
            restarted.LoadAll(schemas, values);
            Check(restarted.GetValue("learning", "notifications") == SettingValue{ true } && restarted.LoadErrors().size() == 1 &&
                restarted.GetValue("other", "notifications") == SettingValue{ false } && Read(valuesFile) == invalid.dump(),
                "invalid values documents retain defaults and other mods without rewriting the file");
        }

        Write(valuesFile, "{ malformed json");
        restarted.LoadAll(schemas, values);
        Check(restarted.GetValue("learning", "notifications") == SettingValue{ true } && restarted.LoadErrors().size() == 1 && Read(valuesFile) == "{ malformed json",
            "malformed saved JSON is reported and preserved on load");
        Check(restarted.Set("learning", "notifications", false).ok(), "an explicit valid edit can replace a malformed saved file");
        OSFSettings::SettingsStore recovered;
        recovered.LoadAll(schemas, values);
        Check(recovered.LoadErrors().empty() && recovered.GetValue("learning", "notifications") == SettingValue{ false },
            "the recovered file reloads without errors");
    }

    void TestVisibleWhen()
    {
        std::string error;
        std::ifstream fixture("tests/menu/vis-fixture.json");
        const auto parsed = OSFSettings::SettingsJson::ParseSchema(fixture, "vis-fixture", error);
        Check(parsed && error.empty(), "visibility fixture parses with forward references and separate conditions on consecutive controls");
        if (parsed) {
            using OSFSettings::EnumValue;
            using OSFSettings::SettingCondition;
            const auto* walk = parsed->FindSetting("visWalk");
            const auto* action = parsed->FindAction("visApply");
            const auto* forward = parsed->FindSetting("visForward");
            const auto* excluded = parsed->FindSetting("visNotMany");
            Check(walk && walk->visibleWhen == std::vector<SettingCondition>{
                { "visMode", { EnumValue{ "custom" } } },
                { "visLevel", { std::int64_t{ 0 } }, true },
                { "visScale", { 0.0 }, true },
                { "visTag", { std::string{ "locked" } }, true },
                { "visBind", { OSFSettings::KeyBinding{ 0x73 } } }
            }, "visibleWhen decodes each expected value using the referenced setting type");
            Check(action && action->visibleWhen == std::vector<SettingCondition>{ { "visMode", { EnumValue{ "custom" } } } } &&
                forward && forward->visibleWhen == std::vector<SettingCondition>{ { "visMode", { EnumValue{ "custom" }, EnumValue{ "advanced" } } } } &&
                excluded && excluded->visibleWhen == std::vector<SettingCondition>{ { "visMode", { EnumValue{ "matched" }, EnumValue{ "vanilla" } }, true } },
                "visibleWhen preserves action conditions, forward references, lists and negation");
        }

        for (const auto* control : { R"("key":"b","type":"bool","default":false)", R"("type":"action","id":"apply","label":"Apply")" }) {
            std::istringstream repeated(std::string{ R"({"groups":{"General":[{"key":"a","type":"bool","default":true},{)" } +
                control + R"(,"visibleWhen":{"a":true},"hint":"test","visibleWhen":{"a":false}}]}})");
            Check(!OSFSettings::SettingsJson::ParseSchema(repeated, "condmod", error) &&
                error.find("duplicate visibleWhen declaration") != std::string::npos,
                "duplicate visibleWhen declarations on settings and actions are rejected even with intervening fields");
        }

        {
            std::istringstream dupKey(R"({"groups":{"General":[
                {"key":"a","type":"bool","default":true},
                {"key":"b","type":"bool","default":true,"visibleWhen":{"a":true,"a":false}}
            ]}})");
            Check(!OSFSettings::SettingsJson::ParseSchema(dupKey, "condmod", error) &&
                error.find("duplicate visibleWhen key") != std::string::npos,
                "duplicate visibleWhen keys are rejected when parsing from stream");
            std::istringstream dupField(R"({"groups":{"General":[
                {"key":"a","type":"bool","default":true},
                {"key":"b","type":"bool","default":true,"visibleWhen":{"a":{"not":true,"not":false}}}
            ]}})");
            Check(!OSFSettings::SettingsJson::ParseSchema(dupField, "condmod", error) &&
                error.find("duplicate visibleWhen field") != std::string::npos,
                "duplicate visibleWhen matcher fields are rejected when parsing from stream");
        }

        for (const auto* duplicate : {
                 R"({"groups":{"G":[{"key":"a","type":"bool","default":true,"enabledWhen":{},"enabledWhen":{}}]}})",
                 R"({"groups":{"G":[{"key":"a","type":"bool","default":true,"enabledWhen":{"anyOf":[{"a":false,"a":true}]}}]}})",
                 R"({"groups":{"G":[{"key":"a","type":"bool","default":true,"visibleWhen":[{"mod":"a","key":"b","key":"c","equals":true}]}]}})",
                 R"({"groups":{"G":[]},"groupVisibleWhen":{"G":{"a":true},"G":{"a":false}}})",
                 R"({"groups":{"G":[]},"groupVisibleWhen":{},"groupVisibleWhen":{}})" }) {
            std::istringstream input(duplicate);
            Check(!OSFSettings::SettingsJson::ParseSchema(input, "condmod", error) && error.contains("duplicate"),
                "duplicate condition declarations, nested predicates and group rules are rejected");
        }

        const auto makeBase = []() -> Json {
            return {
                { "groups", {
                    { "General", {
                        { { "key", "flag" }, { "type", "bool" }, { "default", true } },
                        { { "key", "choice" }, { "type", "enum" }, { "default", "a" }, { "options", { "a", "b" } } },
                        { { "key", "count" }, { "type", "int" }, { "default", 5 }, { "min", 1 }, { "max", 10 } },
                        { { "key", "reqKey" }, { "type", "key" }, { "default", "F4" }, { "allowUnbound", false } },
                        { { "key", "child" }, { "type", "bool" }, { "default", false } }
                    } }
                } }
            };
        };
        const auto rejectCond = [&](const Json& cond, std::string_view expectedError) {
            auto doc = makeBase();
            doc["groups"]["General"][4]["visibleWhen"] = cond;
            Reject(doc, expectedError);
        };
        rejectCond(Json::parse(R"({"flag":{"gt":0}})"), "comparison requires an int or float");
        rejectCond(Json::parse(R"({"count":{"gte":1.5}})"), "value is invalid");
        rejectCond(Json::parse(R"({"count":{"lte":11}})"), "value is invalid");
        rejectCond(Json::parse(R"({"count":{"gt":[1]}})"), "numeric operand");
        rejectCond(Json::parse(R"({"count":{"gt":1,"gte":2}})"), "object matcher");
        rejectCond(Json::parse(R"({"anyOf":[]})"), "anyOf requires");
        rejectCond(Json::parse(R"({"anyOf":[{}]})"), "non-empty object");
        rejectCond(Json::parse(R"({"anyOf":[{"anyOf":[{"flag":true}]}]})"), "non-nested");
        rejectCond(Json::parse(R"({"anyOf":[{"missing":true},{"flag":true}]})"), "unknown setting");
        rejectCond(Json::parse(R"([{"mod":"learning","key":"child","equals":false}])"), "cannot reference itself");
        rejectCond(Json::parse(R"([{"key":"flag","equals":true,"not":false}])"), "one operator");
        rejectCond(Json::parse(R"([{"mod":"UPPER","key":"flag","equals":true}])"), "invalid mod id");
        rejectCond(Json::parse(R"([{"mod":"other","key":"flag","gt":"1"}])"), "numeric operand");
        rejectCond(Json::parse(R"([{"mod":"other","key":"flag","equals":[{}]}])"), "invalid operand");
        {
            auto doc = makeBase();
            auto& child = doc["groups"]["General"][4];
            child["disabledHint"] = "Turn on the flag.";
            Reject(doc, "disabledHint requires enabledWhen");
            child["enabledWhen"] = Json::parse(R"({"missing":true})");
            Reject(doc, "enabledWhen references unknown setting");
            child["enabledWhen"] = Json::parse(R"({"flag":true})");
            child["disabledHint"] = "";
            Reject(doc, "disabledHint must not be empty");
            child["disabledHint"] = "Turn on the flag.";
            child["visibleWhen"] = Json::parse(R"({"anyOf":[{"flag":true,"choice":"a"},{"choice":"b"}],"count":{"gt":2,"lte":8}})");
            const auto valid = OSFSettings::SettingsJson::ParseSchema(doc, "learning", error);
            const auto* parsedChild = valid ? valid->FindSetting("child") : nullptr;
            Check(parsedChild && parsedChild->disabledHint == "Turn on the flag." && parsedChild->enabledWhen.size() == 1 &&
                parsedChild->visibleWhen.size() == 5 && parsedChild->visibleWhen[0].comparison == "gt" &&
                parsedChild->visibleWhen[1].comparison == "lte" && parsedChild->visibleWhen[2].branch == 1 &&
                parsedChild->visibleWhen[3].branch == 1 && parsedChild->visibleWhen[4].branch == 2,
                "bounds precede OR branches even when anyOf comes first, alongside independent enabledWhen");
            doc["groupVisibleWhen"] = Json::parse(R"({"Unknown":{"flag":true}})");
            Reject(doc, "unknown group");
            doc["groupVisibleWhen"] = Json::parse(R"({"General":{"flag":true}})");
            Reject(doc, "dependency cycle");
            doc.erase("groupVisibleWhen");
            doc["groups"]["General"][0]["enabledWhen"] = Json::parse(R"({"child":true})");
            Reject(doc, "dependency cycle");
        }
        rejectCond(true, "visibleWhen must be a non-empty object");
        rejectCond(Json::array(), "visibleWhen must be a non-empty object");
        rejectCond(Json::object(), "visibleWhen must be a non-empty object");
        rejectCond(Json{ { "missing", true } }, "visibleWhen references unknown setting");
        rejectCond(Json{ { "FLAG", true } }, "visibleWhen references unknown setting");
        rejectCond(Json{ { "child", true } }, "visibleWhen cannot reference itself");
        rejectCond(Json{ { "flag", "true" } }, "visibleWhen value is invalid");
        rejectCond(Json{ { "choice", "A" } }, "visibleWhen value is invalid");
        rejectCond(Json{ { "choice", "unknown" } }, "visibleWhen value is invalid");
        rejectCond(Json{ { "count", 11 } }, "visibleWhen value is invalid");
        rejectCond(Json{ { "count", 5.0 } }, "visibleWhen value is invalid");
        rejectCond(Json{ { "reqKey", 255 } }, "visibleWhen value is invalid");
        rejectCond(Json{ { "choice", Json::array() } }, "visibleWhen value array must not be empty");
        rejectCond(Json{ { "choice", Json::array({ "a", "a" }) } }, "visibleWhen has duplicate value");
        rejectCond(Json{ { "choice", Json::object() } }, "visibleWhen object matcher requires only \"not\"");
        rejectCond(Json{ { "choice", { { "eq", "a" } } } }, "visibleWhen unknown comparison");
        rejectCond(Json{ { "choice", { { "not", "a" }, { "extra", true } } } }, "visibleWhen object matcher requires only \"not\"");
        rejectCond(Json{ { "choice", { { "not", Json::array() } } } }, "visibleWhen value array must not be empty");
        rejectCond(Json{ { "choice", { { "not", { { "not", "a" } } } } } }, "visibleWhen value is invalid");

        {
            auto doc = makeBase();
            doc["groups"]["General"].push_back({ { "type", "action" }, { "id", "act" }, { "label", "Act" },
                { "visibleWhen", { { "missing", true } } } });
            Reject(doc, "visibleWhen references unknown setting");
        }
        {
            const Json cycle2 = {
                { "groups", { { "General", {
                    { { "key", "a" }, { "type", "bool" }, { "default", true }, { "visibleWhen", { { "b", true } } } },
                    { { "key", "b" }, { "type", "bool" }, { "default", true }, { "visibleWhen", { { "a", true } } } }
                } } } }
            };
            Reject(cycle2, "visibleWhen contains a dependency cycle");
            const Json cycle3 = {
                { "groups", { { "General", {
                    { { "key", "a" }, { "type", "bool" }, { "default", true }, { "visibleWhen", { { "b", true } } } },
                    { { "key", "b" }, { "type", "bool" }, { "default", true }, { "visibleWhen", { { "c", true } } } },
                    { { "key", "c" }, { "type", "bool" }, { "default", true }, { "visibleWhen", { { "a", true } } } }
                } } } }
            };
            Reject(cycle3, "visibleWhen contains a dependency cycle");
        }
        {
            const Json ctxOwner = {
                { "groups", { { "General", {
                    { { "key", "flag" }, { "type", "bool" }, { "default", true } },
                    { { "key", "ctxKey" }, { "type", "key" }, { "default", "F4" }, { "visibleWhen", { { "flag", true } } } }
                } } } },
                { "hotkeys", { { "act", { { "label", "Act" }, { "context", "Scene" }, { "key", "ctxKey" } } } } }
            };
            Reject(ctxOwner, "visibleWhen is not supported on contextual hotkey setting");
            const Json ctxTarget = {
                { "groups", { { "General", {
                    { { "key", "ctxKey" }, { "type", "key" }, { "default", "F4" } },
                    { { "key", "child" }, { "type", "bool" }, { "default", true }, { "visibleWhen", { { "ctxKey", "F4" } } } }
                } } } },
                { "hotkeys", { { "act", { { "label", "Act" }, { "context", "Scene" }, { "key", "ctxKey" } } } } }
            };
            Reject(ctxTarget, "visibleWhen cannot reference contextual hotkey setting");
        }
    }
}

static void TestLooseThemes()
{
    const auto root = fs::current_path() / "build/tests/themes" / std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto themes = root / "themes", user = root / "user", prefs = user / "preferences/appearance.json";
    OSFSettings::ThemeStore store;
    store.Load(themes, user);
    Check(store.Errors().empty() && !store.Active() && !fs::exists(prefs), "missing optional themes folder is silent and read-only");
    fs::create_directories(themes);
    const auto solar = themes / "osf.solar.json";
    fs::copy_file("examples/themes/OSF Solar/SFSE/Plugins/OSF/Settings/themes/osf.solar.json", solar);
    auto minimal = Json{{"schemaVersion", 1}, {"name", "Amber"}, {"colors", {{"accent", "#aaBB00"}}}};
    Write(themes / "amber.json", minimal.dump());
    auto bad = minimal;
    bad["name"] = "Retired"; bad["colors"]["selectionArrow"] = "#112233";
    Write(themes / "retired.json", bad.dump());
    bad = minimal; bad["colors"]["badges"] = Json::array({"#999999"});
    Write(themes / "badges.json", bad.dump());
    bad = minimal; bad["colors"]["selectionText"] = "#FFFFFF";
    Write(themes / "contrast.json", bad.dump());
    bad = minimal; bad["colors"]["line"] = "#XX0000";
    Write(themes / "invalid.json", bad.dump());
    Write(themes / "custom.json", minimal.dump());
    store.Load(themes, user);
    Check(store.Errors().size() == 4 && !store.Errors().contains("retired.json"),
        "malformed values, badge length, contrast and reserved IDs are isolated per file");
    Check(store.Installed().size() == 3 && store.Installed()[0].id == "amber" && store.Installed()[0].colors.size() == 1 &&
        !store.Installed()[0].badges && !store.Active(), "valid sparse themes sorted by name without applying on install");
    Check(std::ranges::any_of(store.Installed(), [](const auto& theme) { return theme.id == "retired" && theme.colors.size() == 1; }),
        "a role this version does not draw is skipped and the rest of the theme loads");
    std::string error;
    Check(store.Select("osf.solar", error) && store.Active() && store.Active()->colors.at("selectionAccent") == 0x824414 &&
        store.Active()->badges.value()[5] == 0xE79979 && Json::parse(Read(prefs)) == Json{{"theme","osf.solar"}}, "standalone Solar persists only its ID");
    Check(!store.Select("../invalid", error) && store.Preferred() == "osf.solar", "failed selection preserves previous preference");
    fs::rename(solar, root / solar.filename());
    store.Load(themes, user);
    Check(!store.Active() && store.Preferred() == "osf.solar", "missing pack falls back without losing preferred ID");
    fs::rename(root / solar.filename(), solar);
    store.Load(themes, user);
    Check(store.Active() && store.Active()->id == "osf.solar", "reinstalled pack reapplies on startup");
    fs::remove(solar);
    store.Load(themes, user);
    Check(store.Select("default", error) && Json::parse(Read(prefs)).at("theme") == "default", "explicit Default supersedes missing preference");
    Write(prefs, "{malformed");
    store.Load(root / "no-themes", user);
    Check(store.Installed().empty() && store.Preferred() == "default" && store.HasPreferenceError(),
        "a malformed preference keeps Reset available with zero theme packs");
    Check(store.Select("default", error) && !store.HasPreferenceError() && Json::parse(Read(prefs)).at("theme") == "default",
        "resetting the fallback theme repairs the malformed preference");
    store.Load(themes, user);
    fs::remove(prefs);
    fs::create_directory(prefs);
    Check(!store.Select("amber", error) && !store.Active(), "atomic save failure preserves the active palette");
}

int TestDefaultInheritance();

int main(int argc, char** argv)
{
    try {
        const std::filesystem::path examplePath = argc > 1 ? argv[1] :
            "data/SFSE/Plugins/OSF/Settings/schemas/learning.json";
        std::ifstream input(examplePath);
        if (!input) throw std::runtime_error("cannot open example schema: " + examplePath.string());
        const auto example = nlohmann::ordered_json::parse(input);
        TestStore(example, examplePath);
        TestPersistence(example);
        checks += TestDefaultInheritance();
        TestLooseThemes();
        TestIntegers(example);
        TestFloats(example);
        TestEnums(example);
        TestPreviews();
        TestVisibleWhen();
        TestFloatSlider(example);
        std::cout << checks - failures << '/' << checks << " checks passed\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "Test setup failed: " << error.what() << '\n';
        return 1;
    }
}
