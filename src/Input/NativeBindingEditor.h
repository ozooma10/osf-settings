#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

namespace RE { class InputEvent; class BSInputEventSingleUser; }

namespace OSFSettings
{
    // Menu-owned input handoff. The native Settings data model owns the binding transaction.
    class NativeBindingEditor
    {
    public:
        enum class InputResult { Unhandled, Handled, Cancelled };
        static bool Install();
        bool Begin();
        InputResult ProcessInput(const RE::InputEvent* event);
        void End(bool cancel);
        static bool IsActive() { return s_activeEditors.load() != 0; }

    private:
        inline static std::atomic_uint s_activeEditors{};
        std::mutex m_mutex;
        RE::BSInputEventSingleUser* m_input{};
        std::uint64_t m_hotkeyBlock{};
    };
}
