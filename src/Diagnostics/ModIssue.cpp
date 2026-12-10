#include "ModIssue.h"
#include "Settings/Localization.h"
#include "Settings/SettingsSchema.h"

#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <unordered_map>

namespace OSFSettings
{
    namespace
    {
        // Invalid display text must not prevent a compatibility warning from being reported.
        std::string DisplayName(const ModSchema& schema)
        {
            return IsValidString(schema.title, 256) && !schema.title.empty() ? schema.title : schema.id;
        }
    }

    std::string IssueReport(const ModIssue& issue, const std::string& reporter, std::string_view pluginVersion)
    {
        // Labels stay English so mod authors can read reports from any language.
        std::string report = "OSF Settings issue report\n";
        const auto field = [&](std::string_view label, const std::string& value) {
            if (value.empty()) return;
            report += std::format("{}: ", label);
            // Indent continuation lines so multi-paragraph text stays under its label.
            for (const char c : value) {
                report += c;
                if (c == '\n') report += "  ";
            }
            report += '\n';
        };
        std::string affected;
        for (const auto& name : issue.affectedMods) affected += (affected.empty() ? "" : ", ") + name;
        field("Title", issue.title);
        field("Severity", issue.severity == IssueSeverity::Error ? "Error" : "Warning");
        field("Affects", affected.empty() ? reporter : affected);
        field("Reported by", reporter == issue.modId ? reporter : std::format("{} ({})", reporter, issue.modId));
        field("Issue ID", std::format("{}/{}", issue.modId, issue.id));
        field("Impact", issue.impact);
        field("To fix", issue.nextSteps);
        if (!issue.requiredVersion.empty()) {
            field("Installed version", issue.installedVersion.empty() ? "not installed" : issue.installedVersion);
            field("Required version", issue.requiredVersion);
        }
        field("Reason", issue.reason);
        field("Note", issue.note);
        if (issue.nexusModId) field("Mod page", std::format("https://www.nexusmods.com/starfield/mods/{}", issue.nexusModId));
        field("OSF Settings version", std::string(pluginVersion));
        return report;
    }

    std::vector<ModIssue> SchemaLoadIssues(std::span<const SettingsLoadError> errors)
    {
        std::vector<ModIssue> issues;
        for (const auto& error : errors) {
            if (!error.schema) continue;
            const auto name = error.file.filename().u8string();
            const std::string file(reinterpret_cast<const char*>(name.data()), name.size());
            issues.push_back({
                .modId = "osfsettings",
                .id = "schema:" + file,
                .severity = IssueSeverity::Error,
                .title = tr("issues.schemaFailed", {{ "file", file }}),
                .impact = tr("issues.schemaFailedImpact"),
                .nextSteps = tr("issues.schemaFailedNextSteps"),
                .reason = error.message,
                .note = tr("issues.schemaFailedNote"),
                // The file failed to parse, so its title is unknown.
                .affectedMods = { tr("issues.schemaOwner", {{ "file", file }}) }
            });
        }
        return issues;
    }

    std::vector<ModSchema> StampLoadedPlugins(std::vector<const ModSchema*>& schemas, std::span<const LoadedPlugin> plugins)
    {
        std::vector<ModSchema> stamped;
        stamped.reserve(plugins.size()); // Keeps the addresses stored in schemas valid.
        for (const auto& plugin : plugins) {
            auto& schema = stamped.emplace_back();
            schema.id = plugin.id;
            const auto manifest = std::ranges::find(schemas, plugin.id, [](const ModSchema* item) -> std::string_view { return item->id; });
            if (manifest != schemas.end()) {
                schema.title = (*manifest)->title;
                schema.nexusModId = (*manifest)->nexusModId;
                schema.dependencies = (*manifest)->dependencies;
                *manifest = &schema;
            } else {
                schema.title = plugin.title;
                schemas.push_back(&schema);
            }
            if (!schema.nexusModId) schema.nexusModId = plugin.nexusModId;
            schema.version = plugin.version;
            if (plugin.minimum) {
                stamped.front().dependencies.try_emplace(schema.id, DependencyRequirement{ plugin.minimum, true, plugin.nexusModId });
            }
        }
        return stamped;
    }

