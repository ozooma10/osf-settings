#include "Input/HotkeyInputState.h"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
    using namespace OSFSettings;
    using Target = HotkeyInputState::Target;
    constexpr std::uint32_t key = 0x75;
    const NativeHotkeys::Action action{ "sample/toggleFeature", "sample", "toggleFeature", std::nullopt };
    const NativeHotkeys::Action second{ "sample/second", "sample", "second", std::nullopt };
    const NativeHotkeys::Action menu{ "sample/openMenu", "sample", "openMenu", "SampleMenu" };
    const NativeHotkeys::Action otherMenu{ "sample/otherMenu", "sample", "otherMenu", "OtherMenu" };

    struct Receiver
    {
        std::vector<std::string> events;
        std::function<void()> onCall;

        static void Fired(const char* mod, const char* id, void* context) noexcept
        {
            auto& self = *static_cast<Receiver*>(context);
            self.events.push_back(std::string(mod) + "/" + id);
            if (self.onCall) self.onCall();
        }
    };
}

int main()
{
    unsigned checks{};
    const auto check = [&](bool passed, const char* message) {
        if (!passed) throw std::runtime_error(message);
        ++checks;
    };
    try {
        {
            HotkeyInputState controller;
            Receiver receiver;
            controller.Initialize({ { "sample", {{ "toggleFeature", Target::Callback }, { "openMenu", Target::Menu }} } });
            check(controller.Register("sample", "toggleFeature", Receiver::Fired, &receiver) == SettingsError::None, "register controller fixture");
            for (const auto button : { 1u, 2u, 4u, 8u, 9u, 10u, 0x10u, 0x20u, 0x40u, 0x80u, 0x100u, 0x200u, 0x1000u, 0x2000u, 0x4000u, 0x8000u }) {
                check(controller.ProcessButton(button, action, 1, 0, 2) &&
                    !controller.ProcessButton(button, action, 1, 1, 2) && !controller.ProcessButton(button, action, 0, 1, 2),
                    "native controller buttons including triggers activate only on fresh press");
            }
            check(receiver.events.size() == 16, "each controller button delivers once");
            for (const auto invalid : { 0u, 255u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x1001u })
                check(!controller.ProcessButton(invalid, action, 1, 0, 2), "sentinels and non-button masks are rejected");
            controller.ProcessButton(8, menu, 1, 0, 0, 0);
            controller.ProcessButton(8, menu, 1, 0, 2, 0);
            controller.ProcessButton(8, menu, 1, 0, 2, 1);
            check(!controller.ProcessButton(8, menu, 0, 1, 2, 2), "another controller cannot release a held button");
            check(controller.ProcessButton(8, menu, 0, 1, 0, 0) && controller.ProcessButton(8, menu, 0, 1, 2, 1) &&
                controller.ProcessButton(8, menu, 0, 1, 2, 0), "equal device-local codes and separate controller instances release independently");
            controller.ProcessButton(0x8000, menu, 1, 0, 2);
            controller.ResetHeldButtons();
            check(!controller.ProcessButton(0x8000, menu, 0, 1, 2), "disconnect discards pending menu activation");
            controller.ProcessButton(9, menu, 1, 0, 2);
            const auto block = controller.AcquireBlock();
            check(!controller.ProcessButton(10, action, 1, 0, 2), "capture blocks controller callbacks");
            controller.ReleaseBlock(block);
            check(!controller.ProcessButton(9, menu, 0, 1, 2), "capture clears held controller menu actions");
        }
        HotkeyInputState input;
        Receiver one, two, another;
        const auto registerCallback = [&](const char* mod, const char* id, Receiver& receiver) {
            return input.Register(mod, id, Receiver::Fired, &receiver);
        };
        const auto press = [&] { return input.ProcessButton(key, action, 1, 0); };
        const auto repeat = [&] { return input.ProcessButton(key, action, 1, 1); };
        const auto release = [&] { return input.ProcessButton(key, action, 0, 1); };
        check(registerCallback("sample", "toggleFeature", one) == SettingsError::NotReady,
            "registration waits for native initialization");
        input.Initialize({});
        check(registerCallback("sample", "toggleFeature", one) == SettingsError::UnknownMod,
            "an initialized empty registry is ready but has no declared actions");
        input.Initialize({
            { "sample", {{ "toggleFeature", Target::Callback }, { "second", Target::Callback },
                { "openMenu", Target::Menu }, { "invalid", Target::Invalid }} },
            { "empty", {} }
        });
        check(registerCallback("missing", "toggleFeature", one) == SettingsError::UnknownMod &&
            registerCallback("empty", "toggleFeature", one) == SettingsError::UnknownHotkey &&
            registerCallback("sample", "ToggleFeature", one) == SettingsError::UnknownHotkey &&
            registerCallback("sample", "openMenu", one) == SettingsError::TypeMismatch &&
            registerCallback("sample", "invalid", one) == SettingsError::InvalidValue,
            "registration distinguishes missing mods, exact IDs, menu targets and invalid defaults");
        check(input.Register("sample", "toggleFeature", nullptr, nullptr) == SettingsError::InvalidArgument,
            "missing callbacks cannot be registered");
        check(!press() && !repeat() && !release(),
            "actions without callbacks do not consume input");

        std::string mod = "sample", id = "toggleFeature";
        check(input.Register(mod, id, Receiver::Fired, &one) == SettingsError::None, "register a callback");
        mod.clear(); id.clear();
        check(one.events.empty(), "registration owns its IDs and produces no initial notification");
        SettingsError registered{};
        one.onCall = [&] { registered = registerCallback("sample", "toggleFeature", two); };
        check(press() && one.events.size() == 1, "a press invokes callbacks inline");
        check(registered == SettingsError::None, "callback can register another listener outside the lock");
        one.onCall = {};

        check(one.events == std::vector<std::string>{action.event} && two.events.empty(),
            "a press snapshots listeners, excluding registrations made during delivery");

        std::vector<int> order;
        one.onCall = [&] { order.push_back(1); };
        two.onCall = [&] { order.push_back(2); };
        check(press() && !repeat() && !release() && press(),
            "each fresh down invokes all callbacks, ignoring repeats and releases");

        check(order == std::vector<int>{1, 2, 1, 2}, "each press invokes its callbacks in registration order");
        one.onCall = {}; two.onCall = {};
        check(!input.ProcessButton(0, action, 1, 0) && !input.ProcessButton(255, action, 1, 0) &&
            !input.ProcessButton(0xFFFFFFFFu, action, 1, 0) &&
            !input.ProcessButton(key, action, 0, -1) &&
            !input.ProcessButton(key, action, std::numeric_limits<float>::quiet_NaN(), 0),
            "invalid keys and non-press callback values never activate");
        check(registerCallback("sample", "second", another) == SettingsError::None &&
            input.ProcessButton(key + 1, second, 1, 0), "register a different action");

        check(another.events == std::vector<std::string>{"sample/second"} && one.events.size() == 3,
            "hotkey identity isolates delivery");
        check(!input.ProcessButton(key + 2, menu, 0, 1) && !input.ProcessButton(key + 2, menu, 1, 1),
            "unpaired menu release and repeat cannot activate");
        check(!input.ProcessButton(key + 2, menu, 1, 0) &&
            !input.ProcessButton(key + 2, menu, 1, 1) &&
            input.ProcessButton(key + 2, menu, 0, 1), "menu hotkeys still activate on paired release");
        input.ProcessButton(key + 2, menu, 1, 0);
        check(!input.ProcessButton(key + 2, otherMenu, 0, 1) && !input.ProcessButton(key + 2, menu, 0, 1),
            "a changed action on the same key cannot inherit the previous press");
        input.ProcessButton(key + 2, menu, 1, 0);
        check(!input.ProcessButton(key + 3, menu, 0, 1) && input.ProcessButton(key + 2, menu, 0, 1),
            "a different physical key cannot borrow the held action");
        input.ProcessButton(key + 2, menu, 1, 0);
        check(!input.ProcessButton(key + 2, menu, 0, -1) && !input.ProcessButton(key + 2, menu, 0, 1),
            "cancelled menu release discards the pending press");

        press();
        input.ProcessButton(key + 2, menu, 1, 0);
        const auto block = input.AcquireBlock();
        const auto nested = input.AcquireBlock();
        check(block && nested != block && !press(),
            "blocks reject new presses");

        check(one.events.size() == 4 && two.events.size() == 3, "blocked presses deliver no additional callbacks");
        input.ReleaseBlock(block);
        check(!press(), "releasing one owner does not lift another owner's block");
        input.ReleaseBlock(nested);
        check(!repeat() && !release(), "held input during a block is not replayed");
        check(!input.ProcessButton(key + 2, menu, 0, 1), "blocks still cancel held menu presses");
        check(press(), "fresh presses resume after all owners release");

        one.onCall = [&] { const auto duringCallback = input.AcquireBlock(); input.ReleaseBlock(duringCallback); };
        press();

        check(one.events.size() == 6 && two.events.size() == 5,
            "callbacks run outside the input lock and temporary blocking does not skip listeners");
        one.onCall = {};

        order.clear();
        HotkeyInputState::Subscription observer{};
        check(input.Subscribe("sample", "toggleFeature", [&] { order.push_back(0); }, observer) == SettingsError::None,
            "register a script observer alongside native listeners");
        one.onCall = [&] { order.push_back(1); };
        two.onCall = [&] { order.push_back(2); };
        check(press() && order == std::vector<int>{0, 1, 2}, "observers precede native listeners in the same call");
        std::cout << checks << '/' << checks << " hotkey callback checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
