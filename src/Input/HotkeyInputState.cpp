#include "HotkeyInputState.h"
#include "KeyNames.h"
#include "Settings/SettingValue.h"

#include <algorithm>
#include <utility>

namespace OSFSettings
{
    HotkeyInputState& HotkeyInputState::Get()
    {
        static auto* state = new HotkeyInputState;
        return *state;
    }

    void HotkeyInputState::Initialize(Declarations declarations)
    {
        std::lock_guard lock(m_mutex);
        m_declarations = std::move(declarations);
        m_initialized = true;
    }

    HotkeyInputState::Subscribers& HotkeyInputState::EditSubscribers(const std::string& event)
    {
        auto& group = m_subscribers[event];
        group = group ? std::make_shared<Subscribers>(*group) : std::make_shared<Subscribers>();
        return *group;
    }

    SettingsError HotkeyInputState::Register(std::string_view mod, std::string_view id, Callback callback, void* context)
    {
        if (mod.empty() || id.empty() || !callback) return SettingsError::InvalidArgument;
        std::lock_guard lock(m_mutex);
        const auto result = Validate(mod, id);
        if (result != SettingsError::None) return result;
        EditSubscribers(NativeHotkeys::EventName(mod, id)).native.push_back({ callback, context });
        return SettingsError::None;
    }

    SettingsError HotkeyInputState::Validate(std::string_view mod, std::string_view id) const
    {
        if (!m_initialized) return SettingsError::NotReady;
        const auto foundMod = m_declarations.find(mod);
        if (foundMod == m_declarations.end()) return SettingsError::UnknownMod;
        const auto found = foundMod->second.find(id);
        if (found == foundMod->second.end()) return SettingsError::UnknownHotkey;
        if (found->second == Target::Menu) return SettingsError::TypeMismatch;
        if (found->second == Target::Invalid) return SettingsError::InvalidValue;
        return SettingsError::None;
    }

    SettingsError HotkeyInputState::Subscribe(std::string_view mod, std::string_view id, std::function<void()> callback, Subscription& out)
    {
        if (mod.empty() || id.empty() || !callback) return SettingsError::InvalidArgument;
        std::lock_guard lock(m_mutex);
        const auto result = Validate(mod, id);
        if (result != SettingsError::None) return result;
        if (!m_nextSubscription) return SettingsError::InternalError;
        auto observer = std::make_shared<Observer>();
        observer->action = NativeHotkeys::EventName(mod, id);
        observer->callback = std::move(callback);
        EditSubscribers(observer->action).observers.push_back(observer);
        m_observers.emplace(m_nextSubscription, std::move(observer));
        out = m_nextSubscription++;
        return SettingsError::None;
    }

    bool HotkeyInputState::Unsubscribe(Subscription subscription)
    {
        std::lock_guard lock(m_mutex);
        const auto found = m_observers.find(subscription);
        if (found == m_observers.end()) return false;
        found->second->active.store(false);
        auto& group = EditSubscribers(found->second->action);
        std::erase(group.observers, found->second);
        if (group.native.empty() && group.observers.empty()) m_subscribers.erase(found->second->action);
        m_observers.erase(found);
        return true;
    }

    HotkeyInputState::Block HotkeyInputState::AcquireBlock()
    {
        std::lock_guard lock(m_mutex);
        const auto block = m_nextBlock++;
        m_blocks.insert(block);
        m_blocked.store(true);
        m_pressed.clear();
        return block;
    }

    bool HotkeyInputState::ReleaseBlock(Block block)
    {
        std::lock_guard lock(m_mutex);
        const bool released = m_blocks.erase(block) != 0;
        m_blocked.store(!m_blocks.empty());
        return released;
    }

    bool HotkeyInputState::HasListener(std::string_view event)
    {
        std::lock_guard lock(m_mutex);
        return m_subscribers.contains(event);
    }

    void HotkeyInputState::ResetHeldButtons()
    {
        std::lock_guard lock(m_mutex);
        m_pressed.clear();
    }

    bool HotkeyInputState::ProcessButton(std::uint32_t key, const NativeHotkeys::Action& action, float value, float heldSeconds,
        std::uint32_t device, std::uint32_t instance)
    {
        if (device == 0) {
            if (!key || key >= KeyBinding::Unbound) return false;
        } else if (device == 1) {
            if (!action.contextual || !MouseVirtualKey(key)) return false;
        } else if (device == 2) {
            if (!IsGamepadButton(key)) return false;
        } else return false;
        const std::array identity{ device, instance, key };
        // Callback actions only fire on a fresh press, so held and release events skip the visibility lookup.
        if (!action.menu && (!(value > 0) || heldSeconds != 0)) return false;
        const bool visible = action.IsVisible();

        std::unique_lock lock(m_mutex);
        if (!visible) {
            const auto held = m_pressed.find(identity);
            if (held != m_pressed.end() && held->second == action.event) m_pressed.erase(held);
            return false;
        }
        if (!m_blocks.empty()) return false;
        if (!action.menu) {
            const auto found = m_subscribers.find(action.event);
            if (found == m_subscribers.end()) return false;
            // Registrations during callbacks copy this one group. Normal dispatch allocates nothing.
            const auto subscribers = found->second;
            lock.unlock();
            for (const auto& observer : subscribers->observers) {
                if (observer->active.load()) {
                    observer->callback();
                }
            }
            for (const auto& listener : subscribers->native) {
                listener.callback(action.mod.c_str(), action.id.c_str(), listener.context);
            }
            return true;
        }

        if (value > 0) {
            if (heldSeconds == 0) {
                m_pressed.insert_or_assign(identity, action.event);
            }
            return false;
        }

        const auto press = m_pressed.find(identity);
        if (press == m_pressed.end()) return false;
        const bool activate = value == 0 && heldSeconds >= 0 && press->second == action.event;
        m_pressed.erase(press);
        return activate;
    }
}
