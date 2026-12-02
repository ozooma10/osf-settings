#pragma once
#include "HotkeyInputState.h"

#include <optional>
#include <utility>

namespace OSFSettings
{
    struct ModSettings;

    class ContextHotkeys
    {
    public:
        static ContextHotkeys& Get();
        SettingsError SetEnabled(std::string_view mod, std::string_view id, bool enabled);
        bool IsEnabled(std::string_view mod, std::string_view id);
        // The input thread owns physical transitions. A claimed press stays claimed until release.
        // On a claim, writes the event name into name, reusing its storage. Never takes the settings lock.
        bool Resolve(std::uint32_t device, std::uint32_t instance, std::uint32_t key, float value, float held, bool gameplay,
            std::string& name);
        // Re-reads bound codes after a settings or schema change. The per-frame dispatcher calls this so input
        // translation never waits on a settings write; a rebinding takes effect on the next frame.
        void RefreshBindings();
        std::uint64_t Revision() const { return m_revision.load(); }
        // Lock-free: true while any context is enabled or any claimed button is still held.
        bool HasInput() const { return m_hasInput.load(std::memory_order_relaxed); }
        void EnableRouting() { m_routing.store(true); }
        void ResetHeld();
        void ResetWorld();
    private:
        using Keys = std::array<std::string, 2>; // Keyboard/mouse setting keys; the controller keys add ".gamepad".
        using Codes = std::array<std::uint32_t, 4>; // Keyboard/mouse primary and alternate, then controller primary and alternate.
        struct Active {
            std::string mod;
            Keys keys;
            Codes codes{};
        };
        static Codes ReadCodes(const ModSettings* record, const Keys& keys);
        void UpdateInput(); // Requires m_mutex.
        mutable std::mutex m_mutex;
        std::mutex m_refreshMutex; // Serializes refreshers; the input thread never takes it.
        std::atomic_uint64_t m_revision{};
        std::atomic_bool m_routing{};
        std::atomic_bool m_hasInput{};
        std::map<std::string, Active, std::less<>> m_active; // Keyed by event name.
        // The settings revisions m_active's codes were last read at. Reset when an entry is added so a
        // refresh that raced the addition reads again.
        std::optional<std::pair<std::uint64_t, std::uint64_t>> m_codesRevision;
        std::map<std::array<std::uint32_t, 3>, std::string> m_held;
    };
}
