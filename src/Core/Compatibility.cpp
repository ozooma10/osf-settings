#include "Compatibility.h"
#include "Diagnostics/DiagnosticsService.h"
#include "Settings/SettingsService.h"
#include "SFSE/API.h"
#include "REX/W32/KERNEL32.h"

#include <atomic>
#include <mutex>

namespace OSFSettings
{
    namespace
    {
        // Raise these minimums when a coordinated OSF release makes the older plugin obsolete.
        struct OSFPlugin
        {
            const wchar_t* dll;
            std::string_view id;
            std::string_view title;
            std::uint32_t nexusModId;
            SettingsVersion minimum;
        };
        constexpr OSFPlugin kOSFPlugins[]{
            { L"OSFUI.dll", "osfui", "OSF UI", 17711, { { 2, 1, 1 } } },
            { L"OSF Animation.dll", "osf.animation.engine", "OSF Animation", 17457, { { 2, 1, 0 } } },
            { L"OSF Animation Browser.dll", "osf.animation.browser", "OSF Animation Browser", 17457, { { 2, 1, 0 } } },
        };

        SettingsVersion ToSettingsVersion(const REL::Version& version)
        {
            return { { version[0], version[1], version[2] } };
        }

        std::optional<SettingsVersion> LoadedVersion(const wchar_t* dll)
        {
            const auto module = REX::W32::GetModuleHandleW(dll);
            if (!module) return std::nullopt;
            const auto* data = static_cast<const SFSE::PluginVersionData*>(REX::W32::GetProcAddress(module, "SFSEPlugin_Version"));
            if (!data || data->dataVersion != SFSE::PluginVersionData::kVersion || !data->pluginVersion) return std::nullopt;
            return ToSettingsVersion(data->GetPluginVersion());
        }
    }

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
        schemas.reserve(snapshot->size() + 1 + std::size(kOSFPlugins));
        for (const auto& mod : *snapshot) schemas.push_back(mod.schema.get());
        auto extensions = ExtensionIssues(schemas);
        std::vector<LoadedPlugin> plugins{ { "osfsettings", "OSF Settings", 18326, ToSettingsVersion(SFSE::GetPluginVersion()), std::nullopt } };
        for (const auto& plugin : kOSFPlugins) {
            if (const auto version = LoadedVersion(plugin.dll)) {
                plugins.push_back({ plugin.id, plugin.title, plugin.nexusModId, *version, plugin.minimum });
            }
        }
        const auto stamped = StampLoadedPlugins(schemas, plugins);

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
