#include "ContextHotkeys.h"
#include "KeyNames.h"
#include "Settings/SettingsService.h"

namespace OSFSettings
{
    ContextHotkeys& ContextHotkeys::Get() { static ContextHotkeys state; return state; }

    ContextHotkeys::Codes ContextHotkeys::ReadCodes(const ModSettings* record, const Keys& keys)
    {
        Codes codes;
        codes.fill(KeyBinding::Unbound);
        if (!record || record->schema.hidden) return codes;
        for (std::size_t i = 0; i < codes.size(); ++i) {
            const auto& key = keys[i % 2];
            if (key.empty()) continue;
            const auto value = record->GetValue(i < 2 ? key : GamepadKey(key));
            if (const auto* binding = value ? std::get_if<KeyBinding>(&*value) : nullptr) codes[i] = binding->keyCode;
        }
        return codes;
    }

    void ContextHotkeys::UpdateInput() { m_hasInput.store(!m_active.empty() || !m_held.empty(), std::memory_order_relaxed); }

    SettingsError ContextHotkeys::SetEnabled(std::string_view mod, std::string_view id, bool enabled)
    {
        auto& service = SettingsService::Get();
        if (!service.IsReady()) return SettingsError::NotReady;
        // The translation hook installs at plugin load, before the service is ready, or not at all.
        if (!m_routing.load()) return SettingsError::Unavailable;
        const auto folded = FoldAscii(id);
        // The codes are read with the definition, so a new context is bound before the next refresh.
        const auto binding = service.Inspect(mod, [&](const ModSettings* record) -> std::optional<std::pair<std::string, Active>> {
            if (!record || record->schema.hidden) return {};
            for (const auto& action : record->schema.hotkeys) {
                if (action.bindingKey.empty() || FoldAscii(action.id) != folded) continue;
                Keys keys{ action.bindingKey, action.alternateKey };
                auto codes = ReadCodes(record, keys);
                return std::pair{ NativeHotkeys::EventName(mod, action.id), Active{ std::string(mod), std::move(keys), codes } };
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
            UpdateInput();
            return SettingsError::None;
        }
        const bool changed = enabled ? m_active.try_emplace(binding->first, binding->second).second : m_active.erase(binding->first) != 0;
        if (changed) {
            ++m_revision;
            // A refresh that copied the entries before this one was added must not mark its codes current.
            if (enabled) m_codesRevision.reset();
            UpdateInput();
        }
        return SettingsError::None;
    }
    bool ContextHotkeys::IsEnabled(std::string_view mod, std::string_view id)
    {
        std::lock_guard lock(m_mutex);
        return m_active.contains(NativeHotkeys::EventName(mod, id));
    }
    bool ContextHotkeys::Resolve(std::uint32_t device, std::uint32_t instance, std::uint32_t key,
        float value, float held, bool gameplay, std::string& name)
    {
        if (device > 2 || (device == 0 && IsMouseKey(key))) return false;
        const auto bindingCode = device == 1 ? MouseVirtualKey(key) : key;
        if (!bindingCode || bindingCode == KeyBinding::Unbound) return false;
        const std::array identity{ device, instance, key };
        std::lock_guard lock(m_mutex);
        if (const auto previous = m_held.find(identity); previous != m_held.end()) {
            if (value <= 0 || held != 0) {
                name = previous->second;
                if (value <= 0) {
                    m_held.erase(previous);
                    UpdateInput();
                }
                return true;
            }
            // Focus loss can discard a release. A new native down starts a new gesture.
            m_held.erase(previous);
            UpdateInput();
        }
        auto& input = HotkeyInputState::Get();
        if (m_active.empty() || !gameplay || value <= 0 || held != 0 || input.Blocked()) return false;

        const std::string* match = nullptr;
        const std::size_t slot = device == 2 ? 2 : 0;
        for (const auto& [event, entry] : m_active) {
            if (entry.codes[slot] != bindingCode && entry.codes[slot + 1] != bindingCode) continue;
            if (match) return false;
            match = &event;
        }
        if (!match || !input.HasListener(*match)) return false;
        name = m_held.emplace(identity, *match).first->second;
        UpdateInput();
        return true;
    }

    void ContextHotkeys::RefreshBindings()
    {
        if (!HasInput()) return;
        auto& settings = SettingsService::Get();
        std::lock_guard refresh(m_refreshMutex);
        // Read the revisions first: a write that lands during the refresh is picked up on the next call.
        const std::pair revision{ settings.Revision(), settings.SchemaRevision() };
        struct Entry { std::string event, mod; Keys keys; Codes codes{}; };
        std::vector<Entry> entries;
        {
            std::lock_guard lock(m_mutex);
            if (m_active.empty() || m_codesRevision == revision) return;
            m_codesRevision = revision;
            entries.reserve(m_active.size());
            for (const auto& [event, entry] : m_active) entries.push_back({ event, entry.mod, entry.keys });
        }
        // One settings lock per mod, without holding m_mutex: the input thread keeps the previous codes meanwhile.
        std::vector<bool> read(entries.size());
        for (std::size_t first = 0; first < entries.size(); ++first) {
            if (read[first]) continue;
            settings.Inspect(entries[first].mod, [&](const ModSettings* record) {
                for (std::size_t i = first; i < entries.size(); ++i) {
                    if (read[i] || entries[i].mod != entries[first].mod) continue;
                    entries[i].codes = ReadCodes(record, entries[i].keys);
                    read[i] = true;
                }
            });
        }
        std::lock_guard lock(m_mutex);
        for (const auto& entry : entries) {
            const auto found = m_active.find(entry.event);
            if (found != m_active.end() && found->second.mod == entry.mod && found->second.keys == entry.keys) found->second.codes = entry.codes;
        }
    }

    void ContextHotkeys::ResetHeld()
    {
        std::lock_guard lock(m_mutex);
        m_held.clear();
        UpdateInput();
    }
    void ContextHotkeys::ResetWorld()
    {
        std::lock_guard lock(m_mutex);
        if (!m_active.empty()) {
            m_active.clear();
            ++m_revision;
            UpdateInput();
        }
    }
}
