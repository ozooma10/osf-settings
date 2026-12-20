#pragma once

#include "SettingsJson.h"

#include <stdexcept>

namespace OSFSettings::SettingsJson
{
    template <class... Text>
    void Require(bool condition, const Text&... parts)
    {
        if (condition) return;
        std::string message;
        (message.append(parts), ...);
        throw std::runtime_error(message);
    }

    std::string RequiredText(const nlohmann::ordered_json& object, const char* key);
    std::optional<SettingValue> DecodeDefault(const nlohmann::ordered_json& value, const SettingDefinition& setting);
    void ParseConditions(ModSchema& mod, const nlohmann::ordered_json& document,
        std::span<const nlohmann::ordered_json* const> controls);
}
