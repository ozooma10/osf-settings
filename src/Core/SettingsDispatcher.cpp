#include "SettingsDispatcher.h"
#include "Compatibility.h"
#include "Input/ContextHotkeys.h"
#include "Input/KeyActions.h"
#include "Settings/SettingsService.h"
#include "Harness/TestHarness.h"
#include "SFSE/SFSE.h"

namespace OSFSettings::SettingsDispatcher
{
    bool Install()
    {
        const auto* tasks = SFSE::GetTaskInterface();
        if (!tasks) return false;
        static bool installed{};
        if (!installed) {
            tasks->AddPermanentTask([] {
                TestHarness::Poll();
                auto& settings = SettingsService::Get();
                if (settings.HasPendingChanges()) {
                    settings.DispatchChanges();
                }
                // All three return after atomic checks unless something they depend on changed.
                ContextHotkeys::Get().RefreshBindings();
                KeyActions::Get().RefreshBindings();
                ReportCompatibilityIssues();
            });
            installed = true;
            REX::INFO("Settings notifications: SFSE dispatcher installed");
        }
        return true;
    }
}
