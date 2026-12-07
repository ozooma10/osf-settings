#include "API/SettingsApi.h"
#include "Input/ContextHotkeys.h"
#include "Input/KeyCapture.h"
#include "Settings/Localization.h"
#include "Settings/SettingsJson.h"
#include "Settings/SettingsService.h"

#include <chrono>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <tuple>

int main()
{
    using namespace OSFSettings;
    const auto root = std::filesystem::temp_directory_path() / ("osfsettings-context-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code ec; std::filesystem::remove_all(path, ec); }
    } cleanup{root};
    const auto expect = [](bool ok, const char* description) {
        if (!ok) throw std::runtime_error(description);
    };
    try {
        std::filesystem::create_directories(root / "schemas");
        std::filesystem::create_directories(root / "values");
        std::ofstream(root / "values" / "example.json") << R"({"formatVersion":1,"values":{"oldCamera":6,"oldCamera.gamepad":512}})";
        // These actions adopt existing key settings, as a mod keeping players' saved assignments would.
        std::ofstream(root / "schemas" / "example.json") << R"({
            "schemaVersion":1, "hotkeys":{
                "advance":{"label":"Advance","context":"Scene playback","key":"play"},
                "inspect":{"label":"Inspect","context":"Inspection","key":"look"},
                "freecam":{"label":"Free camera","context":"Scene camera","key":"camera","alternateKey":"oldCamera","gamepadDefault":"R3"}},
            "groups":{"main":[{"type":"key","key":"play","default":32,"allowUnbound":true},
                              {"type":"key","key":"look","default":32},
                              {"type":"key","key":"camera","default":4,"allowMouse":true,"allowUnbound":true},
                              {"type":"key","key":"oldCamera","default":187,"allowMouse":true}]}
        })";
        auto& settings = SettingsService::Get();
        settings.Load(root / "schemas", root / "values");
        expect(settings.LoadErrors().empty() && settings.Start(), "schema loads");
        expect(settings.Inspect("example", [](const ModSettings* mod) {
            return mod && std::get<KeyBinding>(*mod->GetValue("look.alternate")).keyCode == KeyBinding::Unbound;
        }), "a generated alternate slot starts unbound");
        std::istringstream clash(R"({"hotkeys":{"inspect":{"label":"Inspect","context":"Inspection","key":"look"}},
            "groups":{"main":[{"type":"key","key":"look","default":32},{"type":"bool","key":"look.alternate","default":true}]}})");
        std::string error;
        expect(!SettingsJson::ParseSchema(clash, "clash", error) && error.find("look.alternate") != std::string::npos,
            "a setting that takes a generated alternate slot's name fails the schema");

        // The plain form: OSF names and owns every slot.
        std::istringstream plain(R"({"groups":{},"hotkeys":{"go":{"label":"Go","default":"Mouse3","allowMouse":true,"gamepadDefault":"r3","context":"Travel"}}})");
        const auto parsed = SettingsJson::ParseSchema(plain, "plain", error);
        expect(parsed && parsed->groups.size() == 1 && parsed->groups[0].id == "General" && parsed->groups[0].controls.size() == 4 &&
            parsed->hotkeys.size() == 1 && parsed->hotkeys[0].bindingKey == "hotkey.go" && parsed->hotkeys[0].alternateKey == "hotkey.go.alternate" &&
            parsed->hotkeys[0].context == "Travel", "a hotkey with a context generates its four slots in General");
        const ModSettings plainMod{ *parsed, {} };
        const auto code = [&](const char* key) { return std::get<KeyBinding>(*plainMod.GetValue(key)).keyCode; };
        expect(code("hotkey.go") == 4 && code("hotkey.go.gamepad") == 0x80 && code("hotkey.go.alternate") == KeyBinding::Unbound &&
            code("hotkey.go.alternate.gamepad") == KeyBinding::Unbound, "named keyboard, mouse and controller defaults");
        const auto* slot = plainMod.schema.FindSetting("hotkey.go.gamepad");
        expect(slot && slot->label == "Go" && std::get<KeyDefinition>(slot->definition).contextLabel == "Travel" &&
            std::get<KeyDefinition>(slot->definition).contextualAction == "go", "slots carry the hotkey's label and context");
        for (const auto& [schema, part, description] : std::initializer_list<std::tuple<const char*, const char*, const char*>>{
            { R"({"groups":{},"hotkeys":{"go":{"label":"Go","menu":"M","context":"Travel"}}})", "menu", "a contextual hotkey cannot open a menu" },
            { R"({"groups":{},"hotkeys":{"go":{"label":"Go","gamepadDefault":"Z","context":"Travel"}}})", "gamepadDefault", "unknown controller button" },
            { R"({"groups":{},"hotkeys":{"go":{"label":"Go","gamepadDefault":"A"}}})", "context", "controller default without a context" },
            { R"({"groups":{},"hotkeys":{"go":{"label":"Go","default":"Mouse3","context":"Travel"}}})", "allowMouse", "mouse default without allowMouse" },
            { R"({"groups":{"g":[{"type":"key","key":"k","default":32}]},"hotkeys":{"go":{"label":"Go","key":"k","default":"Mouse3","context":"Travel"}}})",
                "supplies the default", "an adopted setting owns its default" },
            { R"({"groups":{"g":[{"type":"bool","key":"hotkey.go","default":true}]},"hotkeys":{"go":{"label":"Go","context":"Travel"}}})",
                "hotkey.go", "a setting that takes a generated slot's name" },
            { R"({"groups":{},"contextualHotkeys":{"go":"k"}})", "contextualHotkeys", "the retired contextualHotkeys map" } }) {
            std::istringstream input(schema);
            expect(!SettingsJson::ParseSchema(input, "bad", error) && error.find(part) != std::string::npos, description);
        }
        auto& context = ContextHotkeys::Get();
        auto& input = HotkeyInputState::Get();
        using Target = HotkeyInputState::Target;
        input.Initialize({{"example", {{"advance", Target::Callback}, {"inspect", Target::Callback}, {"freecam", Target::Callback}}}});
        int count{};
        const auto enable = [&](const char* id, bool on) {
            expect(context.SetEnabled("example", id, on) == SettingsError::None, "enable declared action");
        };
        API::SettingsApi api(settings, input);
        expect(api.SetContextHotkeyEnabled("example", "advance", true) == API::Status::Unavailable && !context.IsEnabled("example", "advance"),
            "without the input hook, enabling reports Unavailable instead of NotReady");
        expect(api.SetContextHotkeyEnabled(nullptr, "advance", true) == API::Status::InvalidArgument &&
            api.SetContextHotkeyEnabled("example", "bad id", true) == API::Status::InvalidArgument, "the C++ interface validates its arguments");
        context.EnableRouting();
        expect(api.SetContextHotkeyEnabled("example", "advance", true) == API::Status::Ok && context.IsEnabled("example", "advance") &&
            api.SetContextHotkeyEnabled("example", "advance", false) == API::Status::Ok && !context.IsEnabled("example", "advance"),
            "the C++ interface reaches the same contexts as Papyrus");
        const auto event = [&](std::uint32_t device, std::uint32_t instance, std::uint32_t key,
                               float value, float held, bool gameplay) {
            context.RefreshBindings(); // The dispatcher's per-frame refresh; input translation never reads settings.
            std::string name;
            if (!context.Resolve(device, instance, key, value, held, gameplay, name)) return false;
            const NativeHotkeys::Action action{name, "example", name.substr(name.find('/') + 1), {}, nullptr, true};
            input.ProcessButton(key, action, value, held, device, instance);
            return true;
        };
        const auto button = [&](float value, float held = 0, bool gameplay = true) {
            return event(0, 0, 32, value, held, gameplay);
        };
        enable("AdVaNcE", true);
        expect(!button(1), "no listener leaves input available");
        const auto listener = [](const char*, const char*, void* data) noexcept { ++*static_cast<int*>(data); };
        expect(input.Register("example", "advance", listener, &count) == SettingsError::None, "advance callback registered");
        enable("inspect", true);
        static unsigned gameplayChecks{};
        const auto deny = +[] { ++gameplayChecks; return false; };
        std::string resolved;
        expect(!context.Resolve(0, 0, 32, 1, 0, true, resolved, deny) &&
            !context.Resolve(0, 0, 75, 1, 0, true, resolved, deny) && !gameplayChecks,
            "ambiguous and unbound presses skip the engine gameplay check");
        expect(!button(1) && !button(0) && count == 0, "an enabled binding without a listener still conflicts");
        enable("inspect", false);
        expect(!context.Resolve(0, 0, 32, 1, 0, true, resolved, deny) && gameplayChecks == 1,
            "a uniquely bound fresh press still respects the gameplay gate");
        expect(input.Register("example", "inspect", listener, &count) == SettingsError::None, "inspect callback registered");
        enable("advance", false);
        expect(!button(1), "inactive passes down");
        enable("advance", true);
        expect(!button(1, 1) && !button(0, 2), "activation while held does not steal press");
        expect(!button(1, 0, false), "menu owns fresh press");
        const auto block = input.AcquireBlock();
        expect(!button(1) && input.ReleaseBlock(block), "capture block owns fresh press");
        expect(button(1) && button(1, 1) && count == 1, "one callback per held press");
        enable("advance", false);
        expect(button(0, 2) && !button(1), "claimed release survives deactivation");
        enable("advance", true);
        enable("inspect", true);
        expect(!button(1) && !button(0) && count == 1, "simultaneous owners pass through");
        enable("inspect", false);
        expect(button(1), "claim press before menu opens");
        expect(button(1, 1, false) && button(0, 2, false) && count == 2, "menu transition retains the claimed repeat and release");
        expect(!button(1, 0, false) && !button(0, 1, false), "menu owns the next gesture");
        expect(button(1), "claim press before focus loss");
        enable("advance", false);
        expect(!button(1), "fresh down recovers if focus loss discarded the previous release");
        enable("advance", true);

        KeyCapture capture;
        using Device = KeyCapture::Device;
        capture.BeginCapture(false, true);
        capture.Handle(Device::Keyboard, 65, true, false);
        expect(capture.GetSnapshot().state == KeyCapture::State::WaitingForKey, "controller ignores keyboard binding");
        capture.Handle(Device::Gamepad, 0x8000, true, false);
        capture.Handle(Device::Gamepad, 0x8000, false, false);
        expect(capture.GetSnapshot().selectedKeyCode == 0x8000 && capture.GetSnapshot().selectedKeyReleased, "controller capture preserves a full mask");
        expect(settings.SetValue("example", "play.gamepad", KeyBinding{0x8000}) == SettingsError::None &&
            settings.SetValue("example", "play", KeyBinding{75}) == SettingsError::None, "both device values save");
        expect(!button(1) && event(2, 3, 0x8000, 1, 0, true) &&
            !event(2, 4, 0x8000, 0, 1, true), "independent device assignment and release");
        int cameraCount{};
        expect(input.Register("example", "freecam", listener, &cameraCount) == SettingsError::None, "camera registered");
        const auto middle = [&](float value, float held = 0) { return event(1, 0, 2, value, held, true); };
        const auto r3 = [&] { return event(2, 0, 128, 1, 0, true); };
        expect(!middle(1) && !r3(), "inactive default mouse and controller presses pass through");
        enable("freecam", true);
        std::string claimed;
        expect(context.Resolve(1, 0, 2, 1, 0, true, claimed) && claimed.ends_with("freecam") &&
            context.Resolve(1, 0, 2, 0, 1, true, claimed), "a newly enabled context is bound before the next refresh");
        expect(!event(0, 0, 4, 1, 0, true) && !event(1, 0, 0x800, 1, 0, true), "device and wheel cannot alias mouse button");
        expect(middle(1) && middle(1, 1) && middle(0, 2) && r3() && cameraCount == 2, "middle mouse and R3 each dispatch once");
        expect(settings.SetValue("example", "camera", KeyBinding{5}) == SettingsError::None &&
            settings.SetValue("example", "camera.gamepad", KeyBinding{KeyBinding::Unbound}) == SettingsError::None,
            "reassign mouse and clear controller independently");
        expect(!middle(1) && !r3() && event(1, 0, 3, 1, 0, true) && cameraCount == 3, "only reassigned X1 fires");
        expect(settings.SetValue("example", "camera", KeyBinding{KeyBinding::Unbound}) == SettingsError::None &&
            !event(1, 0, 3, 1, 0, true), "clearing mouse returns button to gameplay");
        expect(settings.Reset("example", "camera") == SettingsError::None &&
            settings.Reset("example", "camera.gamepad") == SettingsError::None &&
            middle(1) && r3() && cameraCount == 5, "reset restores both schema defaults");
        expect(context.SetEnabled("example", "oldCamera", true) == SettingsError::UnknownHotkey,
            "an adopted alternate setting is storage for the hotkey, not an action");
        expect(event(1, 0, 4, 1, 0, true) && event(1, 0, 4, 0, 1, true) &&
            event(2, 0, 512, 1, 0, true) && event(2, 0, 512, 0, 1, true) && cameraCount == 7,
            "legacy mouse and controller alternates use the primary callback");
        expect(settings.SetValue("example", "play.alternate", KeyBinding{75}) == SettingsError::None &&
            event(0, 0, 75, 1, 0, true) && event(0, 0, 75, 0, 1, true),
            "assigning the same key to both slots has a single owner");
        expect(settings.SetValue("example", "play.alternate", KeyBinding{32}) == SettingsError::None &&
            settings.SetValue("example", "play.alternate.gamepad", KeyBinding{512}) == SettingsError::None &&
            !event(2, 0, 512, 1, 0, true), "conflicting enabled alternates pass through");
        enable("inspect", true);
        expect(!button(1), "an alternate conflicts with another active primary");
        enable("inspect", false);
        expect(button(1), "alternate resumes when the second owner leaves");
        expect(settings.Reset("example", "play.alternate") == SettingsError::None &&
            button(0, 1) && !button(1), "resetting an alternate keeps its claimed release and unbinds later presses");
        expect(settings.Reset("example", "oldCamera") == SettingsError::None &&
            event(0, 0, 187, 1, 0, true) && !event(1, 0, 4, 1, 0, true),
            "saved alternate overrides its authored default until the player resets it");
        context.ResetWorld();
        expect(!middle(1) && !r3(), "world reset revokes camera on both devices");
        expect(event(2, 3, 0x8000, 0, 1, true) && !event(2, 3, 0x8000, 1, 0, true), "world reset revokes permission");
        expect(context.HasInput(), "unreleased claims keep routing their releases after a world reset");
        context.ResetHeld();
        expect(!context.HasInput(), "with nothing enabled or held, the input hook skips Resolve");
        std::filesystem::create_directories(root / "translations" / "en");
        std::ofstream(root / "translations" / "en" / "example.json") <<
            R"({"hotkeys":{"freecam":{"label":"Kamera","context":"Szene"}},"settings":{"camera":{"label":"Ignored"}}})";
        settings.Localize(root / "translations", "en");
        const auto localized = settings.FindMod("example");
        const auto* translated = localized ? localized->schema->FindSetting("camera.gamepad") : nullptr;
        const auto* adopted = localized ? localized->schema->FindSetting("camera") : nullptr;
        expect(translated && adopted && translated->label == "Kamera" && adopted->label == "Kamera" &&
            std::get<KeyDefinition>(translated->definition).contextLabel == "Szene" &&
            Localization::Get()->Errors().empty(), "hotkey translations reach every slot and win over setting labels");

        std::istringstream runtimeSchema(R"({"hotkeys":{"go":{"label":"Go","context":"Travel","key":"start"}},
            "groups":{"main":[{"type":"key","key":"start","default":71}]}})");
        ModSettings runtime;
        runtime.schema = SettingsJson::ParseSchema(runtimeSchema, "runtime", error).value();
        runtime.values = runtime.schema.DefaultValues();
        std::uint64_t token{};
        expect(settings.RegisterProvider(runtime, [](const auto&) { return true; }, token) == SettingsError::None &&
            context.SetEnabled("runtime", "go", true) == SettingsError::None && context.IsEnabled("runtime", "go") &&
            settings.UnregisterProvider(token) == SettingsError::None, "a runtime provider leaves with its context active");
        expect(context.SetEnabled("runtime", "GO", false) == SettingsError::None && !context.IsEnabled("runtime", "go") &&
            context.SetEnabled("runtime", "go", false) == SettingsError::UnknownHotkey &&
            context.SetEnabled("runtime", "go", true) == SettingsError::UnknownHotkey,
            "an owner can still end a context after its schema is gone");
        SettingsService reloaded;
        reloaded.Load(root / "schemas", root / "values");
        expect(reloaded.Inspect("example", [](const ModSettings* mod) {
            return mod && std::get<KeyBinding>(*mod->GetValue("play")).keyCode == 75 &&
                std::get<KeyBinding>(*mod->GetValue("play.gamepad")).keyCode == 0x8000 &&
                std::get<KeyBinding>(*mod->GetValue("play.alternate.gamepad")).keyCode == 512;
        }), "both device bindings survive a fresh load");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
