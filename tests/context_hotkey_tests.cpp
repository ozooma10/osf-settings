#include "Input/ContextHotkeys.h"
#include "Input/KeyCapture.h"
#include "Settings/SettingsJson.h"
#include "Settings/SettingsService.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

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
        std::ofstream(root / "schemas" / "example.json") << R"({
            "schemaVersion":1, "contextualHotkeys":{"advance":"play","inspect":"look",
                "oldCameraAlt":{"key":"oldCamera","alternateOf":"freecam","gamepadDefault":4096},
                "freecam":{"key":"camera","context":"Scene camera","gamepadDefault":128}},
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
        std::istringstream clash(R"({"contextualHotkeys":{"inspect":"look"},
            "groups":{"main":[{"type":"key","key":"look","default":32},{"type":"bool","key":"look.alternate","default":true}]}})");
        std::string error;
        expect(!SettingsJson::ParseSchema(clash, "clash", error) && error.find("look.alternate") != std::string::npos,
            "a setting that takes a generated alternate slot's name fails the schema");
        auto& context = ContextHotkeys::Get();
        auto& input = HotkeyInputState::Get();
        using Target = HotkeyInputState::Target;
        input.Initialize({{"example", {{"advance", Target::Callback}, {"inspect", Target::Callback}, {"freecam", Target::Callback}}}});
        int count{};
        const auto enable = [&](const char* id, bool on) {
            expect(context.SetEnabled("example", id, on) == SettingsError::None, "enable declared action");
        };
        context.EnableRouting();
        const auto event = [&](std::uint32_t device, std::uint32_t instance, std::uint32_t key,
                               float value, float held, bool gameplay) {
            const auto name = context.Resolve(device, instance, key, value, held, gameplay);
            if (name.empty()) return false;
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
        expect(!button(1) && !button(0) && count == 0, "an enabled binding without a listener still conflicts");
        enable("inspect", false);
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
        expect(context.SetEnabled("example", "oldCameraAlt", true) == SettingsError::UnknownHotkey,
            "an authored alternate is storage for one callback");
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
        std::istringstream runtimeSchema(R"({"contextualHotkeys":{"go":"start"},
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
