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

        // A held button is renamed every frame. Intern each event name once so that is a reference-count copy,
        // not a string-pool lookup. Leaked like BlockingMenuOpen's names: they must outlive the pool at shutdown.
        const RE::BSFixedString& Interned(const std::string& name)
        {
            thread_local auto* names = new std::map<std::string, RE::BSFixedString, std::less<>>;
            auto found = names->find(name);
            if (found == names->end()) found = names->emplace(name, RE::BSFixedString(name.c_str())).first;
            return found->second;
        }

        void Translate(RE::ControlMap* map, RE::InputEvent* event)
        {
            (*translator)(map, event);
            auto& contexts = ContextHotkeys::Get();
            // HasInput is a lock-free check, so input costs nothing while no context is enabled or held.
            if (!event || event->eventType != RE::InputEvent::EventType::kButton ||
                (event->deviceType != RE::InputEvent::DeviceType::kKeyboard && event->deviceType != RE::InputEvent::DeviceType::kMouse &&
                 event->deviceType != RE::InputEvent::DeviceType::kGamepad) ||
                !contexts.HasInput()) return;

            auto* button = static_cast<RE::ButtonEvent*>(event);
            // Resolve only consults gameplay for a fresh press; held and release events skip the menu checks.
            const auto* ui = RE::UI::GetSingleton();
            const bool gameplay = button->value > 0 && button->heldDownSecs == 0 && ui && ui->pauseRequestCount == 0 &&
                !NativeBindingEditor::IsActive() && !BlockingMenuOpen(*ui);
            thread_local std::string name; // Reused, so held frames do not allocate.
            if (!contexts.Resolve(static_cast<std::uint32_t>(event->deviceType), event->deviceID,
                button->idCode, button->value, button->heldDownSecs, gameplay, name)) return;

            // Name only this queued event. MenuControls later delivers its callback outside the translation lock.
            button->strUserEvent = Interned(name);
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
