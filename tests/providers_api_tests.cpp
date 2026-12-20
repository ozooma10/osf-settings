#include "OSFSettings_Providers.h"
#include "API/SettingsApi.h"
#include "Settings/SettingsService.h"
#include "Input/KeyActions.h"
#include "Input/HotkeyInputState.h"
#include "Core/Compatibility.h"
#include "Diagnostics/DiagnosticsService.h"
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <stdexcept>
#include <nlohmann/json.hpp>

extern "C" void* OSFSettings_RequestProvidersAPI(std::uint32_t, std::uint32_t*) noexcept;

int main()
{
    using namespace OSFSettings;
    using API::Status;
    int checks{};
    auto check = [&](bool condition) { ++checks; if (!condition) throw std::runtime_error("provider check " + std::to_string(checks)); };
    const auto root = std::filesystem::temp_directory_path() /
        ("osfsettings-providers-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup { std::filesystem::path root; ~Cleanup() { std::error_code ec; std::filesystem::remove_all(root, ec); } } cleanup{root};
    try {
        std::filesystem::create_directories(root / "schemas");
        const char* schema = R"({"groups":{"General":[
            {"key":"enabled","type":"bool","default":true},
            {"key":"binding","type":"key","default":4,"allowMouse":true},
            {"key":"count","type":"int","default":2,"min":0,"max":10},
            {"key":"scale","type":"float","default":0.5},
            {"key":"mode","type":"enum","default":"a","options":{"a":"A","b":"B"}},
            {"key":"caption","type":"string","default":"Initial","maxLength":16}
        ]}})";
        { std::ofstream out(root / "schemas/static.mod.json"); out << schema; }
        auto& backend = SettingsService::Get();
        backend.Load(root / "schemas", root / "values");
        check(backend.Start());
        API::SettingsApi settings{backend, HotkeyInputState::Get()};
        std::uint32_t version = 1;
        check(!OSFSettings_RequestProvidersAPI(0x20000, &version) && version == 0);
        auto* api = static_cast<API::Providers::IProviders*>(OSFSettings_RequestProvidersAPI(API::Providers::kVersion, &version));
        check(api && version == API::Providers::kVersion);
        // Multiple registrations may write the same backend through one callback/context.
        {
            struct SharedBackend { std::promise<void> firstEntered, releaseFirst, secondEntered; } shared;
            const auto persist = [](const char* mod, const char*, void* context) noexcept {
                auto& state = *static_cast<SharedBackend*>(context);
                if (std::string_view(mod) == "gate.first") {
                    state.firstEntered.set_value();
                    state.releaseFirst.get_future().wait();
                } else {
                    state.secondEntered.set_value();
                }
                return true;
            };
            API::Providers::Registration first{}, second{};
            check(api->Register("gate.first", schema, "{}", persist, &shared, &first) == Status::Ok &&
                api->Register("gate.second", schema, "{}", persist, &shared, &second) == Status::Ok);
            auto writing = std::async(std::launch::async, [&] { return settings.SetBool("gate.first", "enabled", false); });
            shared.firstEntered.get_future().wait();
            std::promise<void> started;
            auto queued = std::async(std::launch::async, [&] {
                started.set_value();
                return settings.SetBool("gate.second", "enabled", false);
            });
            started.get_future().wait();
            auto secondEntry = shared.secondEntered.get_future();
            const bool serialized = secondEntry.wait_for(std::chrono::milliseconds(50)) == std::future_status::timeout;
            shared.releaseFirst.set_value();
            check(writing.get() == Status::Ok && queued.get() == Status::Ok && serialized && secondEntry.wait_for(std::chrono::seconds(0)) == std::future_status::ready);
            check(api->Unregister(first) == Status::Ok && api->Unregister(second) == Status::Ok);
        }
        struct Persistence { bool accept{true}; unsigned writes{}; std::string values; } persistence;
        const auto save = [](const char*, const char* json, void* context) noexcept {
            auto& saved = *static_cast<Persistence*>(context);
            ++saved.writes;
            if (saved.accept) saved.values = json;
            return saved.accept;
        };
        {
            // Provider changes must republish consumers even if the same page and mod IDs survive.
            const char* dependent = R"({"groups":{"General":[{"key":"extra","type":"bool","default":true,
                "enabledWhen":[{"mod":"foreign","key":"mode","equals":"a"}]}]}})";
            const char* incompatible = R"({"groups":{"General":[{"key":"mode","type":"bool","default":true}]}})";
            const char* circular = R"({"groups":{"General":[{"key":"mode","type":"string","default":"a",
                "visibleWhen":[{"mod":"dependent","key":"extra","equals":true}]}]}})";
            API::Providers::Registration consumer{}, target{};
            Persistence saved;
            check(api->Register("dependent", dependent, "{}", save, &saved, &consumer) == Status::Ok);
            const auto current = [&] { return backend.FindMod("dependent")->schema; };
            const auto missing = current();
            check(!missing->conditionWarnings.empty() && missing->FindSetting("extra")->enabledWhen.front().values.empty());
            check(api->Register("foreign", schema, "{}", save, &saved, &target) == Status::Ok);
            const auto bound = current();
            check(bound->conditionWarnings.empty() && bound->FindSetting("extra")->enabledWhen.front().values ==
                std::vector<SettingValue>{ EnumValue{ "a" } } && missing->FindSetting("extra")->enabledWhen.front().values.empty());
            check(api->Register("foreign", incompatible, "{}", save, &saved, &target) == Status::Ok);
            check(current()->FindSetting("extra")->enabledWhen.front().values.empty() && !current()->conditionWarnings.empty());
            check(api->Register("foreign", circular, "{}", save, &saved, &target) == Status::Ok);
            check(current()->conditionWarnings.size() == 1 && current()->conditionWarnings.front().contains("cycle") &&
                backend.FindMod("foreign")->schema->FindSetting("mode")->visibleWhen.front().values.empty());
            check(api->Register("foreign", schema, "{}", save, &saved, &target) == Status::Ok);
            check(current()->conditionWarnings.empty() && current()->FindSetting("extra")->enabledWhen.front().values.size() == 1);
            check(api->Unregister(target) == Status::Ok && current()->FindSetting("extra")->enabledWhen.front().values.empty());
            check(api->Unregister(consumer) == Status::Ok);
        }
        {
            // Input caches only depend on committed bindings and provider/schema lifetime.
            auto bindingRevision = backend.BindingRevision();
            Persistence saved;
            API::Providers::Registration registration{};
            check(api->Register("revision.keys", schema, "{}", save, &saved, &registration) == Status::Ok);
            check(backend.BindingRevision() > bindingRevision);
            bindingRevision = backend.BindingRevision();
            const auto allValues = backend.Revision();
            check(settings.SetFloat("revision.keys", "scale", 0.75) == Status::Ok &&
                backend.Revision() > allValues && backend.BindingRevision() == bindingRevision);
            check(settings.Reset("revision.keys", "scale") == Status::Ok && backend.BindingRevision() == bindingRevision);
            saved.accept = false;
            check(settings.SetKey("revision.keys", "binding", 5) == Status::SaveFailed && backend.BindingRevision() == bindingRevision);
            saved.accept = true;
            check(settings.SetKey("revision.keys", "binding", 5) == Status::Ok && backend.BindingRevision() > bindingRevision);
            bindingRevision = backend.BindingRevision();
            check(settings.SetKey("revision.keys", "binding", 5) == Status::Ok && backend.BindingRevision() == bindingRevision);
            check(settings.Reset("revision.keys", "binding") == Status::Ok && backend.BindingRevision() > bindingRevision);
            bindingRevision = backend.BindingRevision();
            check(settings.SetInt("revision.keys", "count", 5) == Status::Ok && backend.BindingRevision() == bindingRevision);
            check(settings.ResetMod("revision.keys") == Status::Ok && backend.BindingRevision() > bindingRevision);
            bindingRevision = backend.BindingRevision();
            check(settings.ResetMod("revision.keys") == Status::Ok && backend.BindingRevision() == bindingRevision);
            check(api->Register("revision.keys", schema, "{}", save, &saved, &registration) == Status::Ok &&
                backend.BindingRevision() > bindingRevision);
            bindingRevision = backend.BindingRevision();
            check(api->Unregister(registration) == Status::Ok && backend.BindingRevision() > bindingRevision);
        }
        API::Providers::Registration token{};
        check(api->Register("nul.extra", schema, "{}", save, &persistence, &token) == Status::InvalidValue && !token);
        check(persistence.writes == 0 && !backend.FindMod("provider.mod"));
        check(api->Register("static.mod", schema, "{}", save, &persistence, &token) == Status::AlreadyRegistered && token == 0);
        const auto revision = backend.Revision();
        check(api->Register("provider.mod", schema, R"({"enabled":false,"count":5})", save, &persistence, &token) == Status::Ok && token);
        check(backend.Revision() > revision);
        bool enabled = true;
        check(settings.GetBool("provider.mod", "enabled", &enabled) == Status::Ok && !enabled);
        check(!std::filesystem::exists(root / "values/provider.mod.json"));
        API::Providers::Registration intruder{};
        check(api->Register("provider.mod", schema, "{}", save, &persistence, &intruder) == Status::AlreadyRegistered && !intruder);
        check(settings.SetBool("provider.mod", "enabled", true) == Status::Ok);
        check(nlohmann::json::parse(persistence.values)["count"] == 5 && persistence.writes == 1);
        check(settings.SetBool("provider.mod", "enabled", true) == Status::Ok &&
            settings.Reset("provider.mod", "enabled") == Status::Ok && persistence.writes == 1);
        persistence.accept = false;
        check(settings.SetBool("provider.mod", "enabled", false) == Status::SaveFailed);
        check(settings.GetBool("provider.mod", "enabled", &enabled) == Status::Ok && enabled);
        check(settings.SetInt("provider.mod", "count", 11) == Status::InvalidValue && persistence.writes == 2);
        persistence.accept = true;
        check(api->Register("provider.mod", schema, "{}", save, &persistence, &token) == Status::Ok);
        std::int64_t count{};
        check(settings.GetInt("provider.mod", "count", &count) == Status::Ok && count == 5);
        unsigned fired{};
        API::Subscription keyToken{};
        check(api->SubscribeKey("provider.mod", "binding", [](const char*, const char*, void* context) noexcept { ++*static_cast<unsigned*>(context); }, &fired, &keyToken) == Status::Ok);
        KeyActions::Get().Process(4);
        check(fired == 1);
        const auto block = HotkeyInputState::Get().AcquireBlock();
        KeyActions::Get().Process(4);
        check(fired == 1);
        check(HotkeyInputState::Get().ReleaseBlock(block));
        check(settings.SetKey("provider.mod", "binding", 5) == Status::Ok);
        KeyActions::Get().Process(4);
        KeyActions::Get().Process(5);
        check(fired == 2);
        check(api->UnsubscribeKey(keyToken) == Status::Ok);
        KeyActions::Get().Process(5);
        check(fired == 2);
        struct Self { API::Providers::IProviders* api; API::Subscription token{}; unsigned fired{}; } self{api};
        check(api->SubscribeKey("provider.mod", "binding", [](const char*, const char*, void* context) noexcept {
            auto& self = *static_cast<Self*>(context); ++self.fired; self.api->UnsubscribeKey(self.token);
        }, &self, &self.token) == Status::Ok);
        KeyActions::Get().Process(5);
        KeyActions::Get().Process(5);
        check(self.fired == 1);

        auto& actions = KeyActions::Get();
        static unsigned gameplayChecks{};
        const auto gameplay = +[] { ++gameplayChecks; return true; };
        actions.Process(65, gameplay);
        check(!gameplayChecks); // No observers, so the engine's menu state is irrelevant.
        std::string order;
        std::uint64_t late{};
        const auto first = actions.Subscribe("late.keys", "first", [&] {
            order.push_back('A');
            if (order.size() == 1) {
                check(settings.SetKey("late.keys", "second", 65) == Status::Ok);
                late = actions.Subscribe("late.keys", "first", [&] { order.push_back('C'); });
            }
        });
        const auto second = actions.Subscribe("late.keys", "second", [&] { order.push_back('B'); });
        actions.Process(65, gameplay);
        check(!gameplayChecks && order.empty()); // Subscriptions may precede their provider.
        const char* keySchema = R"({"groups":{"G":[{"key":"first","type":"key","default":65},{"key":"second","type":"key","default":66}]}})";
        API::Providers::Registration keyProvider{};
        Persistence keySave;
        check(api->Register("late.keys", keySchema, "{}", save, &keySave, &keyProvider) == Status::Ok);
        actions.Process(71, gameplay);
        check(!gameplayChecks); // An unrelated press skips the engine check even with observers.
        actions.Process(65, gameplay);
        check(gameplayChecks == 1 && order == "AB" && late); // A rebind during dispatch affects the next observer.
        actions.Process(65, gameplay);
        check(gameplayChecks == 2 && order == "ABABC"); // New observers wait for the next press.
        check(actions.Unsubscribe(first) && actions.Unsubscribe(second) && actions.Unsubscribe(late));

        // Regression: emptying all listeners inside a key callback must not leave stale tokens in m_byKey.
        unsigned drainCalls{};
        std::uint64_t drainA{}, drainB{};
        drainA = actions.Subscribe("late.keys", "first", [&] {
            ++drainCalls;
            check(actions.Unsubscribe(drainA));
            check(actions.Unsubscribe(drainB));
        });
        drainB = actions.Subscribe("late.keys", "first", [&] { ++drainCalls; });
        actions.Process(65);
        actions.Process(65);
        check(drainCalls == 1);

        // Concurrent stress: hammer Process() while another thread rapidly subscribes,
        // unsubscribes (including emptying all listeners), and rebinds the same key.
        {
            std::atomic_bool running{ true };
            std::atomic_uint64_t stressHits{};
            std::atomic_bool readerFailed{};
            auto reader = std::async(std::launch::async, [&] {
                try {
                    while (running.load(std::memory_order_relaxed)) {
                        actions.Process(65, [] { return true; });
                        actions.Process(66, [] { return true; });
                    }
                } catch (...) {
                    readerFailed.store(true, std::memory_order_release);
                }
            });
            const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
            std::uint32_t iteration{};
            while (std::chrono::steady_clock::now() < until) {
                const auto a = actions.Subscribe("late.keys", "first", [&] {
                    stressHits.fetch_add(1, std::memory_order_relaxed);
                });
                const auto b = actions.Subscribe("late.keys", "second", [&] {
                    stressHits.fetch_add(1, std::memory_order_relaxed);
                });
                if ((iteration & 7u) == 0u) {
                    const std::uint32_t targetKey = (iteration & 8u) ? 66u : 65u;
                    check(settings.SetKey("late.keys", "second", targetKey) == Status::Ok);
                }
                check(actions.Unsubscribe(a));
                check(actions.Unsubscribe(b));
                ++iteration;
            }
            running.store(false, std::memory_order_relaxed);
            reader.get();
            check(!readerFailed.load(std::memory_order_acquire) && iteration > 0);
            check(settings.SetKey("late.keys", "second", 65) == Status::Ok);
        }

        std::promise<void> entered, release, retiring;
        auto released = release.get_future();
        const auto waiting = actions.Subscribe("late.keys", "first", [&] { entered.set_value(); released.wait(); });
        auto delivering = std::async(std::launch::async, [&] { actions.Process(65); });
        entered.get_future().wait();
        auto removed = std::async(std::launch::async, [&] { retiring.set_value(); return actions.Unsubscribe(waiting); });
        retiring.get_future().wait();
        const bool waited = removed.wait_for(std::chrono::milliseconds(15)) == std::future_status::timeout;
        release.set_value();
        delivering.get();
        check(waited && removed.get());

        const auto beforeRemoval = actions.Subscribe("late.keys", "first", [&] { order.push_back('D'); });
        actions.RefreshBindings();
        actions.Process(65, gameplay);
        check(api->Unregister(keyProvider) == Status::Ok);
        actions.RefreshBindings();
        actions.Process(65, gameplay);
        check(order == "ABABCD" && gameplayChecks == 3 && actions.Unsubscribe(beforeRemoval));
        check(settings.SetInt("provider.mod", "count", 7) == Status::Ok);
        check(settings.SetFloat("provider.mod", "scale", 0.75) == Status::Ok);
        check(settings.SetEnum("provider.mod", "mode", "b") == Status::Ok);
        const std::string caption = "MiXeD Caf\xC3\xA9";
        check(settings.SetString("provider.mod", "caption", caption.data(), static_cast<std::uint32_t>(caption.size())) == Status::Ok);
        char text[32]{}; std::uint32_t required{}; double scale{};
        check(settings.GetFloat("provider.mod", "scale", &scale) == Status::Ok && scale == 0.75);
        check(settings.GetEnum("provider.mod", "mode", text, sizeof(text), &required) == Status::Ok && std::string(text) == "b");
        check(settings.GetString("provider.mod", "caption", text, sizeof(text), &required) == Status::Ok && std::string(text) == caption);
        const auto typedValues = nlohmann::json::parse(persistence.values);
        check(typedValues.size() == 6 && typedValues["count"] == 7 && typedValues["scale"] == 0.75 &&
            typedValues["mode"] == "b" && typedValues["caption"] == caption);
        const auto validWrites = persistence.writes;
        check(settings.SetEnum("provider.mod", "mode", "missing") == Status::InvalidValue);
        check(settings.SetString("provider.mod", "caption", "too long for this setting", 25) == Status::InvalidValue);
        check(persistence.writes == validWrites);
        check(settings.ResetMod("provider.mod") == Status::Ok);
        const auto resetValues = nlohmann::json::parse(persistence.values);
        check(resetValues.size() == 6 && resetValues["enabled"] == true && resetValues["count"] == 2 && resetValues["binding"] == 4 &&
            resetValues["scale"] == 0.5 && resetValues["mode"] == "a" && resetValues["caption"] == "Initial");
        const auto resetWrites = persistence.writes;
        check(settings.ResetMod("provider.mod") == Status::Ok && persistence.writes == resetWrites);
        check(api->Unregister(token) == Status::Ok);
        check(settings.GetBool("provider.mod", "enabled", &enabled) == Status::UnknownMod);
        check(api->Unregister(token) == Status::InvalidArgument);
        check(settings.GetBool("static.mod", "enabled", &enabled) == Status::Ok);

        // OSF UI v2's translated Animation 1.4 camera option must retain the legacy empty value.
        const char* animationSchema = R"({"id":"osf.animation","title":"OSF Animation","groups":{"General":[
            {"key":"hotkeys.openBrowser","type":"key","default":255,"allowMouse":true},
            {"key":"hotkeys.openWheel","type":"key","default":255,"allowMouse":true},
            {"key":"launch.camera","type":"enum","default":"","options":{
                "":"Use scene","thirdperson_hold":"Third person","scene_orbit":"Scene orbit",
                "freefly":"Free fly","vanity_orbit":"Vanity orbit"}}
        ]}})";
        Persistence animationSave;
        API::Providers::Registration animationToken{};
        check(api->Register("osf.animation", animationSchema, "{}", save, &animationSave, &animationToken) == Status::Ok && animationToken);
        check(settings.GetEnum("osf.animation", "launch.camera", nullptr, 0, &required) == Status::BufferTooSmall && required == 1);
        text[0] = 'x';
        check(settings.GetEnum("osf.animation", "launch.camera", text, 1, &required) == Status::Ok && text[0] == '\0' && required == 1);
        API::Client client;
        check(client.Attach(&settings));
        std::string camera = "unchanged";
        check(client.GetEnum("osf.animation", "launch.camera", camera) == Status::Ok && camera.empty());
        unsigned cameraChanges{};
        API::Subscription cameraSubscription{};
        check(settings.Subscribe("osf.animation", [](const char*, const char* key, void* context) noexcept {
            if (key && std::string_view(key) == "launch.camera") ++*static_cast<unsigned*>(context);
        }, &cameraChanges, &cameraSubscription) == Status::Ok);
        backend.DispatchChanges();
        check(settings.SetEnum("osf.animation", "launch.camera", "freefly") == Status::Ok);
        backend.DispatchChanges();
        check(cameraChanges == 1 && nlohmann::json::parse(animationSave.values)["launch.camera"] == "freefly");
        animationSave.accept = false;
        check(settings.SetEnum("osf.animation", "launch.camera", "") == Status::SaveFailed);
        check(client.GetEnum("osf.animation", "launch.camera", camera) == Status::Ok && camera == "freefly");
        animationSave.accept = true;
        check(settings.SetEnum("osf.animation", "launch.camera", "") == Status::Ok);
        backend.DispatchChanges();
        check(cameraChanges == 2 && nlohmann::json::parse(animationSave.values)["launch.camera"] == "");
        check(settings.SetEnum("osf.animation", "launch.camera", "Use scene") == Status::InvalidValue);
        check(settings.Unsubscribe(cameraSubscription) == Status::Ok);
        check(api->Unregister(animationToken) == Status::Ok);
        animationToken = 0;
        check(api->Register("osf.animation", animationSchema, animationSave.values.c_str(), save, &animationSave, &animationToken) == Status::Ok);
        check(client.GetEnum("osf.animation", "launch.camera", camera) == Status::Ok && camera.empty());
        check(settings.SetEnum("osf.animation", "launch.camera", "scene_orbit") == Status::Ok &&
            settings.Reset("osf.animation", "launch.camera") == Status::Ok);
        check(client.GetEnum("osf.animation", "launch.camera", camera) == Status::Ok && camera.empty());
        check(api->Unregister(animationToken) == Status::Ok);
        API::Providers::Registration replacementToken{};
        check(api->Register("replacement", schema, R"({"enabled":false,"count":8,"mode":"b","caption":"Saved"})", save, &persistence, &replacementToken) == Status::Ok);
        auto detached = backend.FindMod("replacement");
        const char* replacementSchema = R"({"groups":{"New":[
            {"key":"added","type":"bool","default":false},
            {"key":"caption","type":"string","default":"Fresh","maxLength":16},
            {"key":"count","type":"int","default":2,"min":0,"max":3},
            {"key":"enabled","type":"string","default":"Changed type"},
            {"key":"mode","type":"enum","default":"a","options":{"a":"A"}}
        ]}})";
        const auto writesBeforeReplace = persistence.writes;
        check(api->Register("replacement", replacementSchema, "{}", save, &persistence, &replacementToken) == Status::Ok);
        const auto replaced = backend.FindMod("replacement");
        check(replaced->schema->groups[0].id == "New" && std::get<SettingDefinition>(replaced->schema->groups[0].controls[0]).key == "added");
        check(std::get<std::string>(*replaced->GetValue("caption")) == "Saved" && std::get<std::int64_t>(*replaced->GetValue("count")) == 2);
        check(std::get<std::string>(*replaced->GetValue("enabled")) == "Changed type" && std::get<EnumValue>(*replaced->GetValue("mode")).value == "a");
        check(!replaced->GetValue("binding") && !std::get<bool>(*replaced->GetValue("added")) && persistence.writes == writesBeforeReplace);
        check(std::get<std::int64_t>(*detached->GetValue("count")) == 8 && std::get<EnumValue>(*detached->GetValue("mode")).value == "b");
        check(std::get<std::int64_t>(*backend.FindMod("replacement")->GetValue("count")) == 2);
        check(api->Unregister(replacementToken) == Status::Ok);
        replacementToken = 0;
        check(api->Register("replacement", schema, "{}", save, &persistence, &replacementToken) == Status::Ok);
        check(std::get<bool>(*backend.FindMod("replacement")->GetValue("enabled")) && api->Unregister(replacementToken) == Status::Ok);

        // Drive the same refresh the permanent dispatcher performs after runtime schema changes.
        auto& diagnostics = DiagnosticsService::Get();
        check(diagnostics.Report({.modId="other", .id="keep", .title="Unrelated issue"}));
        const auto dependency = [&](std::string_view id = "dependency:dependency.provider") -> std::optional<ModIssue> {
            for (const auto& issue : diagnostics.Snapshot())
                if (issue.id == id) return issue;
            return std::nullopt;
        };
        API::Providers::Registration consumerToken{}, providerToken{};
        check(api->Register("dependency.consumer", R"({"dependencies":{"dependency.provider":"2.0.0","dependency.provider":"1.0.0"},"groups":{}})",
            "{}", save, &persistence, &consumerToken) == Status::InvalidValue && !consumerToken);
        check(api->Register("dependency.consumer", R"({"dependencies":{"dependency.provider":"2.0.0","osfsettings":"65535.65535.65535"},"groups":{}})",
            "{}", save, &persistence, &consumerToken) == Status::Ok);
        ReportCompatibilityIssues();
        check(dependency() && dependency()->installedVersion.empty());
        const auto selfDependency = dependency("dependency:osfsettings");
        check(!backend.FindMod("osfsettings") && selfDependency && !selfDependency->installedVersion.empty() &&
            selfDependency->requiredVersion == "65535.65535.65535");
        auto providerSchema = nlohmann::json::parse(schema);
        providerSchema["version"] = "2.0.0";
        check(api->Register("dependency.provider", providerSchema.dump().c_str(), "{}", save, &persistence, &providerToken) == Status::Ok);
        ReportCompatibilityIssues();
        check(!dependency());
        const auto schemaRevision = backend.SchemaRevision(), issueRevision = diagnostics.Revision();
        check(settings.SetBool("dependency.provider", "enabled", false) == Status::Ok);
        ReportCompatibilityIssues();
        check(backend.SchemaRevision() == schemaRevision && diagnostics.Revision() == issueRevision);
        providerSchema["version"] = "1.0.0";
        check(api->Register("dependency.provider", providerSchema.dump().c_str(), "{}", save, &persistence, &providerToken) == Status::Ok);
        ReportCompatibilityIssues();
        check(dependency() && dependency()->installedVersion == "1.0.0" && dependency()->requiredVersion == "2.0.0");
        const auto replacedRevision = backend.SchemaRevision();
        API::Providers::Registration wrongOwner{};
        check(api->Register("dependency.provider", providerSchema.dump().c_str(), "{}", save, &persistence, &wrongOwner) == Status::AlreadyRegistered);
        check(backend.SchemaRevision() == replacedRevision);
        check(api->Unregister(providerToken) == Status::Ok);
        ReportCompatibilityIssues();
        check(dependency() && dependency()->installedVersion.empty());
        check(api->Register("dependency.consumer", R"({"dependencies":{"osfsettings":"0.0.0"},"groups":{}})",
            "{}", save, &persistence, &consumerToken) == Status::Ok);
        ReportCompatibilityIssues();
        check(!dependency("dependency:osfsettings"));
        check(api->Unregister(consumerToken) == Status::Ok);
        ReportCompatibilityIssues();
        check(!dependency() && diagnostics.Snapshot().size() == 1 && diagnostics.Snapshot()[0].id == "keep");
        std::cout << checks << " provider checks passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
