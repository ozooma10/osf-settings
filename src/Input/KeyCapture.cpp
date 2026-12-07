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
        m_hasInput.store(true);
    }

    void KeyCapture::EndCapture()
    {
        std::lock_guard lock(m_mutex);
        m_state = State::Idle;
        // Continue swallowing any key held at confirmation/cancellation through its release.
        m_hasInput.store(!m_heldKeys.empty() || !m_heldButtons.empty());
    }

    void KeyCapture::ResetForMenuClose()
    {
        std::lock_guard lock(m_mutex);
        m_state = State::Idle;
        m_heldKeys.clear(); // A closed menu will not receive the remaining key releases.
        m_heldButtons.clear();
        m_hasInput.store(false);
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

    bool KeyCapture::Consumes(Device device, std::uint32_t code) const
    {
        switch (device) {
        case Device::Keyboard: return IsActive() || m_heldKeys.contains(code);
        // Mouse buttons stay with the menu unless a mouse-enabled capture is waiting for one.
        case Device::Mouse: return IsMouseKey(code) && ((m_allowMouse && m_state == State::WaitingForKey) || m_heldKeys.contains(code));
        case Device::Gamepad: return (IsActive() && m_gamepad) || m_heldButtons.contains(code);
        }
        return false;
    }

    bool KeyCapture::ShouldConsume(Device device, std::uint32_t code) const
    {
        if (!m_hasInput.load()) return false;
        std::lock_guard lock(m_mutex);
        return Consumes(device, code);
    }

    bool KeyCapture::Handle(Device device, std::uint32_t code, bool down, bool repeat)
    {
        if (!m_hasInput.load()) return false;
        std::lock_guard lock(m_mutex);
        if (device == Device::Mouse && !Consumes(device, code)) return false;
        const bool gamepad = device == Device::Gamepad;
        auto& held = gamepad ? m_heldButtons : m_heldKeys;
        const bool wasHeld = held.contains(code);
        if (gamepad && !m_gamepad && !wasHeld) return false;
        if (!IsActive() && !wasHeld) return false;
        if (down) held.insert(code);
        else held.erase(code);
        if (!down) {
            if (!IsActive() && m_heldKeys.empty() && m_heldButtons.empty()) m_hasInput.store(false);
            if (gamepad == m_gamepad && code == m_selectedKeyCode) m_selectedKeyReleased = true;
            return true;
        }
        if (repeat || wasHeld) return true;
        if (!gamepad && code == REX::W32::VK_ESCAPE) {
            m_state = State::Cancelled;
        } else if (m_state == State::WaitingForKey) {
            if (gamepad == m_gamepad && (gamepad ? IsGamepadButton(code) : IsBindableKey(code) || (m_allowMouse && IsMouseKey(code)))) {
                m_selectedKeyCode = code;
                m_selectedKeyReleased = false;
                m_state = State::KeySelected;
            }
        } else if (m_state == State::KeySelected && m_selectedKeyReleased && !gamepad && code == REX::W32::VK_RETURN) {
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
