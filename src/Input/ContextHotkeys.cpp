#include "ContextHotkeys.h"
#include "KeyNames.h"
#include "Settings/SettingsService.h"

namespace OSFSettings
{
    ContextHotkeys& ContextHotkeys::Get() { static ContextHotkeys state; return state; }

    SettingsError ContextHotkeys::SetEnabled(std::string_view mod, std::string_view id, bool enabled)
    {
        auto& service = SettingsService::Get();
        if (!service.IsReady() || !m_routing.load()) return SettingsError::NotReady;
        const auto folded = FoldAscii(id);
        const auto binding = service.Inspect(mod, [&](const ModSettings* record) -> std::optional<Active> {
            if (!record || record->schema.hidden) return {};
            for (const auto& action : record->schema.hotkeys) {
                if (!action.bindingKey.empty() && FoldAscii(action.id) == folded) {
                    return Active{ { NativeHotkeys::EventName(mod, action.id), std::string(mod), action.id, {} },
                        {action.bindingKey, action.alternateKey}, {action.bindingKey + ".gamepad", action.alternateKey + ".gamepad"} };
                }
            }
            return {};
        });
        if (!binding) return SettingsError::UnknownHotkey;
        std::lock_guard lock(m_mutex);
        const bool changed = enabled ? m_active.try_emplace(binding->action.event, *binding).second :
            m_active.erase(binding->action.event) != 0;
        if (changed) ++m_revision;
        return SettingsError::None;
    }
    bool ContextHotkeys::IsEnabled(std::string_view mod, std::string_view id)
    {
        std::lock_guard lock(m_mutex);
        return m_active.contains(NativeHotkeys::EventName(mod, id));
    }
    std::string ContextHotkeys::Resolve(std::uint32_t device, std::uint32_t instance, std::uint32_t key,
        float value, float held, bool gameplay)
    {
        if (device > 2 || (device == 0 && IsMouseKey(key))) return {};
        const auto bindingCode = device == 1 ? MouseVirtualKey(key) : key;
        if (!bindingCode || bindingCode == KeyBinding::Unbound) return {};
        const std::array identity{ device, instance, key };
        std::lock_guard lock(m_mutex);
        if (const auto previous = m_held.find(identity); previous != m_held.end()) {
            if (value <= 0 || held != 0) {
                auto name = previous->second;
                if (value <= 0) m_held.erase(previous);
                return name;
            }
            // Focus loss can discard a release. A new native down starts a new gesture.
            m_held.erase(previous);
        }
        auto& input = HotkeyInputState::Get();
        if (m_active.empty() || !gameplay || value <= 0 || held != 0 || input.Blocked()) return {};

        const Active* match = nullptr;
        for (const auto& [_, entry] : m_active) {
            const bool bound = SettingsService::Get().Inspect(entry.action.mod, [&](const ModSettings* record) {
                if (!record || record->schema.hidden) return false;
                return std::ranges::any_of(device == 2 ? entry.gamepad : entry.keyboard, [&](const auto& slot) {
                    const auto current = record->GetValue(slot);
                    const auto* binding = current ? std::get_if<KeyBinding>(&*current) : nullptr;
                    return binding && binding->keyCode == bindingCode;
                });
            });
            if (!bound) continue;
            if (match) return {};
            match = &entry;
        }
        if (!match || !input.HasListener(match->action.event)) return {};
        return m_held.emplace(identity, match->action.event).first->second;
    }

    bool ContextHotkeys::HasInput() const
    {
        std::lock_guard lock(m_mutex);
        return !m_active.empty() || !m_held.empty();
    }

    void ContextHotkeys::ResetHeld() { std::lock_guard lock(m_mutex); m_held.clear(); }
    void ContextHotkeys::ResetWorld()
    {
        std::lock_guard lock(m_mutex);
        if (!m_active.empty()) {
            m_active.clear();
            ++m_revision;
        }
    }
}
