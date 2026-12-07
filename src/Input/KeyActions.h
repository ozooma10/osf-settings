#pragma once
#include "Settings/SettingValue.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace OSFSettings
{
    // Optional observers of settings-backed keys, independent of ControlMap actions.
    class KeyActions
    {
    public:
        static KeyActions& Get();
        std::uint64_t Subscribe(std::string mod, std::string key, std::function<void()> callback);
        bool Unsubscribe(std::uint64_t token);
        // Pre-warms the key index from the dispatcher thread so input dispatch stays off the settings lock.
        void RefreshBindings();
        // Check the engine's gameplay state only when the pressed key has listeners.
        void Process(std::uint32_t key, bool (*gameplay)() = nullptr);
    private:
        struct Listener {
            std::string mod, key;
            std::function<void()> callback;
            std::recursive_mutex invoking; // Supports self-unsubscribe and recursive input delivery.
        };
        std::mutex m_mutex;
        std::recursive_mutex m_dispatchMutex; // Preserve serial callback delivery, including nested presses.
        std::map<std::uint64_t, std::shared_ptr<Listener>> m_listeners;
        std::array<std::vector<std::uint64_t>, KeyBinding::Unbound> m_byKey{};
        std::atomic_uint64_t m_listenerRevision{};
        std::atomic_uint64_t m_indexedBindings{ ~std::uint64_t{} };
        std::atomic_uint64_t m_indexedListeners{ ~std::uint64_t{} };
        std::atomic_bool m_hasListeners{};
        std::uint64_t m_next{ 1 };
    };
}
