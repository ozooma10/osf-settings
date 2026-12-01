#include "../../sdk/OSFSettings_ContextHotkeys.h"
#include "SettingsApi.h"
#include "Input/ContextHotkeys.h"

extern "C" __declspec(dllexport) OSFSettings::API::Status OSFSettings_SetContextHotkeyEnabledV1(
    const char* mod, const char* id, bool enabled) noexcept
{
    using namespace OSFSettings;
    if (!mod || !id) return API::Status::InvalidArgument;
    try { return API::ToStatus(ContextHotkeys::Get().SetEnabled(mod, id, enabled)); }
    catch (...) { return API::Status::InternalError; }
}
