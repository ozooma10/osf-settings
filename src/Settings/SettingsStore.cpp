#include "SettingsStore.h"
#include "SettingsJson.h"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <utility>

namespace OSFSettings
{
    void SettingsStore::LoadAll(const std::filesystem::path& schemaDir, const std::filesystem::path& valuesDir)
    {
        m_records.clear();
        m_mods.clear();
        m_providers.clear();
        m_loadErrors.clear();
        m_valuesDir = valuesDir;

        std::error_code error;
        if (!std::filesystem::is_directory(schemaDir, error)) {
            m_loadErrors.push_back({ schemaDir, error ? error.message() : "schema directory is missing or is not a directory", true });
            return;
        }

        std::vector<std::filesystem::path> files;
        for (std::filesystem::directory_iterator it(schemaDir, error), end; it != end && !error; it.increment(error)) {
            std::error_code entryError;
            if (it->is_regular_file(entryError) && it->path().extension() == ".json") {
                files.push_back(it->path());
            }
            if (entryError) m_loadErrors.push_back({ it->path(), entryError.message(), true });
        }
        if (error) m_loadErrors.push_back({ schemaDir, error.message(), true });
        std::ranges::sort(files);

        for (const auto& path : files) {
            std::ifstream input(path);
            if (!input) {
                m_loadErrors.push_back({ path, "cannot open schema file", true });
                continue;
            }
            std::string message;
            DependencyVersions dependencies;
            auto schema = SettingsJson::ParseSchema(input, path.stem().string(), message, &dependencies);
            if (!schema) {
                m_loadErrors.push_back({ path, std::move(message), true, std::move(dependencies) });
                continue;
            }

            auto& record = m_records.try_emplace(schema->id).first->second;
            record.position = m_mods.size();
            auto& mod = m_mods.emplace_back(ModSettings{ std::move(*schema), {} });
            record.keys.Build(mod.schema);
            mod.values = SettingsJson::LoadValues(m_valuesDir / (mod.schema.id + ".json"), mod.schema, record.keys, m_loadErrors);
        }
        ResolveSchemas();
    }

    void SettingsStore::ResolveSchemas()
    {
        std::vector<ModSchema*> schemas;
        schemas.reserve(m_mods.size());
        for (auto& mod : m_mods) schemas.push_back(&mod.schema);
        OSFSettings::ResolvePages(schemas);
        SettingsJson::ResolveConditions(schemas);
    }

    std::optional<SettingValue> SettingsStore::GetValue(std::string_view mod, std::string_view key) const
    {
        const auto setting = Lookup(mod, key);
        return setting ? std::optional{ setting->Value() } : std::nullopt;
    }

    const ModSettings* SettingsStore::FindMod(std::string_view mod) const
    {
        const auto found = m_records.find(mod);
        return found != m_records.end() ? &m_mods[found->second.position] : nullptr;
    }

    std::expected<SettingsStore::Setting, SettingsStore::Error> SettingsStore::Lookup(std::string_view mod, std::string_view key, bool folded) const
    {
        const auto found = m_records.find(mod);
        if (found == m_records.end()) return std::unexpected(Error::UnknownMod);
        const auto& record = found->second;
        bool ambiguous{};
        const auto& stored = m_mods[record.position];
        const auto* setting = folded ? record.keys.FindFolded(stored.schema, key, ambiguous) : record.keys.Find(stored.schema, key);
        if (!setting) return std::unexpected(ambiguous ? Error::InvalidArgument : Error::UnknownSetting);
        return Setting{ stored, *setting };
    }

    SettingValue SettingsStore::Setting::Value() const
    {
        const auto current = mod.values.find(definition.key);
        return current == mod.values.end() ? definition.DefaultValue() : current->second;
    }

    SettingsStore::Error SettingsStore::RegisterProvider(ModSettings mod, Save save, std::uint64_t& registration)
    {
        auto record = m_records.find(mod.schema.id);
        const auto owner = m_providers.find(mod.schema.id);
        if (record != m_records.end()) {
            if (owner == m_providers.end() || !registration || owner->second.token != registration) return Error::AlreadyRegistered;
            auto& existing = m_mods[record->second.position];
            // Registered schemas have unique setting keys. Walk the definitions
            // once instead of searching the entire schema for each incoming value.
            for (const auto& group : mod.schema.groups) for (const auto& control : group.controls) {
                const auto* setting = std::get_if<SettingDefinition>(&control);
                if (!setting) continue;
                const auto value = mod.values.find(setting->key);
                if (value == mod.values.end()) continue;
                const auto old = existing.values.find(setting->key);
                if (old != existing.values.end() && IsValidValue(*setting, old->second)) value->second = old->second;
            }
            existing = std::move(mod);
            owner->second.save = std::move(save);
        } else {
            if (registration || !m_nextProvider) return Error::InvalidArgument;
            registration = m_nextProvider++;
            m_providers.emplace(mod.schema.id, Provider{ registration, std::move(save) });
            record = m_records.try_emplace(mod.schema.id).first;
            record->second.position = m_mods.size();
            m_mods.push_back(std::move(mod));
        }
        record->second.keys.Build(m_mods[record->second.position].schema);
        // A provider can host a page or supply values for another schema's conditions.
        ResolveSchemas();
        return Error::None;
    }

