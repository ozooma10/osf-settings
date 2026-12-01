#pragma once

#include <cstdint>
#include <optional>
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

    std::string KeyName(std::uint32_t keyCode);
    std::optional<std::uint32_t> KeyCodeFromName(std::string_view name);
}
