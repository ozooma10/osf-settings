#include "NativeBindingEditor.h"
#include "HotkeyInputState.h"
#include "Settings/SettingValue.h"
#include "RE/C/ControlMap.h"
#include "RE/S/SettingsDataModel.h"
#include "REL/FHookStore.h"
#include "REL/THook.h"
#include "REX/W32/USER32.h"
#include <optional>

namespace OSFSettings
{
    namespace
    {
        constexpr std::ptrdiff_t kValidateCandidateCall = 0x185;
        constexpr std::uint8_t kAllowed = 0;
        constexpr std::uint8_t kConfirmConflict = 2;
        using Context = RE::ControlMap::InputContextID;
        using Slot = RE::ControlMap::BindingSlot;
        using Device = RE::InputEvent::DeviceType;
        using ValidateHook = REL::THook<std::uint8_t(RE::ControlMap*, const RE::BSFixedString*, std::uint8_t, const std::uint32_t*, Slot, Context)>;
        std::optional<ValidateHook>& ValidateHookSlot()
        {
            (void)REL::FHookStore::GetSingleton();
            static std::optional<ValidateHook> hook;
            return hook;
        }

        std::uint8_t ValidateCandidate(RE::ControlMap* map, const RE::BSFixedString* action, std::uint8_t device, const std::uint32_t* keys, Slot slot, Context context)
        {
            const auto result = (*ValidateHookSlot())(map, action, device, keys, slot, context);
            // OSF capture confirms occupied-key swaps on the candidate's device;
            // native rejection and commit rules remain intact.
            if (result != kAllowed || !NativeBindingEditor::IsActive() || context != Context::kMainGameplay || device > static_cast<std::uint8_t>(Device::kGamepad) || keys[0] == KeyBinding::Unbound) {
                return result;
            }
            for (const auto& mapping : map->GetMappings(context, static_cast<Device>(device))) {
                if (mapping.keyCode == keys[0] && mapping.modifierKeyCode == keys[1] && mapping.visibleInControls && mapping.eventID != *action) {
                    return kConfirmConflict;
                }
            }
            return result;
        }
    }

    bool NativeBindingEditor::Install()
    {
        auto& hook = ValidateHookSlot();
        if (hook) {
            return hook->GetEnabled();
        }
        hook.emplace("NativeBindings::Validate", RE::ID::SettingsDataModel::EvaluateRemapCandidate, kValidateCandidateCall, &ValidateCandidate);
        if (!hook->Init() || !hook->Enable()) {
            hook.reset();
            return false;
        }
        return true;
    }

    bool NativeBindingEditor::Begin()
    {
        std::lock_guard lock(m_mutex);
        const auto& hook = ValidateHookSlot();
        if (m_input || !hook || !hook->GetEnabled()) return false;
        m_input = RE::SettingsDataModel::GetSingleton();
        if (!m_input) return false;
        m_hotkeyBlock = HotkeyInputState::Get().AcquireBlock();
        ++s_activeEditors;
        return true;
    }

    NativeBindingEditor::InputResult NativeBindingEditor::ProcessInput(const RE::InputEvent* event)
    {
        if (!IsActive() || !event) return InputResult::Unhandled;
        std::unique_lock lock(m_mutex);
        if (!m_input || event->status == RE::InputEvent::Status::kStop) return InputResult::Unhandled;
        if (event->eventType == RE::InputEvent::EventType::kButton && event->deviceType == RE::InputEvent::DeviceType::kKeyboard) {
            const auto* button = static_cast<const RE::ButtonEvent*>(event);
            if (button->idCode == REX::W32::VK_ESCAPE) {
                lock.unlock();
                End(true);
                const_cast<RE::InputEvent*>(event)->status = RE::InputEvent::Status::kStop;
                return InputResult::Cancelled;
            }
        }
        // PauseMenu may already have delivered this event to the same native receiver.
        if (m_input->currInputTimeCount != -1 && event->timeCode < static_cast<std::uint32_t>(m_input->currInputTimeCount)) {
            return InputResult::Unhandled;
        }
        if (!m_input->ShouldHandleEvent(event)) {
            return InputResult::Unhandled;
        }
        m_input->DispatchEvent(event);
        const_cast<RE::InputEvent*>(event)->status = RE::InputEvent::Status::kStop;
        return InputResult::Handled;
    }

    void NativeBindingEditor::End(bool cancel)
    {
        std::lock_guard lock(m_mutex);
        if (!m_input) return;
        if (cancel) {
            RE::SettingsDataModel::CancelRemap();
        }
        m_input = nullptr;
        --s_activeEditors;
        HotkeyInputState::Get().ReleaseBlock(m_hotkeyBlock);
        m_hotkeyBlock = 0;
    }
}
