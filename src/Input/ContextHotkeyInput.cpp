#include "ContextHotkeys.h"
#include "HotkeyInput.h"
#include "HotkeyInputState.h"
#include "NativeHotkeys.h"
#include "Harness/TestHarness.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSInputEnableManager.h"
#include "RE/C/ControlMap.h"
#include "REL/FHookStore.h"
#include "REL/THook.h"
#include "REX/TScopeExit.h"

#include <cstdint>
#include <cstring>

namespace OSFSettings::HotkeyInput
{
    namespace
    {
        // ControlMap::ApplyEnablePolicy (ID 124142) writes reason 4 to IDEvent::disabled when
        // BSInputEnableManager's primary UserEvents group mask rejects the mapping (for example,
        // DialogueMenu disables Movement). Other non-zero reasons (3 = text input,
        // 5 = StopContextProcessing, 6/7 = debounce/chord) must remain suppressed.
        constexpr std::uint8_t kDisabledByUserEvents = 4;

        using Translator = REL::THook<void(RE::ControlMap*, RE::InputEvent*)>;
        std::optional<Translator>& TranslatorHookSlot()
        {
            (void)REL::FHookStore::GetSingleton();
            static std::optional<Translator> hook;
            return hook;
        }

        // A held button is renamed every frame. Intern each event name once so that is a reference-count copy,
        // not a string-pool lookup. Leaked like the menu names: they must outlive the pool at shutdown.
        const RE::BSFixedString& Interned(const std::string& name)
        {
            thread_local auto* names = new std::map<std::string, RE::BSFixedString, std::less<>>;
            auto found = names->find(name);
            if (found == names->end()) found = names->emplace(name, RE::BSFixedString(name.c_str())).first;
            return found->second;
        }

        std::uint8_t DisabledReason(const RE::ButtonEvent& button) noexcept
        {
            std::uint8_t reason{};
            std::memcpy(&reason, &button.disabled, sizeof(reason));
            return reason;
        }

        // Regular callbacks share Movement with vanilla controls. Check the actual blockers,
        // since reason 4 alone cannot distinguish a scene from another mod or a cutscene.
        bool OnlySceneBlocksMovement()
        {
            auto* manager = RE::BSInputEnableManager::GetSingleton();
            // Translation already holds the input queue lock. Never wait for a layer update here.
            if (!manager || !manager->m_layerLock.TryLock()) return false;
            const REX::TScopeExit unlock([manager] { manager->m_layerLock.Unlock(); });
            const auto count = manager->m_layerCount;
            if (!manager->m_layerEventFlags || !manager->m_layerNames ||
                count != manager->m_layerNameCount || count != manager->m_layerPoolCount) return false;

            constexpr auto movement = static_cast<std::uint32_t>(RE::USER_EVENT_FLAG::Movement);
            bool found = false;
            for (std::uint32_t i = 0; i < count; ++i) {
                if ((manager->m_layerEventFlags[i] & movement) == movement) continue;
                if (found || manager->m_layerNames[i] != "OSF player input lock") return false;
                found = true;
            }
            return found;
        }

        bool ShouldEnableCallbackButton(const RE::ButtonEvent& button)
        {
            if (button.deviceType != RE::InputEvent::DeviceType::kKeyboard &&
                button.deviceType != RE::InputEvent::DeviceType::kGamepad) {
                return false;
            }
            if (DisabledReason(button) != kDisabledByUserEvents) return false;
            const auto* action = NativeHotkeys::FindAction(button.strUserEvent);
            if (!action || action->contextual || action->menu) return false;
            const bool press = button.value > 0 && button.heldDownSecs == 0;
            if (!press && !action->allowInDialogue) return false;
            if (!action->IsVisible()) return false;
            auto& input = HotkeyInputState::Get();
            if (input.Blocked() || !input.HasListener(action->event)) return false;
            const bool scenePress = press && OnlySceneBlocksMovement();
            if (!scenePress && !action->allowInDialogue) return false;
            if (!GameplayInputAllowed()) return false;
            return DialogueMenuOpen() ? action->allowInDialogue : scenePress;
        }

        void Translate(RE::ControlMap* map, RE::InputEvent* event)
        {
            (*TranslatorHookSlot())(map, event);
            if (!event || event->eventType != RE::InputEvent::EventType::kButton ||
                (event->deviceType != RE::InputEvent::DeviceType::kKeyboard &&
                 event->deviceType != RE::InputEvent::DeviceType::kMouse &&
                 event->deviceType != RE::InputEvent::DeviceType::kGamepad)) {
                return;
            }

            auto* button = static_cast<RE::ButtonEvent*>(event);
            auto& contexts = ContextHotkeys::Get();
            // HasInput is a lock-free check, so input costs nothing while no context is enabled or held.
            if (contexts.HasInput()) {
                thread_local std::string name; // Reused, so held frames do not allocate.
                if (contexts.Resolve(static_cast<std::uint32_t>(event->deviceType), event->deviceID,
                    button->idCode, button->value, button->heldDownSecs, true, name, GameplayInputAllowed)) {
                    // Name only this queued event. MenuControls later delivers its callback outside the translation lock.
                    button->strUserEvent = Interned(name);
                    button->disabled = false;
                    return;
                }
            }

            if (ShouldEnableCallbackButton(*button)) {
                button->disabled = false;
            }
        }

#ifdef OSFSETTINGS_TEST_HARNESS
        void TranslateTestInput(RE::ControlMap* map, RE::InputEvent* event)
        {
            TestHarness::ApplySimulatedGamepad(event);
            Translate(map, event);
            TestHarness::ObserveInputMapping(event);
        }
#endif
    }

    bool InstallContextTranslation()
    {
        // The dispatcher calls ControlMap after linking the event and before publishing the queue.
        constexpr REL::ID append{124084};
        constexpr std::ptrdiff_t offset = 0xA0;

        auto& hook = TranslatorHookSlot();
#ifdef OSFSETTINGS_TEST_HARNESS
        hook.emplace("Hotkey translation", append, offset, &TranslateTestInput);
#else
        hook.emplace("Hotkey translation", append, offset, &Translate);
#endif
        if (!hook->Init() || !hook->Enable()) {
            hook.reset();
            return false;
        }
        ContextHotkeys::Get().EnableRouting();
        return true;
    }
}
