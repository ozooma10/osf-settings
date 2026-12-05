#pragma once

#include "Settings/SettingsService.h"
#include "Settings/ThemeStore.h"

namespace OSFSettings::Runtime
{
    bool Initialize() noexcept; // Called once from Plugin::OnLoad.
    ThemeStore& Themes();
    inline std::vector<ModSettings> Settings() { return SettingsService::Get().Snapshot(); }
    SettingsError SetValue(std::string_view mod, std::string_view key, SettingValue value);
    void ReportLoadIssues(); // Repeatable; reports replace their earlier text in place.
}
