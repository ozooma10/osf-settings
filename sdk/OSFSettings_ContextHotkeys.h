#pragma once
#include "OSFSettings.h"

namespace OSFSettings::API
{
    // RegisterHotkey supplies the callback. Enable the declared context only during its owning activity.
    using SetContextHotkeyEnabledFn = Status (*)(const char* mod, const char* id, bool enabled) noexcept;
    inline constexpr char kSetContextHotkeyEnabledExport[] = "OSFSettings_SetContextHotkeyEnabledV1";
}
