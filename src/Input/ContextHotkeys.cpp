#include "ContextHotkeys.h"
#include "KeyNames.h"
#include "Settings/SettingsService.h"
#include <algorithm>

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

    void ContextHotkeys::IndexCodes(const std::string& event, const Codes& codes, bool add)
    {
        for (std::size_t slot = 0; slot < codes.size(); ++slot) {
            const auto code = codes[slot];
            if (!code || code == KeyBinding::Unbound || (slot % 2 && code == codes[slot - 1])) continue;
            const auto key = std::pair{ slot >= 2, code };
            if (add) {
                m_claims[key].push_back(&event);
            } else {
                const auto owners = m_claims.find(key);
                std::erase(owners->second, &event);
                if (owners->second.empty()) m_claims.erase(owners);
            }
        }
    }

    SettingsError ContextHotkeys::SetEnabled(std::string_view mod, std::string_view id, bool enabled)
    {
        auto& service = SettingsService::Get();
        if (!service.IsReady()) return SettingsError::NotReady;
        // The translation hook installs at plugin load, before the service is ready, or not at all.
        if (!RoutingAvailable()) return SettingsError::Unavailable;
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
        if (enabled) {
            if (!binding) return SettingsError::UnknownHotkey;
            const auto [entry, added] = m_active.try_emplace(binding->first, binding->second);
            if (!added) return SettingsError::None;
            IndexCodes(entry->first, entry->second.codes, true);
        } else {
            // The schema can be hidden or unregistered while its context is active. Its owner must still be able to end it.
            auto entry = m_active.end();
            if (binding) {
                entry = m_active.find(binding->first);
                if (entry == m_active.end()) return SettingsError::None;
            } else {
                const auto event = FoldAscii(NativeHotkeys::EventName(mod, id));
                entry = std::ranges::find_if(m_active, [&](const auto& active) { return FoldAscii(active.first) == event; });
                if (entry == m_active.end()) return SettingsError::UnknownHotkey;
            }
            IndexCodes(entry->first, entry->second.codes, false);
            m_active.erase(entry);
        }
        ++m_revision;
        UpdateInput();
        return SettingsError::None;
    }
    bool ContextHotkeys::IsEnabled(std::string_view mod, std::string_view id)
    {
        std::lock_guard lock(m_mutex);
        return m_active.contains(NativeHotkeys::EventName(mod, id));
    }
    bool ContextHotkeys::Resolve(std::uint32_t device, std::uint32_t instance, std::uint32_t key,
        float value, float held, bool gameplay, std::string& name, bool (*checkGameplay)())
    {
        if (device > 2 || (device == 0 && IsMouseKey(key))) return false;
        const auto bindingCode = device == 1 ? MouseVirtualKey(key) : key;
        if (!bindingCode || bindingCode == KeyBinding::Unbound) return false;
        const std::array identity{ device, instance, key };
        std::unique_lock lock(m_mutex);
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
        if (!gameplay || !(value > 0) || held != 0) return false;
        const auto match = [&]() -> const std::string* {
            const auto found = m_claims.find({ device == 2, bindingCode });
            return found != m_claims.end() && found->second.size() == 1 ? found->second.front() : nullptr;
        };
        auto* event = match();
        if (!event) return false;
        if (checkGameplay) {
            lock.unlock();
            if (!checkGameplay()) return false;
            lock.lock();
            // A context can end or change while the engine is queried.
            event = match();
            if (!event) return false;
        }
        auto& input = HotkeyInputState::Get();
        if (input.Blocked() || !input.HasListener(*event)) return false;
        name = m_held.emplace(identity, *event).first->second;
        UpdateInput();
        return true;
    }

    void ContextHotkeys::RefreshBindings()
    {
        if (!HasInput()) return;
        auto& settings = SettingsService::Get();
        const auto current = [&] {
            return m_refreshedBindings.load() == settings.BindingRevision() && m_refreshedContexts.load() == Revision();
        };
        if (current()) return;
        std::lock_guard refresh(m_refreshMutex);
        if (current()) return;
        const auto bindingRevision = settings.BindingRevision();
        std::uint64_t contextRevision;
        struct Entry { std::string event, mod; Keys keys; Codes codes{}; };
        std::vector<Entry> entries;
        {
            std::lock_guard lock(m_mutex);
            contextRevision = Revision();
            entries.reserve(m_active.size());
            for (const auto& [event, entry] : m_active) entries.push_back({ event, entry.mod, entry.keys });
        }
        // One settings lock per mod, without holding m_mutex: the input thread keeps the previous codes meanwhile.
        std::ranges::sort(entries, {}, &Entry::mod);
        for (std::size_t first = 0; first < entries.size();) {
            auto last = first + 1;
            while (last < entries.size() && entries[last].mod == entries[first].mod) ++last;
            settings.Inspect(entries[first].mod, [&](const ModSettings* record) {
                for (auto i = first; i < last; ++i) entries[i].codes = ReadCodes(record, entries[i].keys);
            });
            first = last;
        }
        std::lock_guard lock(m_mutex);
        if (contextRevision != Revision()) return; // A newly enabled or replaced context owns newer codes.
        for (const auto& entry : entries) {
            const auto found = m_active.find(entry.event);
            if (found->second.codes == entry.codes) continue;
            IndexCodes(found->first, found->second.codes, false);
            found->second.codes = entry.codes;
            IndexCodes(found->first, entry.codes, true);
        }
        m_refreshedBindings.store(bindingRevision);
        m_refreshedContexts.store(contextRevision);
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
            m_claims.clear();
            m_active.clear();
            ++m_revision;
            UpdateInput();
        }
    }
}
