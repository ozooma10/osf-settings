#include "KeyActions.h"
#include "HotkeyInputState.h"
#include "Settings/SettingsService.h"
#include <algorithm>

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
        m_indexRevision.reset();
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
            m_indexRevision.reset();
            m_hasListeners.store(!m_listeners.empty());
        }
        // Removal prevents a new invocation. Wait outside the registry lock for any existing call.
        std::lock_guard wait(listener->invoking);
        return true;
    }
    void KeyActions::RefreshIndex()
    {
        auto& settings = SettingsService::Get();
        const auto revision = settings.BindingRevision();
        if (m_indexRevision == revision) return;
        m_byKey.clear();
        for (const auto& [token, listener] : m_listeners) {
            const auto value = settings.GetValue(listener->mod, listener->key);
            const auto* binding = value ? std::get_if<KeyBinding>(&*value) : nullptr;
            if (binding && binding->keyCode && binding->keyCode < KeyBinding::Unbound) {
                m_byKey[binding->keyCode].push_back(token);
            }
        }
        m_indexRevision = revision;
    }
    void KeyActions::Process(std::uint32_t key, bool (*gameplay)())
    {
        if (!key || key >= KeyBinding::Unbound || !m_hasListeners.load() || !SettingsService::Get().IsReady()) return;
        std::uint64_t last;
        {
            std::lock_guard lock(m_mutex);
            RefreshIndex();
            if (!m_byKey.contains(key)) return;
            last = m_next - 1; // Exclude listeners registered during delivery of this press.
        }
        if (gameplay && !gameplay()) return;
        std::lock_guard dispatch(m_dispatchMutex);
        std::uint64_t previous{};
        while (!HotkeyInputState::Get().Blocked()) {
            std::unique_lock lock(m_mutex);
            // A callback can unsubscribe or rebind another observer before its turn.
            RefreshIndex();
            const auto bucket = m_byKey.find(key);
            if (bucket == m_byKey.end()) return;
            const auto next = std::ranges::upper_bound(bucket->second, previous);
            if (next == bucket->second.end() || *next > last) return;
            previous = *next;
            const auto listener = m_listeners.at(previous);
            std::lock_guard invoking(listener->invoking);
            lock.unlock();
            listener->callback();
        }
    }
}
