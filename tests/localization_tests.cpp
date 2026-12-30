#include "Settings/Localization.h"
#include "Core/LanguageSetting.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <nlohmann/json.hpp>

using namespace OSFSettings;
namespace OSFSettings { bool IsBindableKey(std::uint32_t code) { return code > 0 && code < KeyBinding::Unbound; } }

int main()
{
    unsigned checks{};
    const auto check = [&](bool value, const char* message) {
        if (!value) throw std::runtime_error(message);
        ++checks;
    };
    const auto root = std::filesystem::temp_directory_path() / ("osf-localization-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup
    {
        std::filesystem::path root;
        ~Cleanup() { std::error_code error; std::filesystem::remove_all(root, error); }
    } cleanup{ root };
    try {
        struct EngineLanguage
        {
            std::string_view key, value;
            EngineLanguage* GetSetting(std::string_view name) { return key == name ? this : nullptr; }
        };
        EngineLanguage unchanged{ "sLanguage:General", "en" };
        EngineLanguage overridden{ "SLanguage:General", "ja" };
        EngineLanguage unrelated{ "sOther:General", "de" };
        check(Localization::FindLanguageSetting(&unchanged)->value == "en", "static engine language remains available");
        check(Localization::FindLanguageSetting(&overridden)->value == "ja", "dynamic INI language uses its actual value instead of the English fallback");
        check(!Localization::FindLanguageSetting(&unrelated), "unrelated string does not supply the language");
        check(!Localization::FindLanguageSetting(static_cast<EngineLanguage*>(nullptr)), "missing INI collection allows the English fallback");
        const auto write = [&](const char* language, const char* mod, const nlohmann::json& json) {
            std::filesystem::create_directories(root / language);
            std::ofstream(root / language / (std::string(mod) + ".json"), std::ios::binary) << json.dump();
        };
        ModSettings mod;
        mod.schema.id = "example";
        mod.schema.title = "Authored title";
        mod.schema.description = "Authored description";
        SettingDefinition setting{ .key = "mode/with.dots", .label = "Mode", .hint = "Original hint", .requiresRestart = true,
            .definition = EnumDefinition{ { "fast" }, {{ "slow", "Slow" }, { "fast", "Fast" }} } };
        setting.enabledWhen = {{ "active", { true } }};
        mod.schema.groups = {{ "General / group", "General / group", {setting} }};
        mod.schema.hotkeys = {{ "open", "Open", "F10", "Menu", "General / group" }};
        mod.schema.groups[0].controls.emplace_back(ActionDefinition{ "run", "Run", "Hint", "Really run?", "Go" });
        mod.schema.groups[0].controls.emplace_back(ActionDefinition{ "quick", "Quick", "", "" });
        mod.schema.FindAction("run")->enabledWhen = {{ setting.key, { EnumValue{ "fast" } } }};
        mod.schema.groups[0].controls.emplace_back(SettingDefinition{ .key = "active", .definition = BoolDefinition{} });
        mod.values.emplace(setting.key, EnumValue{ "slow" });
        std::vector mods{mod};
        check(Localization::NormalizeLanguage("PTBR") == "ptbr", "game language codes normalize");
        check(Localization::NormalizeLanguage("zhhans") == "zhhans", "game Chinese code remains intact");
        for (const char* invalid : {"", "../de", "C:\\de", "de/fr", "de\n"}) check(Localization::NormalizeLanguage(invalid) == "en", "unsafe language falls back");
        Localization::Catalog missing(root, "ja", mods);
        auto translated = mod.schema;
        missing.Apply(translated);
        check(missing.Errors().empty() && translated.title == mod.schema.title, "missing catalogs preserve authored fields");
        check(missing.UI().at("menu.title") == "MOD SETTINGS", "embedded English works without files or OSF schema");
        write("en", "example", {{"version",1},{"title","English title"},{"settings",{{setting.key,{{"hint","English hint"}}}}}});
        write("de", "example", {{"version",1},{"title","Deutsch"},
            {"groups",{{"General / group",{{"label","Allgemein"}}}}},
            {"settings",{{setting.key,{{"label","Modus"},{"disabledHint","Aktivieren."},{"optionLabels",{{"slow","Langsam"},{"fast","Schnell"}}}}}}},
            {"hotkeys",{{"open",{{"label","Öffnen"}}}}},
            {"actions",{{"run",{{"label","Ausführen"},{"disabledHint","Schnell wählen."},{"confirmation","Wirklich ausführen?"},{"button","Los"}}}}}});
        Localization::Catalog german(root, "DE", mods);
        translated = mod.schema;
        german.Apply(translated);
        check(german.Errors().empty() && german.Language() == "de", "valid catalogs load cleanly");
        check(translated.title == "Deutsch" && translated.description == "Authored description", "selected and authored fallbacks");
        check(translated.groups[0].label == "Allgemein" && translated.groups[0].id == "General / group", "group identities stay authored");
        const auto& current = std::get<SettingDefinition>(translated.groups[0].controls[0]);
        check(current.disabledHint == "Aktivieren." && translated.FindAction("run")->disabledHint == "Schnell wählen.",
            "disabled hints translate on settings and actions");
        check(current.key == setting.key && current.label == "Modus" && current.hint == "English hint" && current.requiresRestart, "exact setting keys and English field fallback");
        const auto& enumeration = std::get<EnumDefinition>(current.definition);
        check(enumeration.defaultValue.value == "fast" && enumeration.options[0].value == "slow" && enumeration.options[0].label == "Langsam", "enum labels do not replace values or order");
        check(IsValidValue(current, EnumValue{"slow"}) && !IsValidValue(current, EnumValue{"Langsam"}), "setters still validate stored enum values");
        check(translated.hotkeys[0].label == "Öffnen" && translated.hotkeys[0].defaultKey == "F10" && translated.hotkeys[0].menu == "Menu", "hotkey localization does not change registration");
        check(translated.FindAction("run")->confirmation == "Wirklich ausführen?" && translated.FindAction("quick")->confirmation.empty(), "confirmation translation preserves enabled state");
        check(translated.FindAction("run")->button == "Los" && translated.FindAction("quick")->button.empty(), "button verb translates only where authored");
        auto registered = mod.schema;
        registered.description = "Registered again";
        registered.hotkeys[0].defaultKey = "F11";
        registered.groups[0].controls.emplace_back(ActionDefinition{ "later", "Later", "", "" });
        german.Apply(registered);
        check(registered.title == "Deutsch" && registered.description == "Registered again" && registered.hotkeys[0].defaultKey == "F11"
            && registered.FindAction("later") && registered.groups[0].label == "Allgemein", "catalogs overlay the live schema instead of replacing it");
        auto changed = mod.schema;
        auto* changedSetting = changed.FindSetting(setting.key);
        std::get<EnumDefinition>(changedSetting->definition).options = {{"fast", "New fast"}, {"added", "Added"}};
        changed.FindAction("run")->confirmation.clear();
        std::ranges::reverse(changed.groups[0].controls);
        german.Apply(changed);
        const auto& changedEnum = std::get<EnumDefinition>(changed.FindSetting(setting.key)->definition);
        check(changedEnum.options[0].value == "fast" && changedEnum.options[0].label == "Schnell" &&
            changedEnum.options[1].label == "Added", "reordered/replaced enum keeps live values and unknown-label fallback");
        check(changed.FindAction("run")->label == "Ausführen" && changed.FindAction("run")->confirmation.empty(),
            "replay cannot restore a removed confirmation requirement");
        changed.FindSetting(setting.key)->definition = BoolDefinition{true};
        german.Apply(changed);
        check(changed.FindSetting(setting.key)->label == "Modus" &&
            std::get<BoolDefinition>(changed.FindSetting(setting.key)->definition).defaultValue,
            "replay handles enum becoming a boolean without retaining options or changing defaults");
        write("de", "future", {{"settings",{{"later",{{"label","Translated later"}}}}},
            {"actions",{{"run",{{"confirmation","Confirm later"}}}}}});
        ModSettings future{.schema={.id="future"}};
        Localization::Catalog futureCatalog(root, "de", std::span(&future, 1));
        check(futureCatalog.Errors().size() == 2, "unknown future controls report diagnostics at catalog load");
        future.schema.groups = {{"new", "New", {SettingDefinition{.key="later", .label="Later", .definition=BoolDefinition{false}},
            ActionDefinition{"run", "Run", "", "Confirm"}}}};
        futureCatalog.Apply(future.schema);
        check(future.schema.FindSetting("later")->label == "Translated later" && future.schema.FindAction("run")->confirmation == "Confirm later",
            "previously unknown translation keys apply when a provider later adds matching controls");
        Localization::Catalog english(root, "fr", mods);
        translated = mod.schema;
        english.Apply(translated);
        check(translated.title == "English title", "missing selected language uses English catalog");

        write("de", "example", {{"version",1},{"title",23},{"description",""},
            {"settings",{{setting.key,{{"hint","Mehrere\nZeilen"},{"label",std::string("bad\0label",9)},{"default","bad"}}},{"missing",{{"label","No"}}}}},
            {"actions",{{"run",{{"confirmation",""},{"button",""}}},{"quick",{{"confirmation","Must not add a dialog"},{"button","Must not add a verb"}}}}}});
        Localization::Catalog invalid(root, "de", mods);
        translated = mod.schema;
        invalid.Apply(translated);
        check(invalid.Errors().size() == 8, "bad entries and unknown fields report diagnostics");
        check(translated.title == "English title" && translated.description.empty(), "bad title falls back and optional text can be cleared");
        check(std::get<SettingDefinition>(translated.groups[0].controls[0]).label == "Mode" && std::get<SettingDefinition>(translated.groups[0].controls[0]).hint == "Mehrere\nZeilen", "invalid NUL rejected and valid multiline sibling retained");
        check(translated.FindAction("run")->confirmation == "Really run?" && translated.FindAction("quick")->confirmation.empty(), "catalog cannot remove or add confirmation requirement");
        check(translated.FindAction("run")->button == "Go" && translated.FindAction("quick")->button.empty(), "catalog cannot clear or add a button verb");
        std::ofstream(root / "de/example.json") << R"({"version":1,"title":"first","title":"second"})";
        Localization::Catalog duplicate(root, "de", mods);
        translated = mod.schema;
        duplicate.Apply(translated);
        check(duplicate.Errors().size() == 1 && translated.title == "English title", "duplicate keys reject the file without partial changes");
        std::ofstream(root / "de/example.json") << "{broken";
        Localization::Catalog broken(root, "de", mods);
        translated = mod.schema;
        broken.Apply(translated);
        check(broken.Errors().size() == 1 && translated.title == "English title", "malformed JSON falls back");
        write("de", "example", {{"version",2},{"title","Zwei"}});
        Localization::Catalog unsupported(root, "de", mods);
        translated = mod.schema;
        unsupported.Apply(translated);
        check(unsupported.Errors().size() == 1 && translated.title == "English title", "unsupported version rejects the file");
        write("de", "example", {{"title","Ohne Version"}});
        Localization::Catalog unversioned(root, "de", mods);
        translated = mod.schema;
        unversioned.Apply(translated);
        check(unversioned.Errors().empty() && translated.title == "Ohne Version", "missing version defaults to 1");

        write("de", "example", {{"title","Deutsch"},{"text",{{"jumpThrough","Hindurchspringen"},{"robbed","{1} nahm {0} Credits."},
            {"count","{0} von {1}"},{"broken","Zahl {0"},{"empty",""},{"number",5}}}});
        write("en", "example", {{"text",{{"reworded","Better English"},{"count","{0}/{1}"}}}});
        write("de", "nopage", {{"settings",{{"unregistered",{{"label","Ignoriert"}}}}},{"text",{{"open","Öffnen"}}}});
        write("de", "pageonly", {{"title","Nur die Seite"}});
        Localization::Catalog texts(root, "de", mods);
        check(texts.Errors().size() == 2, "empty and non-string texts report diagnostics, and a mod without a page reports no unknown fields");
        const auto text = [&](std::string_view id, std::string_view key, std::string_view source) { return texts.Translate(id, key, source).text; };
        check(text("example", "jumpThrough", "Jump through") == "Hindurchspringen", "a mod's own text is translated");
        check(text("EXAMPLE", "JUMPTHROUGH", "Jump through") == "Hindurchspringen", "Papyrus casing of the mod and key still matches");
        check(text("nopage", "open", "Open") == "Öffnen", "a mod without a settings page has its own text");
        check(text("example", "robbed", "{0} credits taken by {1}.") == "{1} nahm {0} Credits.", "a translation may reorder placeholders");
        check(text("example", "robbed", "{0} credits taken.") == "{0} credits taken.", "a translation with other placeholders is not used");
        check(text("example", "count", "{0} of {1}") == "{0} von {1}" && text("example", "count", "{name}") == "{name}", "no catalog text fits other placeholders");
        check(text("example", "broken", "Number {0}") == "Number {0}" && text("example", "broken", "Number") == "Number", "a malformed placeholder is not used");
        check(text("example", "empty", "Empty") == "Empty" && text("example", "number", "Number") == "Number", "rejected texts use the source text");
        check(text("example", "reworded", "English") == "Better English", "the English catalog is used where the language has no text");
        check(text("missing", "open", "Open") == "Open" && text("", "", "") == "", "a mod without a catalog uses its source text");

        Localization::Catalog reported(root, "de", mods);
        check(reported.Translate("example", "jumpThrough", "Jump through").problem.empty(), "a translated text has nothing to report");
        check(reported.Translate("example", "later", "Later").problem == "de/example.json: text/later is missing: Later", "a missing text names the file and the source text");
        check(reported.Translate("example", "LATER", "Later").problem.empty(), "a missing text is reported once");
        check(reported.Translate("example", "robbed", "{0} credits").problem == "de/example.json: text/robbed needs the placeholders of the English text: {0} credits",
            "other placeholders are reported");
        check(reported.Translate("example", "reworded", "English").problem == "de/example.json: text/reworded is missing: English",
            "falling back to the English catalog still reports the missing translation");
        check(reported.Translate("pageonly", "open", "Open").problem == "de/pageonly.json: text/open is missing: Open", "a catalog without own text is incomplete");
        check(reported.Translate("missing", "open", "Open").problem.empty(), "a mod nobody has translated is not reported");
        Localization::Catalog englishTexts(root, "en", mods);
        check(englishTexts.Translate("example", "later", "Later").problem.empty() && englishTexts.Translate("example", "count", "{0} of {1}").text == "{0}/{1}",
            "an English catalog only needs the texts it rewords");
        check(Localization::Catalog().Translate("example", "jumpThrough", "Jump through").text == "Jump through", "text is English before the language is known");
        std::filesystem::remove(root / "en/example.json");

        write("en", "osfsettings", {{"version",1},{"hotkeys",{{"openMenu",{{"label","Open mod settings"}}}}}});
        Localization::Catalog interfaceOnly(root, "en", mods);
        check(interfaceOnly.Errors().empty(), "OSF schema translations are ignored when only the interface is installed");
        write("ja", "osfsettings", {{"version",1},{"ui",{{"menu.title","設定 日本語 é"},{"keys.mouse","{number} マウス"},
            {"strings.bytes","Bad {unknown}"},{"keys.code","Bad {code"},{"missing","unused"},{"menu.default",false}}}});
        Localization::Catalog japanese(root, "ja", mods);
        check(japanese.UI().at("menu.title") == "設定 日本語 é" && japanese.UI().at("keys.mouse") == "{number} マウス", "UTF-8 and reordered placeholders retained");
        check(japanese.Errors().size() == 4 && japanese.UI().at("strings.bytes") == missing.UI().at("strings.bytes"), "unknown keys and invalid placeholders fall back per entry");
        check(Localization::Format(japanese.UI().at("keys.mouse"), {{"number","2"}}) == "2 マウス", "named formatting");
        check(Localization::Format("{value}/{value}", {{"value","$x{other}\\"}}) == "$x{other}\\/$x{other}\\", "substituted text is literal and repeated placeholders work");
        Localization::Publish(std::make_shared<Localization::Catalog>(japanese));
        check(tr("menu.title") == "設定 日本語 é", "published catalog provides native copy");
        Localization::Publish(std::make_shared<Localization::Catalog>());
        std::cout << checks << " localization checks passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
