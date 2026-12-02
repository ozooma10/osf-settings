#include "Values.h"

namespace OSFSettings::Papyrus
{
    namespace
    {
        // Papyrus interns identifiers without case sensitivity. Resolve only unique names, reading the stored record in place.
        std::expected<const SettingDefinition*, SettingsError> FindUnique(const ModSettings* item, std::string_view keyId)
        {
            if (!item) return std::unexpected(SettingsError::UnknownMod);
            const SettingDefinition* found{};
            for (const auto& group : item->schema.groups) {
                for (const auto& control : group.controls) {
                    const auto* setting = std::get_if<SettingDefinition>(&control);
                    if (!setting || FoldAscii(setting->key) != keyId) continue;
                    if (found) return std::unexpected(SettingsError::InvalidArgument);
                    found = setting;
                }
            }
            if (!found) return std::unexpected(SettingsError::UnknownSetting);
            return found;
        }
    }

    std::expected<SettingValue, SettingsError> Values::Lookup(std::string_view mod, std::string_view key) const
    {
        if (!m_service.IsReady()) return std::unexpected(SettingsError::NotReady);
        const auto keyId = FoldAscii(key);
        return m_service.Inspect(FoldAscii(mod), [&](const ModSettings* item) -> std::expected<SettingValue, SettingsError> {
            const auto found = FindUnique(item, keyId);
            if (!found) return std::unexpected(found.error());
            auto value = item->GetValue((*found)->key);
            if (!value) return std::unexpected(SettingsError::UnknownSetting);
            return std::move(*value);
        });
    }

    Values::Resolved Values::Resolve(std::string_view mod, std::string_view key, SettingValue* value) const
    {
        if (!m_service.IsReady()) return std::unexpected(SettingsError::NotReady);
        const auto keyId = FoldAscii(key);
        return m_service.Inspect(FoldAscii(mod), [&](const ModSettings* item) -> Resolved {
            const auto resolved = FindUnique(item, keyId);
            if (!resolved) return std::unexpected(resolved.error());
            const auto* found = *resolved;
            if (auto* option = value ? std::get_if<EnumValue>(value) : nullptr) {
                if (const auto* definition = std::get_if<EnumDefinition>(&found->definition)) {
                    const auto id = FoldAscii(option->value);
                    const EnumOption* match{};
                    for (const auto& candidate : definition->options) {
                        if (FoldAscii(candidate.value) != id) continue;
                        if (match) return std::unexpected(SettingsError::InvalidArgument);
                        match = &candidate;
                    }
                    if (!match) return std::unexpected(SettingsError::InvalidValue);
                    option->value = match->value;
                }
            }
            return std::pair{ item->schema.id, found->key };
        });
    }

    const char* ErrorName(SettingsError error) noexcept
    {
        switch (error) {
        case SettingsError::None: return "Ok";
        case SettingsError::NotReady: return "NotReady";
        case SettingsError::InvalidArgument: return "InvalidArgument";
        case SettingsError::UnknownMod: return "UnknownMod";
        case SettingsError::UnknownSetting: return "UnknownSetting";
        case SettingsError::TypeMismatch: return "TypeMismatch";
        case SettingsError::InvalidValue: return "InvalidValue";
        case SettingsError::SaveFailed: return "SaveFailed";
        case SettingsError::UnknownSubscription: return "UnknownSubscription";
        case SettingsError::UnknownHotkey: return "UnknownHotkey";
        case SettingsError::Unavailable: return "Unavailable";
        default: return "InternalError";
        }
    }

    bool Report(std::string_view function, std::string_view mod, std::string_view key, SettingsError error)
    {
        if (error == SettingsError::None) return true;
        REX::WARN("Papyrus {}({}/{}): {}", function, mod, key, ErrorName(error));
        return false;
    }
}
