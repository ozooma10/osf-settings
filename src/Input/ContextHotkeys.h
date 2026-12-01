#pragma once
#include "HotkeyInputState.h"

namespace OSFSettings
{
    class ContextHotkeys
    {
    public:
        static ContextHotkeys& Get();
        SettingsError SetEnabled(std::string_view mod, std::string_view id, bool enabled);
        bool IsEnabled(std::string_view mod, std::string_view id);
        // The input thread owns physical transitions. A claimed press stays claimed until release.
        std::string Resolve(std::uint32_t device, std::uint32_t instance, std::uint32_t key, float value, float held, bool gameplay);
        std::uint64_t Revision() const { return m_revision.load(); }
        bool HasInput() const;
        void EnableRouting() { m_routing.store(true); }
        void ResetHeld();
        void ResetWorld();
    private:
        struct Active {
            NativeHotkeys::Action action;
            std::array<std::string, 2> keyboard, gamepad;
        };
        mutable std::mutex m_mutex;
        std::atomic_uint64_t m_revision{};
        std::atomic_bool m_routing{};
        std::map<std::string, Active, std::less<>> m_active;
        std::map<std::array<std::uint32_t, 3>, std::string> m_held;
    };
}