    std::optional<std::string> SettingsStore::UnregisterProvider(std::uint64_t registration)
    {
        const auto found = std::ranges::find_if(m_providers, [registration](const auto& entry) { return entry.second.token == registration; });
        if (found == m_providers.end()) return std::nullopt;
        const auto id = found->first;
        const auto index = m_records.at(id).position;
        m_records.erase(id);
        m_mods.erase(m_mods.begin() + index);
        for (auto i = index; i < m_mods.size(); ++i) m_records.at(m_mods[i].schema.id).position = i;
        m_providers.erase(found);
        ResolveSchemas();
        return id;
    }

    SettingsStore::SavedEdit SettingsStore::SaveEdit(const Record& record, std::optional<std::string_view> key, std::optional<SettingValue> value) const
    {
        const auto& mod = m_mods[record.position];
        const auto provider = m_providers.find(mod.schema.id);
        SettingValues proposed;
        bool changed{};
        bool affectsBindings = !key;
        if (key) {
            const auto* setting = record.keys.Find(mod.schema, *key);
            if (!setting) return { { "unknown setting key", Error::UnknownSetting } };
            affectsBindings = std::holds_alternative<KeyDefinition>(setting->definition);
            const auto saved = mod.values.find(*key);
            if (!value && provider == m_providers.end()) {
                if (saved == mod.values.end()) return {};
                changed = saved->second != setting->DefaultValue();
                proposed = mod.values;
                proposed.erase(setting->key);
            } else {
                if (!value) value = setting->DefaultValue();
                const auto current = Setting{ mod, *setting }.Value();
                if (current.index() != value->index()) return { { "value does not match the setting's type", Error::TypeMismatch } };
                if (!IsValidValue(*setting, *value)) return { { "value does not match the setting's type or validation rules", Error::InvalidValue } };
                if (current == *value) return {};
                proposed = mod.values;
                proposed.insert_or_assign(setting->key, std::move(*value));
                changed = true;
            }
        } else {
            if (mod.values.empty() && provider == m_providers.end()) return {};
            if (provider != m_providers.end()) {
                proposed = mod.schema.DefaultValues();
                if (proposed == mod.values) return {};
            }
            changed = std::ranges::any_of(mod.values, [&](const auto& saved) {
                const auto* setting = record.keys.Find(mod.schema, saved.first);
                return !setting || saved.second != setting->DefaultValue();
            });
        }
        std::string error;
        const bool saved = provider != m_providers.end() ? provider->second.save(proposed) :
            SettingsJson::SaveValues(m_valuesDir / (mod.schema.id + ".json"), proposed, error);
        if (!saved) {
            if (error.empty()) error = "settings provider could not save " + mod.schema.id;
            return { { std::move(error), Error::SaveFailed } };
        }
        return { { {}, Error::None, changed }, std::move(proposed), affectsBindings };
    }

    SettingsStore::SavedBatch SettingsStore::SaveBatch(const Record& record, const nlohmann::json& incoming) const
    {
        SavedBatch output;
        if (!incoming.is_object()) return output;
        const auto& mod = m_mods[record.position];
        const auto provider = m_providers.find(mod.schema.id);
        std::optional<SettingValues> proposed;
        for (const auto& [key, raw] : incoming.items()) {
            const auto* setting = record.keys.Find(mod.schema, key);
            if (!setting) {
                ++output.result.skipped;
                continue;
            }
            const auto decoded = SettingsJson::DecodeValue(raw, *setting);
            if (!decoded || !IsValidValue(*setting, *decoded)) {
                ++output.result.skipped;
                continue;
            }
            const auto current = Setting{ mod, *setting }.Value();
            if (current == *decoded) {
                ++output.result.unchanged;
                continue;
            }
            if (!proposed) proposed = mod.values;
            proposed->insert_or_assign(setting->key, *decoded);
            output.changedKeys.push_back(setting->key);
            ++output.result.applied;
            if (std::holds_alternative<KeyDefinition>(setting->definition)) {
                output.affectsBindings = true;
            }
        }
        if (!proposed) return output;

        std::string error;
        bool saved{};
        try {
            saved = provider != m_providers.end() ? provider->second.save(*proposed) :
                SettingsJson::SaveValues(m_valuesDir / (mod.schema.id + ".json"), *proposed, error);
        } catch (const std::exception& ex) {
            error = ex.what();
            saved = false;
        }
        if (!saved) {
            output.result.saveFailed = true;
            output.result.applied = 0;
            output.changedKeys.clear();
            output.result.error = error.empty() ? "settings provider could not save " + mod.schema.id : std::move(error);
            return output;
        }
        output.values = std::move(proposed);
        return output;
    }

    SettingsStore::SetResult SettingsStore::Edit(std::string_view mod, std::optional<std::string_view> key, std::optional<SettingValue> value)
    {
        const auto found = m_records.find(mod);
        if (found == m_records.end()) return { "unknown mod id", Error::UnknownMod };
        auto edit = SaveEdit(found->second, key, std::move(value));
        if (edit.values) m_mods[found->second.position].values.swap(*edit.values);
        return std::move(edit.result);
    }

    SettingsStore::SetResult SettingsStore::Set(std::string_view mod, std::string_view key, SettingValue value)
    {
        return Edit(mod, key, std::move(value));
    }

    SettingsStore::SetResult SettingsStore::Reset(std::string_view mod, std::string_view key)
    {
        return Edit(mod, key, std::nullopt);
    }

    SettingsStore::SetResult SettingsStore::ResetMod(std::string_view mod)
    {
        return Edit(mod, std::nullopt, std::nullopt);
    }
}
