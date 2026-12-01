#pragma once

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
        bool ShouldConsumeKey(std::uint32_t keyCode) const;
        bool ShouldConsumeMouse(std::uint32_t keyCode) const;
        bool ShouldConsumeGamepad(std::uint32_t button) const;
        bool HandleGamepad(std::uint32_t button, bool down, bool repeat);
        bool HandleKeyEvent(std::uint32_t keyCode, bool isDown, bool isRepeat);
        Snapshot GetSnapshot() const;

    private:
        bool IsActive() const;
        mutable std::mutex m_mutex;
        State m_state{ State::Idle };
        std::uint32_t m_selectedKeyCode{ KeyBinding::Unbound };
        bool m_selectedKeyReleased{};
        bool m_allowMouse{};
        bool m_gamepad{};
        std::set<std::uint32_t> m_heldKeys;
        bool Handle(std::uint32_t code, bool down, bool repeat, bool gamepad);
    };
}
