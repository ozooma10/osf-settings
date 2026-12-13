#pragma once

#include "Menu/PlayerPreviewAPI.h"
#include "RE/B/BSFixedString.h"
#include <chrono>
#include <deque>
#include <mutex>

namespace RE { class IMenu; class InputEvent; }

namespace OSFSettings
{
    namespace Preview
    {
        struct MenuApparel
        {
            std::byte pad00[0x580];
            std::uint32_t visible;
            std::uint32_t requested;

            bool Request(std::uint32_t mask)
            {
                requested = mask;
                return visible == requested;
            }
        };
        static_assert(offsetof(MenuApparel, visible) == 0x580 && offsetof(MenuApparel, requested) == 0x584);

        struct Row
        {
            Frame frame{};
            std::uint32_t apparelMask{};
            std::string title, hint;
            bool folded{};
        };

        struct Result
        {
            bool ready{}, failed{};
            bool changed{}, busy{};
            bool gamepad{}, marker{};
            float markerX{ -1 }, markerY{ -1 };
            Panel panel{};
        };

        // The right stick uses the same viewport-relative units as a mouse drag.
        class PanelInput
        {
        public:
            using Clock = std::chrono::steady_clock;
            bool Gamepad() const { return m_gamepad; }
            bool Observe(const RE::InputEvent& event, bool canMove, Clock::time_point now);
            void Move(Input& input, bool canMove, Clock::time_point now);

        private:
            bool m_gamepad{};
            float m_x{}, m_y{};
            Clock::time_point m_sample{}, m_frame{};
        };

        inline bool SkeletonReady(unsigned load, bool hips, unsigned& frames)
        {
            if (!hips || (load != 1 && load != 2)) frames = 0;
            else ++frames;
            return frames >= 12;
        }
    }

    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview2(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept;

    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview3(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept;

    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview4(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept;

    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview5(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept;

    class PlayerPreview
    {
    public:
        static void EnableForRuntime(const REL::Version& version);
        static const Preview::Row* Find(const std::string& mod, const std::string& key);
        bool ObserveInput(const RE::InputEvent& event);
        Preview::Result Select(std::string mod, std::string key, Preview::Input input);
        void Tick(RE::IMenu& menu);
        void Close(RE::IMenu& menu);

    private:
        void Release(RE::IMenu& menu);
        void Fail(RE::IMenu& menu, const char* reason);

        struct Selection
        {
            const Preview::Row* row{};
            std::string key;
            Preview::Input input{};
            std::uint64_t generation{};
        };
        std::mutex m_selectionLock;
        Preview::PanelInput m_controls;
        Selection m_selection;
        std::deque<Preview::Input> m_events;
        Preview::Result m_result;
        std::uint64_t m_generation{};
        Preview::Frame m_active{};
        RE::BSFixedString m_name;
        struct Doll;
        Doll* m_doll{};
        unsigned m_wait{}, m_readyFrames{};
        bool m_attached{}, m_failed{};
    };
}
