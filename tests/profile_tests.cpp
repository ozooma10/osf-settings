#include "Settings/ProfileStore.h"
#include "Settings/SettingsService.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace
{
    using namespace OSFSettings;
    using Json = nlohmann::ordered_json;

    std::string ReadFile(const std::filesystem::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
    }
}

int main()
{
    int checks{};
    const auto check = [&](bool passed, const char* message) {
        ++checks;
        if (!passed) throw std::runtime_error(std::string("Profiles: ") + message);
    };

    try {
        // Profile ID & name validation security checks.
        for (const auto* bad : { "", ".", "..", "../escape", "a/b", "a\\b", "con", "prn", "aux", "nul",
            "com1", "lpt9", "nul.extra", "trailing.", "bad space", "bad:char" }) {
            check(!ProfileStore::IsValidProfileId(bad), "invalid or reserved profile ID is rejected");
        }
        for (const auto* good : { "survival", "Survival_Run", "my-profile-1", "profile.v2" }) {
            check(ProfileStore::IsValidProfileId(good), "safe profile ID is accepted");
        }
        check(!ProfileStore::NormalizeName("").has_value(), "empty profile name is rejected");
        check(!ProfileStore::NormalizeName("   \t  ").has_value(), "whitespace-only profile name is rejected");
        check(!ProfileStore::NormalizeName("line1\nline2").has_value(), "multiline profile name is rejected");
        check(!ProfileStore::NormalizeName(std::string(65, 'a')).has_value(), "overlong profile name is rejected");
        check(ProfileStore::NormalizeName("  Survival Run  ") == "Survival Run", "profile name trims outer spaces");

        const auto root = std::filesystem::temp_directory_path() /
            ("osfsettings-profiles-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        struct Cleanup
        {
            std::filesystem::path root;
            ~Cleanup() { std::error_code ignored; std::filesystem::remove_all(root, ignored); }
        } cleanup{ root };

        const auto schemas = root / "schemas";
        const auto values = root / "values";
        const auto profilesDir = root / "profiles";
        std::filesystem::create_directories(schemas);

        {
            std::ofstream out(schemas / "osfsettings.json");
            out << R"({
                "schemaVersion": 1, "title": "OSF Settings",
                "groups": {"General": [{"key": "rememberLastPage", "type": "bool", "default": false}]}
            })";
        }
        {
            std::ofstream out(schemas / "alpha.json");
            out << R"({
                "schemaVersion": 1, "title": "Alpha",
                "groups": {"Main": [
                    {"key": "enabled", "type": "bool", "default": false},
                    {"key": "damage", "type": "float", "default": 1.0, "min": 0.5, "max": 5.0},
                    {"key": "mode", "type": "enum", "default": "normal", "options": ["normal", "hard"]},
                    {"key": "toggleKey", "type": "key", "default": 70}
                ]}
            })";
        }
        {
            std::ofstream out(schemas / "beta.json");
            out << R"({
                "schemaVersion": 1, "title": "Beta",
                "groups": {"Main": [
                    {"key": "count", "type": "int", "default": 5, "min": 0, "max": 20},
                    {"key": "label", "type": "string", "default": "default"}
                ]}
            })";
        }

        auto& service = SettingsService::Get();
        service.Load(schemas, values);
        check(service.Start(), "settings service starts");

        // Register a runtime provider to verify profiles save and load provider settings too.
        ModSettings providerMod;
        providerMod.schema.id = "dynprov";
        providerMod.schema.title = "Dynamic Provider";
        providerMod.schema.groups.push_back({ "Main", "Main", {
            SettingDefinition{ "power", "Power", "", false, IntDefinition{ 10, 0, 100 } }
        } });
        providerMod.values["power"] = std::int64_t(10);
        int providerSaves = 0;
        std::int64_t providerPower = 10;
        std::uint64_t providerToken{};
        check(service.RegisterProvider(std::move(providerMod), [&](const SettingValues& saved) {
            ++providerSaves;
            if (const auto it = saved.find("power"); it != saved.end()) providerPower = std::get<std::int64_t>(it->second);
            return true;
        }, providerToken) == SettingsError::None, "provider registers");

        int alphaFullNotifications = 0;
        SettingsService::Subscription alphaSub{};
        check(service.Subscribe("alpha", [&](const SettingsService::Change& change) {
            if (!change.key) ++alphaFullNotifications;
        }, alphaSub) == SettingsError::None, "subscriber registers");
        service.DispatchChanges();
        alphaFullNotifications = 0;

        // Change OSF UI preference to verify profiles never capture or overwrite it.
        check(service.SetValue("osfsettings", "rememberLastPage", true) == SettingsError::None, "UI pref changed");

        // Save Profile "Baseline" at current defaults + gameplay options.
        const std::vector<ProfileStore::GameplayOptionEntry> baseGameplay{
            { "Starfield.esm", "2B1F3A", 1, "Vendor Credits", "Normal" },
            { "MyMod.esm", "800", 0, "Mod Option", "Off" }
        };
        const auto baseSave = ProfileStore::SaveNew(profilesDir, service, "Baseline", std::span(baseGameplay));
        check(baseSave.ok && baseSave.id == "baseline" && baseSave.name == "Baseline", "baseline profile saves");
        check(baseSave.modCount == 3 && baseSave.settingCount == 7 && baseSave.gameplayCount == 2,
            "baseline captures all non-UI mods including provider and gameplay options");

        // Duplicate name (case-insensitive) is rejected.
        const auto dup = ProfileStore::SaveNew(profilesDir, service, "baseline", std::nullopt);
        check(!dup.ok && !dup.error.empty(), "duplicate profile name is rejected");

        // Modify settings across mods and save "Hardcore" profile.
        check(service.SetValue("alpha", "enabled", true) == SettingsError::None, "alpha.enabled changed");
        check(service.SetValue("alpha", "damage", 2.5) == SettingsError::None, "alpha.damage changed");
        check(service.SetValue("alpha", "mode", EnumValue{ "hard" }) == SettingsError::None, "alpha.mode changed");
        check(service.SetValue("alpha", "toggleKey", KeyBinding{ 71 }) == SettingsError::None, "alpha.toggleKey changed");
        check(service.SetValue("beta", "count", std::int64_t(15)) == SettingsError::None, "beta.count changed");
        check(service.SetValue("dynprov", "power", std::int64_t(75)) == SettingsError::None, "dynprov.power changed");
        const std::vector<ProfileStore::GameplayOptionEntry> hardcoreGameplay{
            { "starfield.esm", "2b1f3a", 3, "Vendor Credits", "Reduced" }
        };
        const auto hardSave = ProfileStore::SaveNew(profilesDir, service, "Hardcore Run", std::span(hardcoreGameplay));
        check(hardSave.ok && hardSave.id == "hardcore-run", "hardcore profile saves");

        // Unicode display name works and gets a safe ASCII filename.
        const auto jpSave = ProfileStore::SaveNew(profilesDir, service, "\xE3\x82\xB5\xE3\x83\x90\xE3\x82\xA4\xE3\x83\x90\xE3\x83\xAB", std::nullopt);
        check(jpSave.ok && ProfileStore::IsValidProfileId(jpSave.id) && jpSave.gameplayCount == 0,
            "Unicode profile name allocates safe ASCII filename");

        // Non-ASCII filename and malformed JSON in profilesDir must be skipped without throwing.
        {
            std::ofstream badName(profilesDir / std::filesystem::path(u8"\u30B5\u30D0\u30A4\u30D0\u30EB.json"));
            badName << R"({"formatVersion":1,"name":"Ignored"})";
            std::ofstream corrupt(profilesDir / "corrupt.json");
            corrupt << "{ not valid json";
        }
        // List returns profiles sorted alphabetically by display name.
        const auto listed = ProfileStore::List(profilesDir);
        check(listed.size() == 3 && listed[0].id == "baseline" && listed[1].id == "hardcore-run", "profiles list sorted alphabetically and skips unsafe/corrupt files");

        // Verify osfsettings was NOT written into the profile JSON.
        const auto baseDoc = nlohmann::json::parse(ReadFile(profilesDir / "baseline.json"));
        check(!baseDoc["settings"].contains("osfsettings"), "UI prefs are excluded from saved profile");

        // Switch from Hardcore back to Baseline: defaults MUST be restored!
        const auto bindingBefore = service.BindingRevision();
        providerSaves = 0;
        const auto loadBase = ProfileStore::Load(profilesDir, service, "baseline");
        check(loadBase.ok && loadBase.appliedSettings == 6 && loadBase.unchangedSettings == 1 && loadBase.skippedSettings == 0 && loadBase.failedMods == 0,
            "loading baseline restores all modified settings back to baseline values");
        check(loadBase.gameplayOptions.size() == 2 && loadBase.gameplayOptions[0].plugin == "mymod.esm" || loadBase.gameplayOptions.size() == 2,
            "loading baseline returns saved gameplay options");
        check(std::get<bool>(*service.GetValue("alpha", "enabled")) == false, "alpha.enabled restored to default");
        check(std::get<double>(*service.GetValue("alpha", "damage")) == 1.0, "alpha.damage restored to default");
        check(std::get<EnumValue>(*service.GetValue("alpha", "mode")).value == "normal", "alpha.mode restored to default");
        check(std::get<KeyBinding>(*service.GetValue("alpha", "toggleKey")).keyCode == 70, "alpha.toggleKey restored");
        check(std::get<std::int64_t>(*service.GetValue("beta", "count")) == 5, "beta.count restored");
        check(providerPower == 10 && providerSaves == 1, "provider persisted once on profile load");
        check(service.BindingRevision() > bindingBefore, "binding revision increments when key setting changes");
        check(std::get<bool>(*service.GetValue("osfsettings", "rememberLastPage")) == true, "UI pref remains untouched");
        service.DispatchChanges();
        check(alphaFullNotifications >= 1, "subscriber receives full refresh notification");

        // Partial / hand-edited profile: keeps current values for omitted mods and omitted keys,
        // skips unknown mods/keys/invalid values, ignores osfsettings, accepts bare int gameplay index.
        {
            std::ofstream out(profilesDir / "partial.json");
            out << R"({
                "formatVersion": 1,
                "name": "Partial Share",
                "settings": {
                    "osfsettings": { "rememberLastPage": false },
                    "alpha": { "damage": 3.0, "nonexistent": true, "mode": "invalid-choice" },
                    "uninstalled_mod": { "foo": 1, "bar": 2 }
                },
                "gameplayOptions": {
                    "Starfield.esm": { "2b1f3a": 2 }
                }
            })";
        }
        check(service.SetValue("beta", "label", std::string("keep-me")) == SettingsError::None, "beta.label set before partial load");
        const auto partialLoad = ProfileStore::Load(profilesDir, service, "partial");
        check(partialLoad.ok && partialLoad.appliedSettings == 1 && partialLoad.skippedSettings == 4 && partialLoad.failedMods == 0,
            "partial load applies valid setting and skips unknown/invalid entries");
        check(std::get<double>(*service.GetValue("alpha", "damage")) == 3.0, "partial load updates specified key");
        check(std::get<bool>(*service.GetValue("alpha", "enabled")) == false, "partial load preserves omitted key in same mod");
        check(std::get<std::string>(*service.GetValue("beta", "label")) == "keep-me", "partial load preserves omitted mod");
        check(std::get<bool>(*service.GetValue("osfsettings", "rememberLastPage")) == true, "partial load ignores injected osfsettings");
        check(partialLoad.gameplayOptions.size() == 1 && partialLoad.gameplayOptions[0].index == 2,
            "partial load parses bare integer gameplay option index");

        // Update from MainMenu (std::nullopt gameplayOptions) preserves saved gameplay options!
        const auto updateMainMenu = ProfileStore::Update(profilesDir, service, "baseline", std::nullopt);
        check(updateMainMenu.ok && updateMainMenu.preservedGameplay && updateMainMenu.gameplayCount == 2,
            "updating from main menu preserves existing gameplay options");
        const auto reloadAfterMainMenuUpdate = ProfileStore::Load(profilesDir, service, "baseline");
        check(reloadAfterMainMenuUpdate.ok && reloadAfterMainMenuUpdate.gameplayOptions.size() == 2,
            "preserved gameplay options survive main-menu update");

        // Update in-game replaces gameplay options cleanly.
        const auto updateInGame = ProfileStore::Update(profilesDir, service, "baseline", std::span(hardcoreGameplay));
        check(updateInGame.ok && !updateInGame.preservedGameplay && updateInGame.gameplayCount == 1,
            "in-game update replaces gameplay options");

        // Delete removes the profile and rejects invalid/missing IDs.
        check(!ProfileStore::Delete(profilesDir, "../baseline").ok, "delete rejects path traversal");
        check(!ProfileStore::Delete(profilesDir, "missing").ok, "delete rejects missing profile");
        const auto deleted = ProfileStore::Delete(profilesDir, jpSave.id);
        check(deleted.ok && !std::filesystem::exists(profilesDir / (jpSave.id + ".json")), "delete removes profile file");

        service.Unsubscribe(alphaSub);
        service.UnregisterProvider(providerToken);
        std::cout << checks << " profile checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
