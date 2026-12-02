#include "ContextHotkeys.h"
#include "KeyNames.h"
#include "Settings/SettingsService.h"

namespace OSFSettings
{
    ContextHotkeys& ContextHotkeys::Get() { static ContextHotkeys state; return state; }

    SettingsError ContextHotkeys::SetEnabled(std::string_view mod, std::string_view id, bool enabled)
    {
        auto& service = SettingsService::Get();
        if (!service.IsReady()) return SettingsError::NotReady;
        // The translation hook installs at plugin load, before the service is ready, or not at all.
        if (!m_routing.load()) return SettingsError::Unavailable;
        const auto folded = FoldAscii(id);
        const auto binding = service.Inspect(mod, [&](const ModSettings* record) -> std::optional<std::pair<std::string, Active>> {
            if (!record || record->schema.hidden) return {};
            for (const auto& action : record->schema.hotkeys) {
                if (!action.bindingKey.empty() && FoldAscii(action.id) == folded)
                    return std::pair{ NativeHotkeys::EventName(mod, action.id), Active{ std::string(mod), {action.bindingKey, action.alternateKey} } };
            }
            return {};
        });
        std::lock_guard lock(m_mutex);
        if (!binding) {
            if (enabled) return SettingsError::UnknownHotkey;
            // The schema can be hidden or unregistered while its context is active. Its owner must still be able to end it.
            const auto event = FoldAscii(NativeHotkeys::EventName(mod, id));
            if (!std::erase_if(m_active, [&](const auto& active) { return FoldAscii(active.first) == event; })) return SettingsError::UnknownHotkey;
            ++m_revision;
            return SettingsError::None;
        }
        const bool changed = enabled ? m_active.try_emplace(binding->first, binding->second).second : m_active.erase(binding->first) != 0;
        if (changed) {
            ++m_revision;
            m_codesRevision.reset();
        }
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

        RefreshCodes();
        const std::string* match = nullptr;
        const std::size_t slot = device == 2 ? 2 : 0;
        for (const auto& [event, entry] : m_active) {
            if (entry.codes[slot] != bindingCode && entry.codes[slot + 1] != bindingCode) continue;
            if (match) return {};
            match = &event;
        }
        if (!match || !input.HasListener(*match)) return {};
        return m_held.emplace(identity, *match).first->second;
    }

    void ContextHotkeys::RefreshCodes()
    {
        auto& settings = SettingsService::Get();
        // Read the revisions first: a write that lands during the refresh is picked up on the next press.
        const std::pair revision{ settings.Revision(), settings.SchemaRevision() };
        if (m_codesRevision == revision) return;
        m_codesRevision = revision;
        for (auto& [_, entry] : m_active) {
            entry.codes.fill(KeyBinding::Unbound);
            settings.Inspect(entry.mod, [&](const ModSettings* record) {
                if (!record || record->schema.hidden) return;
                for (std::size_t i = 0; i < entry.codes.size(); ++i) {
                    const auto value = record->GetValue(i < 2 ? entry.keys[i] : GamepadKey(entry.keys[i - 2]));
                    if (const auto* binding = value ? std::get_if<KeyBinding>(&*value) : nullptr) entry.codes[i] = binding->keyCode;
                }
            });
        }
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
