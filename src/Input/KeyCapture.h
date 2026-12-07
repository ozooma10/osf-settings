#pragma once

#include <atomic>
#include <set>
#include <cstdint>
#include <mutex>
#include "Settings/SettingValue.h"

namespace OSFSettings
{
    class KeyCapture
    {
    public:
        enum class State { Idle, WaitingForKey, KeySelected, ConfirmationRequested, Cancelled };
        struct Snapshot { State state; std::uint32_t selectedKeyCode; bool selectedKeyReleased; };
        void BeginCapture(bool allowMouse = false, bool gamepad = false);
        void EndCapture();
        void ResetForMenuClose();
        void RequestCancel();
        void RetryConfirmation();
        // Codes are virtual keys for the keyboard and mouse (see MouseVirtualKey) and button masks for the controller.
        enum class Device { Keyboard, Mouse, Gamepad };
        bool ShouldConsume(Device device, std::uint32_t code) const;
        // Returns whether capture took the event; the menu handles it otherwise.
        bool Handle(Device device, std::uint32_t code, bool down, bool repeat);
        Snapshot GetSnapshot() const;

    private:
        bool IsActive() const;
        mutable std::mutex m_mutex;
        std::atomic_bool m_hasInput{}; // Active capture or an earlier press waiting for its release.
        State m_state{ State::Idle };
        std::uint32_t m_selectedKeyCode{ KeyBinding::Unbound };
        bool m_selectedKeyReleased{};
        bool m_allowMouse{};
        bool m_gamepad{};
        // Held through release after capture ends, so the menu never sees half a press.
        std::set<std::uint32_t> m_heldKeys, m_heldButtons;
        bool Consumes(Device device, std::uint32_t code) const;
    };
}
