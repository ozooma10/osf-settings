#include "Compatibility.h"
#include "Diagnostics/DiagnosticsService.h"
#include "Settings/SettingsService.h"
#include "SFSE/API.h"

#include <atomic>
#include <mutex>

namespace OSFSettings
{
    void ReportCompatibilityIssues()
    {
        // Serialize startup/localization and dispatcher reports so an older snapshot cannot win.
        static std::mutex mutex;
        // No schema has the sentinel revision. The dispatcher calls this every frame, so check before locking.
        static std::atomic_uint64_t reportedRevision{ ~std::uint64_t{} };
        auto& settings = SettingsService::Get();
        if (reportedRevision.load() == settings.SchemaRevision()) return;
        std::lock_guard lock(mutex);
        const auto revision = settings.SchemaRevision();
        if (reportedRevision.load() == revision) return;
        auto& diagnostics = DiagnosticsService::Get();
        const auto snapshot = settings.Snapshot();
        std::vector<const ModSchema*> schemas;
        schemas.reserve(snapshot->size() + 1);
        for (const auto& mod : *snapshot) schemas.push_back(mod.schema.get());
        auto extensions = ExtensionIssues(schemas);
        // The running DLL provides OSF Settings even when its page is missing or invalid.
        ModSchema selfSchema;
        const auto installed = SFSE::GetPluginVersion();
        auto self = std::ranges::find(schemas, "osfsettings", [](const ModSchema* schema) -> const std::string& { return schema->id; });
        if (self != schemas.end()) {
            selfSchema.id = (*self)->id;
            selfSchema.title = (*self)->title;
            selfSchema.nexusModId = (*self)->nexusModId;
            selfSchema.dependencies = (*self)->dependencies;
            *self = &selfSchema;
        } else {
            selfSchema.id = "osfsettings";
            selfSchema.title = "OSF Settings";
            schemas.push_back(&selfSchema);
        }
        selfSchema.version = SettingsVersion{ { installed[0], installed[1], installed[2] } };

        // Clear only resolved dependency and extension reports so unchanged ones keep their place.
        auto dependencies = DependencyIssues(schemas, settings.LoadErrors());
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