    std::vector<ModIssue> DependencyIssues(std::span<const ModSchema* const> schemas, std::span<const SettingsLoadError> errors)
    {
        struct Consumer
        {
            std::string name;
            DependencyRequirement requirement;
        };
        std::unordered_map<std::string_view, const ModSchema*> byId;
        byId.reserve(schemas.size());
        std::map<std::string, std::vector<Consumer>> consumers;
        for (const auto* schema : schemas) {
            byId.emplace(schema->id, schema);
            for (const auto& [id, requirement] : schema->dependencies) {
                consumers[id].push_back({ DisplayName(*schema), requirement });
            }
        }
        // Mods whose own settings file failed to load: installed, but with no manifest to compare.
        std::set<std::string, std::less<>> broken;
        for (const auto& error : errors) {
            if (!error.schema) continue;
            const auto name = error.file.filename().u8string();
            const std::string file(reinterpret_cast<const char*>(name.data()), name.size());
            const auto stem = error.file.stem().u8string();
            broken.insert(FoldAscii({ reinterpret_cast<const char*>(stem.data()), stem.size() }));
            for (const auto& [id, requirement] : error.dependencies) {
                consumers[id].push_back({ file, requirement });
            }
        }

        std::vector<ModIssue> issues;
        for (const auto& [id, wanted] : consumers) {
            const auto found = byId.find(id);
            const auto* provider = found != byId.end() ? found->second : nullptr;
            // An unversioned manifest cannot be compared, so stay quiet rather than guess.
            if (provider && !provider->version) continue;
            // A provider that failed to load is not missing; its schema failure is already reported.
            if (!provider && broken.contains(id)) continue;
            std::optional<SettingsVersion> highest; // Empty while every unmet consumer accepts any version.
            std::vector<std::string> affected;
            // The provider's own page wins; otherwise the first consumer that names one.
            std::uint32_t nexusModId = provider ? provider->nexusModId : 0;
            for (const auto& [consumer, requirement] : wanted) {
                if (!nexusModId) nexusModId = requirement.nexusModId;
                const bool satisfied = provider ? !requirement.minimum || *requirement.minimum <= *provider->version : requirement.optional;
                if (satisfied) continue;
                if (requirement.minimum) highest = std::max(highest.value_or(*requirement.minimum), *requirement.minimum);
                affected.push_back(consumer);
            }
            if (affected.empty()) continue;
            const auto name = provider ? DisplayName(*provider) : id;
            const auto required = highest ? highest->String() : std::string();
            issues.push_back({
                .modId = "osfsettings",
                .id = "dependency:" + id,
                .severity = IssueSeverity::Warning,
                .title = tr(provider ? "issues.dependencyUpdate" : "issues.dependencyMissing", {{ "mod", name }}),
                .impact = tr(provider ? "issues.dependencyUpdateImpact" : "issues.dependencyMissingImpact", {{ "mod", name }}),
                .nextSteps = tr(provider ? "issues.dependencyUpdateSteps" : highest ? "issues.dependencyMissingSteps" : "issues.dependencyMissingStepsAny",
                    {{ "mod", name }, { "version", required }}),
                .nexusModId = nexusModId,
                .reason = provider ? "" : tr("issues.dependencyMissingReason", {{ "mod", id }}),
                .note = tr("issues.dependencyNote"),
                .affectedMods = std::move(affected),
                .installedVersion = provider ? provider->version->String() : "",
                .requiredVersion = required
            });
        }
        return issues;
    }

    std::vector<ModIssue> DependencyIssues(std::span<const ModSettings> settings, std::span<const SettingsLoadError> errors)
    {
        std::vector<const ModSchema*> schemas;
        schemas.reserve(settings.size());
        for (const auto& mod : settings) schemas.push_back(&mod.schema);
        return DependencyIssues(schemas, errors);
    }

    std::vector<ModIssue> ExtensionIssues(std::span<const ModSchema* const> schemas)
    {
        std::unordered_map<std::string_view, const ModSchema*> byId;
        byId.reserve(schemas.size());
        for (const auto* schema : schemas) byId.emplace(schema->id, schema);
        std::vector<ModIssue> issues;
        for (const auto* item : schemas) {
            const auto& schema = *item;
            if (schema.extends.empty() || schema.page != schema.id) continue;
            const auto found = byId.find(schema.extends);
            // A missing host is already reported as a dependency, and a hidden host has no page to join.
            // Any other host left this mod on its own page because the host itself extends another installed mod.
            if (found == byId.end() || found->second->hidden) continue;
            const auto& host = *found->second;
            const auto name = DisplayName(schema);
            issues.push_back({
                .modId = "osfsettings",
                .id = "extension:" + schema.id,
                .severity = IssueSeverity::Warning,
                .title = tr("issues.extensionUnresolved", {{ "mod", name }}),
                .impact = tr("issues.extensionUnresolvedImpact", {{ "host", DisplayName(host) }}),
                .nextSteps = tr("issues.extensionUnresolvedSteps", {{ "mod", name }}),
                .nexusModId = schema.nexusModId,
                .reason = tr("issues.extensionUnresolvedReason", {{ "mod", schema.id }, { "host", host.id }}),
                .note = tr("issues.dependencyNote"),
                .affectedMods = { name }
            });
        }
        return issues;
    }

    std::vector<ModIssue> ExtensionIssues(std::span<const ModSettings> settings)
    {
        std::vector<const ModSchema*> schemas;
        schemas.reserve(settings.size());
        for (const auto& mod : settings) schemas.push_back(&mod.schema);
        return ExtensionIssues(schemas);
    }
}
