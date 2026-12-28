#include "HotkeyInputState.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSInputEnableManager.h"
#include "REX/TScopeExit.h"

#include <algorithm>

namespace OSFSettings
{
    namespace
    {
        bool BlocksMovement(std::uint64_t flags)
        {
            constexpr auto movement = static_cast<std::uint32_t>(RE::USER_EVENT_FLAG::Movement);
            return (flags & movement) != movement;
        }
    }

    SettingsError HotkeyInputState::AllowLayer(std::uint32_t layerID, std::uint64_t& token)
    {
        auto* manager = RE::BSInputEnableManager::GetSingleton();
        if (!manager) return SettingsError::NotReady;
        {
            RE::BSAutoLock guard(manager->m_layerLock);
            if (!manager->m_layerEventFlags || manager->m_layerCount != manager->m_layerPoolCount)
                return SettingsError::NotReady;
            if (layerID >= manager->m_layerCount || !BlocksMovement(manager->m_layerEventFlags[layerID]))
                return SettingsError::InvalidArgument;
        }
        std::lock_guard lock(m_mutex);
        if (!m_initialized) return SettingsError::NotReady;
        if (!m_nextLayerToken) return SettingsError::InternalError;
        if (!m_allowedLayers.emplace(layerID, m_nextLayerToken).second) return SettingsError::AlreadyRegistered;
        token = m_nextLayerToken++;
        return SettingsError::None;
    }

    bool HotkeyInputState::ReleaseLayer(std::uint64_t token)
    {
        std::lock_guard lock(m_mutex);
        return std::erase_if(m_allowedLayers, [token](const auto& entry) { return entry.second == token; }) != 0;
    }

    void HotkeyInputState::ResetLayers()
    {
        std::lock_guard lock(m_mutex);
        m_allowedLayers.clear(); // Never recycle a token across loads, even when the engine reuses a layer ID.
    }

    bool HotkeyInputState::MovementLocksAllowHotkeys()
    {
        std::lock_guard lock(m_mutex);
        if (m_allowedLayers.empty()) return false;
        auto* manager = RE::BSInputEnableManager::GetSingleton();
        // Translation holds the input queue lock. Never wait for a layer update here.
        if (!manager || !manager->m_layerLock.TryLock()) return false;
        const REX::TScopeExit unlock([manager] { manager->m_layerLock.Unlock(); });
        if (!manager->m_layerEventFlags || manager->m_layerCount != manager->m_layerPoolCount) return false;
        bool found = false;
        for (std::uint32_t i = 0; i < manager->m_layerCount; ++i) {
            if (!BlocksMovement(manager->m_layerEventFlags[i])) continue;
            if (!m_allowedLayers.contains(i)) return false;
            found = true;
        }
        return found;
    }
}
