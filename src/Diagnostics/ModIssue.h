#pragma once

#include "Settings/SettingsVersion.h"

#include <span>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <optional>

namespace OSFSettings
{
    struct ModSchema;
    struct ModSettings;
    struct SettingsLoadError;

    enum class IssueSeverity
    {
        Warning,
        Error
    };

    struct ModIssue
    {
        std::string modId;
        std::string id; // Stable within the reporting mod.
        IssueSeverity severity{ IssueSeverity::Warning };
        std::string title;
        std::string impact;
        std::string nextSteps;
        std::uint32_t nexusModId{}; // Optional Starfield Nexus page; zero means no link.
        std::string reason; // Exact cause for built-in failures.
        std::string note; // Reference text for built-in reports.
        // Display names of the mods a built-in report affects; empty means the reporting mod.
        std::vector<std::string> affectedMods;
        // Version gaps show as "installed -> required"; an empty installed version means not installed.
        std::string installedVersion;
        std::string requiredVersion;

        bool operator==(const ModIssue&) const = default;
    };

    // Plain text a player can paste into a bug report; empty fields are omitted.
    std::string IssueReport(const ModIssue& issue, const std::string& reporter, std::string_view pluginVersion);

    // OSF owns these reports so a mod's own ClearMod cannot hide a broken schema.
    std::vector<ModIssue> SchemaLoadIssues(std::span<const SettingsLoadError> errors);
    // A plugin whose running DLL reports its release. That release wins over the manifest, which may be missing,
    // broken or, in releases older than OSF Settings 1.2, unversioned.
    struct LoadedPlugin
    {
        std::string_view id;
        std::string_view title; // Used when no manifest supplies one.
        std::uint32_t nexusModId{};
        SettingsVersion version;
        std::optional<SettingsVersion> minimum; // Oldest release OSF Settings accepts without a warning.
    };
    // Stamps each plugin's release onto its entry in schemas, adding entries for plugins without a manifest. Minimums become
    // optional dependencies of the first plugin. schemas points into the returned storage.
    [[nodiscard]] std::vector<ModSchema> StampLoadedPlugins(std::vector<const ModSchema*>& schemas, std::span<const LoadedPlugin> plugins);
    // One warning per declared dependency whose manifest is missing or older than a consumer asks for.
    std::vector<ModIssue> DependencyIssues(std::span<const ModSchema* const> schemas, std::span<const SettingsLoadError> errors);
    std::vector<ModIssue> DependencyIssues(std::span<const ModSettings> settings, std::span<const SettingsLoadError> errors = {});
    // One warning per mod whose extends names an installed mod but still could not join its page.
    std::vector<ModIssue> ExtensionIssues(std::span<const ModSchema* const> schemas);
    std::vector<ModIssue> ExtensionIssues(std::span<const ModSettings> settings);
}
