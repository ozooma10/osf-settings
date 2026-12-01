#include "ContextHotkeys.h"
#include "HotkeyInput.h"
#include "Harness/TestHarness.h"
#include "NativeBindingEditor.h"
#include "RE/C/ControlMap.h"
#include "RE/U/UI.h"
#include "REL/THook.h"

namespace OSFSettings::HotkeyInput
{
    namespace
    {
        using Translator = REL::THook<void(RE::ControlMap*, RE::InputEvent*)>;
        std::optional<Translator> translator;

        void Translate(RE::ControlMap* map, RE::InputEvent* event)
        {
            (*translator)(map, event);
            auto& contexts = ContextHotkeys::Get();
            if (!event || event->eventType != RE::InputEvent::EventType::kButton ||
                (event->deviceType != RE::InputEvent::DeviceType::kKeyboard && event->deviceType != RE::InputEvent::DeviceType::kMouse &&
                 event->deviceType != RE::InputEvent::DeviceType::kGamepad) ||
                !contexts.HasInput()) return;

            auto* button = static_cast<RE::ButtonEvent*>(event);
            // Resolve only consults gameplay for a fresh press; held and release events skip the menu checks.
            const auto* ui = RE::UI::GetSingleton();
            const bool gameplay = button->value > 0 && button->heldDownSecs == 0 && ui && ui->pauseRequestCount == 0 &&
                !NativeBindingEditor::IsActive() && !BlockingMenuOpen(*ui);
            const auto name = contexts.Resolve(static_cast<std::uint32_t>(event->deviceType), event->deviceID,
                button->idCode, button->value, button->heldDownSecs, gameplay);
            if (name.empty()) return;

            // Name only this queued event. MenuControls later delivers its callback outside the translation lock.
            button->strUserEvent = name.c_str();
            button->disabled = false;
        }

#ifdef OSFSETTINGS_TEST_HARNESS
        void TranslateTestInput(RE::ControlMap* map, RE::InputEvent* event)
        {
            TestHarness::ApplySimulatedGamepad(event);
            Translate(map, event);
            TestHarness::ObserveGamepadMapping(event);
        }
#endif
    }

    bool InstallContextTranslation()
    {
        // On 1.16.244, the dispatcher calls ControlMap after linking the event and before publishing the queue.
        constexpr REL::ID append{124084};
        constexpr REL::ID resolve{124140};
        constexpr std::ptrdiff_t offset = 0xA0;
        const auto site = append.address() + offset;
        if (*reinterpret_cast<const std::uint8_t*>(site) != 0xE8 || REL::ASM::CALL5::TARGET(site) != resolve.address()) return false;

#ifdef OSFSETTINGS_TEST_HARNESS
        translator.emplace("Contextual hotkey translation", append, offset, &TranslateTestInput);
#else
        translator.emplace("Contextual hotkey translation", append, offset, &Translate);
#endif
        if (!translator->Init() || !translator->Enable()) return false;
        ContextHotkeys::Get().EnableRouting();
        return true;
    }
}
