#include "Compatibility.h"
#include "Diagnostics/DiagnosticsService.h"
#include "Settings/SettingsService.h"
#include "SFSE/API.h"
#include "Harness/Performance.h"

#include <mutex>

namespace OSFSettings
{
    void ReportCompatibilityIssues()
    {
        TestHarness::PerformanceScope profile(TestHarness::PerformancePoint::Compatibility);
        // Serialize startup/localization and dispatcher reports so an older snapshot cannot win.
        static std::mutex mutex;
        static std::optional<std::uint64_t> reportedRevision;
        std::lock_guard lock(mutex);
        auto& settings = SettingsService::Get();
        const auto revision = settings.SchemaRevision();
        if (reportedRevision == revision) return;
        auto& diagnostics = DiagnosticsService::Get();
        auto mods = settings.Snapshot();
        auto extensions = ExtensionIssues(mods);
        // The running DLL provides OSF Settings even when its page is missing or invalid.
        auto self = std::ranges::find(mods, "osfsettings", [](const ModSettings& mod) -> const std::string& { return mod.schema.id; });
        if (self == mods.end()) {
            auto& plugin = mods.emplace_back();
            plugin.schema.id = "osfsettings";
            plugin.schema.title = "OSF Settings";
            self = std::prev(mods.end());
        }
        const auto installed = SFSE::GetPluginVersion();
        self->schema.version = SettingsVersion{ { installed[0], installed[1], installed[2] } };

        // Clear only resolved dependency and extension reports so unchanged ones keep their place.
        auto dependencies = DependencyIssues(mods, settings.LoadErrors());
        for (auto& issue : extensions) {
            dependencies.push_back(std::move(issue));
        }
        for (const auto& old : diagnostics.Snapshot()) {
            if (old.modId == "osfsettings" && (old.id.starts_with("dependency:") || old.id.starts_with("extension:")) &&
                std::ranges::none_of(dependencies, [&](const ModIssue& issue) { return issue.id == old.id; })) {
                diagnostics.Clear(old.modId, old.id);
            }
        }
        for (auto& issue : dependencies) {
            diagnostics.Report(std::move(issue));
        }
        // Read before Snapshot: a concurrent provider change must still trigger the next pass.
        reportedRevision = revision;
    }
}
