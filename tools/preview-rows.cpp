#include "SFSE/Impl/PCH.h"
#include "OfflineKeyboard.h"
#include "Menu/SettingRow.h"
#include "Settings/SettingsJson.h"

#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

int wmain(int argc, wchar_t** argv)
{
    try {
        if (argc < 3) throw std::runtime_error("Usage: osfsettings-preview-rows keyboard-table.utf16 schema.json [...]");
        LoadOfflineKeyboardTable(argv[1]);

        nlohmann::json output{ { "rows", nlohmann::json::array() }, { "titles", nlohmann::json::object() } };
        std::vector<OSFSettings::ModSchema> loaded;
        for (int index = 2; index < argc; ++index) {
            const std::filesystem::path path(argv[index]);
            std::ifstream input(path);
            if (!input) throw std::runtime_error("Cannot open schema: " + path.string());
            std::string error;
            auto schema = OSFSettings::SettingsJson::ParseSchema(input, path.stem().string(), error);
            if (!schema) throw std::runtime_error(path.string() + ": " + error);
            loaded.push_back(std::move(*schema));
        }
        // The exporter sees every schema at once, so it resolves pages the way the store does.
        std::vector<OSFSettings::ModSchema*> mutableSchemas;
        mutableSchemas.reserve(loaded.size());
        for (auto& schema : loaded) mutableSchemas.push_back(&schema);
        OSFSettings::ResolvePages(mutableSchemas);
        const std::vector<const OSFSettings::ModSchema*> schemas(mutableSchemas.begin(), mutableSchemas.end());
        for (const auto* schema : schemas) {
            if (!schema->hidden) output["titles"][schema->id] = schema->title;
        }
        for (const auto& heading : OSFSettings::BuildPageGroups(schemas)) {
            for (const auto& contribution : heading.contributions) {
                const auto* schema = schemas[contribution.modIndex];
                const auto& group = *contribution.group;
                for (const auto& control : group.controls) {
                    nlohmann::json row{
                        { "mod", schema->id }, { "modTitle", schema->title }, { "modDescription", schema->description },
                        { "page", heading.page->id }, { "pageTitle", heading.page->title },
                        { "group", group.id }, { "groupTitle", heading.label }, { "groupSource", heading.source }
                    };
                    if (const auto* setting = std::get_if<OSFSettings::SettingDefinition>(&control)) {
                        row["key"] = setting->key;
                        row["title"] = setting->label;
                        row["hint"] = setting->hint;
                        const auto presentation = OSFSettings::MakeSettingRow(*setting, setting->DefaultValue());
                        for (const auto& [name, field] : presentation.fields)
                            std::visit([&](const auto& value) { row[name] = value; }, field);
                        if (!presentation.options.empty()) {
                            row["options"] = nlohmann::json::array();
                            for (const auto& option : presentation.options)
                                row["options"].push_back({ { "value", option.value }, { "label", option.label } });
                        }
                    } else {
                        const auto& action = std::get<OSFSettings::ActionDefinition>(control);
                        row.update({ { "key", action.id }, { "title", action.label }, { "hint", action.hint },
                            { "confirmation", action.confirmation }, { "type", "action" },
                            { "editable", true }, { "actionState", "Run" }, { "message", "Ready." } });
                    }
                    output["rows"].push_back(std::move(row));
                }
            }
        }
        std::cout << output.dump() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
