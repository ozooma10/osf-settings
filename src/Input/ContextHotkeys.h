#pragma once
#include "HotkeyInputState.h"

#include <optional>
#include <utility>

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
        // Keyed by event name. Codes are keyboard/mouse primary and alternate, then controller primary and alternate.
        struct Active {
            std::string mod;
            std::array<std::string, 2> keys; // Keyboard/mouse setting keys; the controller keys add ".gamepad".
            std::array<std::uint32_t, 4> codes{};
        };
        // Re-reads bound codes only after a settings or schema change. A press during a save uses the cached codes
        // instead of waiting for the write; the first press after any change takes the settings lock once.
        void RefreshCodes();
        mutable std::mutex m_mutex;
        std::atomic_uint64_t m_revision{};
        std::atomic_bool m_routing{};
        std::map<std::string, Active, std::less<>> m_active;
        std::optional<std::pair<std::uint64_t, std::uint64_t>> m_codesRevision;
        std::map<std::array<std::uint32_t, 3>, std::string> m_held;
    };
}
