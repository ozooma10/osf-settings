#pragma once

#include "SettingsSchema.h"

#include <iosfwd>
#include <optional>
#include <string_view>
#include <nlohmann/json_fwd.hpp>

namespace OSFSettings::SettingsJson
{
    std::optional<std::int64_t> DecodeInteger(const nlohmann::json& value);
    std::optional<double> DecodeFloat(const nlohmann::json& value);
    std::optional<SettingValue> DecodeValue(const nlohmann::json& value, const SettingDefinition& setting);
    // modId is the source filename stem; an optional legacy root id must match it.
    // Optional metadata output is cleared first and retained if later control/format validation fails.
    std::optional<ModSchema> ParseSchema(const nlohmann::ordered_json& document, std::string_view modId, std::string& error, DependencyVersions* dependencies = nullptr);
    // Parse source directly to preserve group order and reject duplicate group names.
    std::optional<ModSchema> ParseSchema(std::istream& input, std::string_view modId, std::string& error, DependencyVersions* dependencies = nullptr);
    // Rebind external predicates after page resolution and each provider change.
    void ResolveConditions(std::span<ModSchema* const> schemas);
    // Keys store their key code and enums their value. Throws when a float is not finite.
    nlohmann::json EncodeValues(const SettingValues& values);
    // Return only valid saved entries; missing settings inherit schema defaults.
    SettingValues LoadValues(const std::filesystem::path& path, const ModSchema& schema, const SettingKeyIndex& keys, std::vector<SettingsLoadError>& errors);
    bool SaveValues(const std::filesystem::path& path, const SettingValues& values, std::string& error);
}
