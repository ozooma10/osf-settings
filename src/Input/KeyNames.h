#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <string>
#include <string_view>

namespace OSFSettings
{
    // Native keyboard virtual-key codes. Escape is reserved for cancellation.
    bool IsBindableKey(std::uint32_t keyCode);
    constexpr bool IsMouseKey(std::uint32_t code) { return code == 1 || code == 2 || code == 4 || code == 5 || code == 6; }
    constexpr std::uint32_t MouseVirtualKey(std::uint32_t button)
    {
        constexpr std::uint32_t keys[]{ 1, 2, 4, 5, 6 };
        return button < 5 ? keys[button] : 0;
    }

    constexpr std::uint32_t kUnknownKey = 0xFFFFFFFF; // Native name lookups return this for unknown names.

    // Uses the baked keyboard table before device initialization; unknown names return kUnknownKey.
    std::uint32_t GetKeyboardVirtualKey(std::string_view keyName);

    inline constexpr bool IsGamepadButton(std::uint32_t code)
    {
        return code == 9 || code == 10 || (code && code <= 0x8000 && (code & (code - 1)) == 0 && code != 0x400 && code != 0x800);
    }

    // Controller button masks by the token names the menu uses for their glyphs, matched without ASCII case.
    inline std::optional<std::uint32_t> GamepadButtonFromName(std::string_view name)
    {
        constexpr std::pair<std::string_view, std::uint32_t> buttons[]{
            { "A", 0x1000 }, { "B", 0x2000 }, { "X", 0x4000 }, { "Y", 0x8000 },
            { "L1", 0x100 }, { "R1", 0x200 }, { "L2", 9 }, { "R2", 10 }, { "L3", 0x40 }, { "R3", 0x80 },
            { "Start", 0x10 }, { "Select", 0x20 },
            { "DPad_Up", 1 }, { "DPad_Down", 2 }, { "DPad_Left", 4 }, { "DPad_Right", 8 } };
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; };
        for (const auto& [button, code] : buttons) {
            if (std::ranges::equal(button, name, {}, lower, lower)) return code;
        }
        return std::nullopt;
    }

    std::string KeyName(std::uint32_t keyCode);
    std::optional<std::uint32_t> KeyCodeFromName(std::string_view name);
}
