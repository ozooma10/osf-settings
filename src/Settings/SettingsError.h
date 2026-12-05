#pragma once

namespace OSFSettings
{
    enum class SettingsError
    {
        None,
        NotReady,
        InvalidArgument,
        UnknownMod,
        UnknownSetting,
        TypeMismatch,
        InvalidValue,
        SaveFailed,
        UnknownSubscription,
        InternalError,
        UnknownHotkey,
        AlreadyRegistered,
        Unavailable // The installation cannot provide the feature, such as a hook unsupported by this game version.
    };
}
