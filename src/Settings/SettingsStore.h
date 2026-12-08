#pragma once

#include "SettingsSchema.h"
#include "SettingsError.h"

#include <filesystem>
#include <optional>
#include <functional>
#include <expected>
#include <memory>
#include <mutex>
#include <nlohmann/json_fwd.hpp>

namespace OSFSettings
{
    class SettingsStore
    {
    public:
        using Error = SettingsError;

        struct SetResult
        {
            bool ok() const { return code == Error::None; }
            std::string error;
            Error code{};
            bool changed{}; // Effective value changed; removing an equal saved default is silent.
        };

        void LoadAll(const std::filesystem::path& schemaDir, const std::filesystem::path& valuesDir);
        std::optional<SettingValue> GetValue(std::string_view mod, std::string_view key) const;
        struct Setting
        {
            const ModSettings& mod;
            const SettingDefinition& definition;
            SettingValue Value() const;
        };
        std::expected<Setting, Error> Lookup(std::string_view mod, std::string_view key, bool folded = false) const;
        SetResult Set(std::string_view mod, std::string_view key, SettingValue value);
        SetResult Reset(std::string_view mod, std::string_view key);
        SetResult ResetMod(std::string_view mod);
        const ModSettings* FindMod(std::string_view mod) const;
        using Save = std::function<bool(const SettingValues&)>;
        Error RegisterProvider(ModSettings mod, Save save, std::uint64_t& registration);
        std::optional<std::string> UnregisterProvider(std::uint64_t registration);

        // Borrowed records with sparse file-backed values; use GetValue for defaults.
        // Valid until the next LoadAll or provider registration change.
        // Set replaces a values map, so do not retain references to its entries.
        const std::vector<ModSettings>& Mods() const { return m_mods; }
        const std::vector<SettingsLoadError>& LoadErrors() const { return m_loadErrors; }

    private:
        friend class SettingsService;
        struct Record
        {
            std::size_t position{};
            SettingKeyIndex keys;
            std::mutex writer;
            std::shared_ptr<const SettingValues> resolved; // Complete effective values mirrored into SettingsService snapshots.
        };
        std::map<std::string, Record, std::less<>> m_records;
        struct SavedEdit
        {
            SetResult result;
            std::optional<SettingValues> values; // Present only after a successful change to persistence.
            bool affectsBindings{}; // Set for key controls and whole-mod edits.
        };
        struct BatchApplyResult
        {
            std::size_t applied{};
            std::size_t unchanged{};
            std::size_t skipped{};
            bool saveFailed{};
            std::string error;
        };
        struct SavedBatch
        {
            BatchApplyResult result;
            std::optional<SettingValues> values; // Present only after a successful change to persistence.
            std::vector<std::string> changedKeys;
            bool affectsBindings{};
        };
        // Caller pins the registry and serializes writers of this mod until publication.
        SavedEdit SaveEdit(const Record& record, std::optional<std::string_view> key, std::optional<SettingValue> value) const;
        SavedBatch SaveBatch(const Record& record, const nlohmann::json& incoming) const;
        SetResult Edit(std::string_view mod, std::optional<std::string_view> key, std::optional<SettingValue> value);
        // Points every schema's page at the mod that owns the page its controls appear on.
        void ResolvePages();
        std::vector<ModSettings> m_mods;
        std::vector<SettingsLoadError> m_loadErrors;
        std::filesystem::path m_valuesDir;
        struct Provider { std::uint64_t token; Save save; };
        std::map<std::string, Provider, std::less<>> m_providers;
        std::uint64_t m_nextProvider{ 1 };
    };
}
