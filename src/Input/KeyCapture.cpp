#include "KeyCapture.h"
#include "KeyNames.h"
#include "REX/W32/USER32.h"

namespace OSFSettings
{
    bool KeyCapture::IsActive() const { return m_state != State::Idle; }

    void KeyCapture::BeginCapture(bool allowMouse, bool gamepad)
    {
        std::lock_guard lock(m_mutex);
        m_state = State::WaitingForKey;
        m_allowMouse = allowMouse;
        m_gamepad = gamepad;
        m_selectedKeyCode = KeyBinding::Unbound;
        m_selectedKeyReleased = false;
    }

    void KeyCapture::EndCapture()
    {
        std::lock_guard lock(m_mutex);
        m_state = State::Idle;
        // Continue swallowing any key held at confirmation/cancellation through its release.
    }

    void KeyCapture::ResetForMenuClose()
    {
        std::lock_guard lock(m_mutex);
        m_state = State::Idle;
        m_heldKeys.clear(); // A closed menu will not receive the remaining key releases.
    }

    void KeyCapture::RequestCancel()
    {
        std::lock_guard lock(m_mutex);
        if (IsActive()) m_state = State::Cancelled;
    }

    void KeyCapture::RetryConfirmation()
    {
        std::lock_guard lock(m_mutex);
        if (m_state == State::ConfirmationRequested) m_state = State::KeySelected;
    }

    bool KeyCapture::ShouldConsumeKey(std::uint32_t keyCode) const
    {
        std::lock_guard lock(m_mutex);
        return IsActive() || m_heldKeys.contains(keyCode);
    }

    bool KeyCapture::ShouldConsumeMouse(std::uint32_t keyCode) const
    {
        std::lock_guard lock(m_mutex);
        return IsMouseKey(keyCode) && ((m_allowMouse && m_state == State::WaitingForKey) || m_heldKeys.contains(keyCode));
    }

    bool KeyCapture::HandleKeyEvent(std::uint32_t keyCode, bool isDown, bool isRepeat)
    {
        std::lock_guard lock(m_mutex);
        return Handle(keyCode, isDown, isRepeat, false);
    }

    bool KeyCapture::ShouldConsumeGamepad(std::uint32_t button) const
    {
        std::lock_guard lock(m_mutex);
        return (IsActive() && m_gamepad) || m_heldKeys.contains(0x10000u | button);
    }

    bool KeyCapture::HandleGamepad(std::uint32_t button, bool down, bool repeat)
    {
        std::lock_guard lock(m_mutex);
        return Handle(button, down, repeat, true);
    }

    bool KeyCapture::Handle(std::uint32_t keyCode, bool isDown, bool isRepeat, bool gamepad)
    {
        const auto physical = gamepad ? 0x10000u | keyCode : keyCode;
        const bool wasHeld = m_heldKeys.contains(physical);
        if (gamepad && !m_gamepad && !wasHeld) return false;
        if (!IsActive() && !wasHeld) {
            return false;
        }
        if (isDown) m_heldKeys.insert(physical);
        else m_heldKeys.erase(physical);
        if (!isDown) {
            if (gamepad == m_gamepad && keyCode == m_selectedKeyCode) {
                m_selectedKeyReleased = true;
            }
            return true;
        }
        if (isRepeat || wasHeld) {
            return true;
        }
        if (!gamepad && keyCode == REX::W32::VK_ESCAPE) {
            m_state = State::Cancelled;
        } else if (m_state == State::WaitingForKey) {
            if (gamepad == m_gamepad && (gamepad ? IsGamepadButton(keyCode) : IsBindableKey(keyCode) || (m_allowMouse && IsMouseKey(keyCode)))) {
                m_selectedKeyCode = keyCode;
                m_selectedKeyReleased = false;
                m_state = State::KeySelected;
            }
        } else if (m_state == State::KeySelected && m_selectedKeyReleased && !gamepad && keyCode == REX::W32::VK_RETURN) {
            m_state = State::ConfirmationRequested;
        }
        return true;
    }

    KeyCapture::Snapshot KeyCapture::GetSnapshot() const
    {
        std::lock_guard lock(m_mutex);
        return { m_state, m_selectedKeyCode, m_selectedKeyReleased };
    }
}
