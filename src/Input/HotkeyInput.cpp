#include "HotkeyInput.h"
#include "HotkeyInputState.h"
#include "NativeHotkeys.h"
#include "KeyActions.h"
#include "ContextHotkeys.h"
#include "KeyNames.h"
#include "RE/U/UI.h"
#include "NativeBindingEditor.h"
#include "Harness/TestHarness.h"
#include "BSInputEventUserStandalone.h"
#include "RE/M/MenuControls.h"
#include "RE/U/UIMessageQueue.h"
#include "REL/FHookStore.h"
#include "REL/THook.h"

#include <Windows.h>
#undef ERROR
#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace OSFSettings::HotkeyInput
{
    bool GameplayInputAllowed()
    {
        const auto* ui = RE::UI::GetSingleton();
        if (!ui || ui->pauseRequestCount || NativeBindingEditor::IsActive()) return false;
        // Interned menu names outlive the engine's string pool at shutdown.
        static const auto* menus = new std::array<RE::BSFixedString, 5>{ RE::BSFixedString("MainMenu"),
            RE::BSFixedString("LoadingMenu"), RE::BSFixedString("Console"), RE::BSFixedString("PauseMenu"),
            RE::BSFixedString("OSFSettingsMenu") };
        return std::ranges::none_of(*menus, [&](const RE::BSFixedString& menu) { return ui->IsMenuOpen(menu); });
    }

    bool DialogueMenuOpen()
    {
        const auto* ui = RE::UI::GetSingleton();
        if (!ui) return false;
        // Interned menu names outlive the engine's string pool at shutdown.
        static const auto* menus = new std::array<RE::BSFixedString, 2>{
            RE::BSFixedString("DialogueMenu"), RE::BSFixedString("ShipDialogueMenu") };
        return std::ranges::any_of(*menus, [&](const RE::BSFixedString& menu) { return ui->IsMenuOpen(menu); });
    }

    namespace
    {
        constexpr std::ptrdiff_t kInitializeCall = 0x303;
        using InitializeHook = REL::THook<void(RE::MenuControls*)>;
        std::optional<InitializeHook>& InitializeHookSlot()
        {
            (void)REL::FHookStore::GetSingleton();
            static std::optional<InitializeHook> hook;
            return hook;
        }

        class HotkeyHandler final : public BSInputEventUserStandalone
        {
        public:
            bool ShouldHandleEvent(const RE::InputEvent* event) override
            {
                if (event && event->eventType == RE::InputEvent::EventType::kDeviceConnect) {
                    ContextHotkeys::Get().ResetHeld();
                    HotkeyInputState::Get().ResetHeldButtons();
                    return false;
                }
                if (NativeBindingEditor::IsActive() || !event || event->eventType != RE::InputEvent::EventType::kButton ||
                    (event->deviceType != RE::InputEvent::DeviceType::kKeyboard && event->deviceType != RE::InputEvent::DeviceType::kMouse && event->deviceType != RE::InputEvent::DeviceType::kGamepad)) {
                    return false;
                }
                return !static_cast<const RE::ButtonEvent*>(event)->disabled;
            }

            void OnButtonEvent(const RE::ButtonEvent* button) override
            {
                if (button->status == RE::InputEvent::Status::kStop) return;
                TestHarness::ObserveInput(button, true);
                const auto* action = NativeHotkeys::FindAction(button->QUserEvent().c_str());
                if ((!action || !action->contextual) && button->deviceType != RE::InputEvent::DeviceType::kGamepad &&
                    button->value > 0 && button->heldDownSecs == 0) {
                    KeyActions::Get().Process(button->deviceType == RE::InputEvent::DeviceType::kMouse ?
                        MouseVirtualKey(static_cast<std::uint32_t>(button->idCode)) : static_cast<std::uint32_t>(button->idCode), GameplayInputAllowed);
                }
                if (!action || (button->deviceType == RE::InputEvent::DeviceType::kMouse && !action->contextual)) return;
                // The Pause mask can remain enabled in dialogue. Enforce the callback's own policy at delivery.
                if (!action->menu && !action->contextual && button->value > 0 && button->heldDownSecs == 0 &&
                    (!GameplayInputAllowed() || (!action->allowInDialogue && DialogueMenuOpen()))) return;
                const auto key = static_cast<std::uint32_t>(button->idCode);
                if (!HotkeyInputState::Get().ProcessButton(key, *action, button->value, button->heldDownSecs, static_cast<std::uint32_t>(button->deviceType), button->deviceID)) return;
                if (action->menu) {
                    auto* queue = RE::UIMessageQueue::GetSingleton();
                    if (!queue) return;
                    queue->AddMessage(RE::BSFixedString(*action->menu), RE::UI_MESSAGE_TYPE::kShow);
                }
                //Stop further processing of this button event
                const_cast<RE::ButtonEvent*>(button)->status = RE::InputEvent::Status::kStop;
            }
        };

        // Intentionally retained to avoid engine calls during DLL teardown.
        auto& g_handler = *new std::optional<HotkeyHandler>{};

        void Attach(RE::MenuControls* controls)
        {
            if (g_handler) {
                REX::ERROR("Hotkeys: duplicate MenuControls initialization; handler not added again");
                return;
            }
            auto& handler = g_handler.emplace();
            const auto before = controls->GetHandlerCount();
            if (!controls->RegisterHandler(&handler)) {
                g_handler.reset();
                REX::ERROR("Hotkeys: could not register native handler; input disabled");
                return;
            }
            TestHarness::SetInputAttached(true);
            REX::INFO("Hotkeys: MenuControls handler registered ({} -> {}, thread={})",
                before, controls->GetHandlerCount(), ::GetCurrentThreadId());
        }

        void InitializeHandlers(RE::MenuControls* controls)
        {
            (*InitializeHookSlot())(controls);
            Attach(controls);
        }
    }

    bool Install()
    {
        if (RE::MenuControls::GetSingleton()) {
            REX::ERROR("Hotkeys: MenuControls already exists; safe startup registration was missed");
            return false;
        }

        auto& hook = InitializeHookSlot();
        hook.emplace("Hotkeys::Initialize", RE::ID::Main::InitializeInputSingletons, kInitializeCall, &InitializeHandlers);
        if (!hook->Init() || !hook->Enable()) {
            hook.reset();
            return false;
        }
      
        REX::INFO("Hotkeys: native handler lifecycle hooks installed");
        return true;
    }
}
