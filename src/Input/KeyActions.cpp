#include "KeyActions.h"
#include "HotkeyInputState.h"
#include "Settings/SettingsService.h"
#include <algorithm>
#include <unordered_map>

namespace OSFSettings
{
    KeyActions& KeyActions::Get() { static auto* actions = new KeyActions; return *actions; }
    std::uint64_t KeyActions::Subscribe(std::string mod, std::string key, std::function<void()> callback)
    {
        std::lock_guard lock(m_mutex);
        if (!m_next) return 0;
        const auto token = m_next++;
        auto listener = std::make_shared<Listener>();
        listener->mod = std::move(mod);
        listener->key = std::move(key);
        listener->callback = std::move(callback);
        m_listeners.emplace(token, std::move(listener));
        ++m_listenerRevision;
        m_hasListeners.store(true);
        return token;
    }
    bool KeyActions::Unsubscribe(std::uint64_t token)
    {
        std::shared_ptr<Listener> listener;
        {
            std::lock_guard lock(m_mutex);
            const auto found = m_listeners.find(token);
            if (found == m_listeners.end()) return false;
            listener = std::move(found->second);
            m_listeners.erase(found);
            ++m_listenerRevision;
            if (m_listeners.empty()) {
                for (auto& bucket : m_byKey) bucket.clear();
                m_indexedListeners.store(m_listenerRevision.load());
                m_hasListeners.store(false);
            } else {
                m_hasListeners.store(true);
            }
        }
        // Removal prevents a new invocation. Wait outside the registry lock for any existing call.
        std::lock_guard wait(listener->invoking);
        return true;
    }
    void KeyActions::RefreshBindings()
    {
        auto& settings = SettingsService::Get();
        if (!m_hasListeners.load() || !settings.IsReady()) return;
        for (;;) {
            const auto bindingRev = settings.BindingRevision();
            const auto listenerRev = m_listenerRevision.load();
            if (m_indexedBindings.load() == bindingRev && m_indexedListeners.load() == listenerRev) return;
            // Read the immutable settings snapshot outside KeyActions::m_mutex to avoid cross-service lock nesting.
            const auto snapshot = settings.Snapshot();
            std::unordered_map<std::string_view, const SettingValues*> byMod;
            byMod.reserve(snapshot->size());
            for (const auto& mod : *snapshot) byMod.emplace(mod.schema->id, mod.values.get());
            std::array<std::vector<std::uint64_t>, KeyBinding::Unbound> next{};
            std::uint64_t capturedListenerRev{};
            {
                std::lock_guard lock(m_mutex);
                capturedListenerRev = m_listenerRevision.load();
                for (const auto& [token, listener] : m_listeners) {
                    const auto modIt = byMod.find(listener->mod);
                    if (modIt == byMod.end()) continue;
                    const auto valIt = modIt->second->find(listener->key);
                    const auto* binding = valIt != modIt->second->end() ? std::get_if<KeyBinding>(&valIt->second) : nullptr;
                    if (binding && binding->keyCode && binding->keyCode < KeyBinding::Unbound) {
                        next[binding->keyCode].push_back(token);
                    }
                }
                m_byKey.swap(next);
                m_indexedBindings.store(bindingRev);
                m_indexedListeners.store(capturedListenerRev);
            }
            if (settings.BindingRevision() == bindingRev && m_listenerRevision.load() == capturedListenerRev) return;
        }
    }
    void KeyActions::Process(std::uint32_t key, bool (*gameplay)())
    {
        if (!key || key >= KeyBinding::Unbound || !m_hasListeners.load() || !SettingsService::Get().IsReady()) return;
        RefreshBindings();
        std::uint64_t last;
        {
            std::lock_guard lock(m_mutex);
            if (m_byKey[key].empty()) return;
            last = m_next - 1; // Exclude listeners registered during delivery of this press.
        }
        if (gameplay && !gameplay()) return;
        std::lock_guard dispatch(m_dispatchMutex);
        std::uint64_t previous{};
        while (!HotkeyInputState::Get().Blocked()) {
            // A callback can unsubscribe or rebind another observer before its turn.
            RefreshBindings();
            std::unique_lock lock(m_mutex);
            if (m_listeners.empty()) return;
            const auto& bucket = m_byKey[key];
            if (bucket.empty()) return;
            const auto next = std::ranges::upper_bound(bucket, previous);
            if (next == bucket.end() || *next > last) return;
            previous = *next;
            const auto found = m_listeners.find(previous);
            if (found == m_listeners.end()) continue;
            const auto listener = found->second;
            std::lock_guard invoking(listener->invoking);
            lock.unlock();
            listener->callback();
        }
    }
}
