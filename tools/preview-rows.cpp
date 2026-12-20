#include "SFSE/Impl/PCH.h"
#include "OfflineKeyboard.h"
#include "Menu/SettingRow.h"
#include "Settings/SettingsJson.h"
#include "Settings/ThemeStore.h"

#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

int wmain(int argc, wchar_t** argv)
{
    try {
        if (argc == 4 && std::wstring_view(argv[1]) == L"--themes") {
            OSFSettings::ThemeStore themes;
            themes.Load(argv[2], argv[3]);
            nlohmann::json catalog = nlohmann::json::array();
            for (const auto& theme : themes.Installed()) {
                nlohmann::json colors = theme.colors;
                if (theme.badges) colors["badges"] = *theme.badges;
                catalog.push_back({{"id", theme.id}, {"name", theme.name}, {"colors", std::move(colors)}});
            }
            for (const auto& [file, message] : themes.Errors()) std::cerr << file << ": " << message << '\n';
            std::cout << catalog.dump() << '\n';
            return 0;
        }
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
        OSFSettings::SettingsJson::ResolveConditions(mutableSchemas);
        const std::vector<const OSFSettings::ModSchema*> schemas(mutableSchemas.begin(), mutableSchemas.end());
        for (const auto* schema : schemas) {
            for (const auto& warning : schema->conditionWarnings) std::cerr << schema->id << ": " << warning << '\n';
            if (!schema->hidden) output["titles"][schema->id] = schema->title;
        }
        const auto encodeConditions = [](const OSFSettings::Conditions& conditions) -> nlohmann::json {
            nlohmann::json list = nlohmann::json::array();
            for (const auto& cond : conditions) {
                nlohmann::json values = nlohmann::json::array();
                for (const auto& expected : cond.values) {
                    OSFSettings::VisitRowValue(expected, [&](OSFSettings::RowValue field) {
                        std::visit([&](const auto& value) { values.push_back(value); }, field);
                    });
                }
                nlohmann::json item{ { "values", std::move(values) } };
                OSFSettings::VisitConditionFields(cond, [&](const char* name, OSFSettings::RowValue field) {
                    std::visit([&](const auto& value) { item[name] = value; }, field);
                });
                list.push_back(std::move(item));
            }
            return list;
        };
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
                    if (!group.visibleWhen.empty()) row["groupVisibleWhen"] = encodeConditions(group.visibleWhen);
                    std::visit([&](const auto& definition) {
                        if (!definition.visibleWhen.empty()) row["visibleWhen"] = encodeConditions(definition.visibleWhen);
                        if (!definition.enabledWhen.empty()) row["enabledWhen"] = encodeConditions(definition.enabledWhen);
                        if (!definition.disabledHint.empty()) row["disabledHint"] = definition.disabledHint;
                    }, control);
                    if (const auto* setting = std::get_if<OSFSettings::SettingDefinition>(&control)) {
                        row["key"] = setting->key;
                        row["title"] = setting->label;
                        row["hint"] = setting->hint;
                        const auto encodePreview = [](std::span<const OSFSettings::PreviewImage> images) -> nlohmann::json {
                            if (images.size() == 1 && images[0].label.empty()) return images[0].path;
                            nlohmann::json list = nlohmann::json::array();
                            for (const auto& image : images) {
                                nlohmann::json item{ { "path", image.path } };
                                if (!image.label.empty()) item["label"] = image.label;
                                list.push_back(std::move(item));
                            }
                            return list;
                        };
                        OSFSettings::VisitSettingRow(*setting, setting->DefaultValue(),
                            [&](const char* name, OSFSettings::RowValue field) {
                                std::visit([&](const auto& value) { row[name] = value; }, field);
                            },
                            [&](std::span<const OSFSettings::EnumOption> options) {
                                row["options"] = nlohmann::json::array();
                                for (const auto& option : options) {
                                    nlohmann::json entry{ { "value", option.value }, { "label", option.label } };
                                    if (!option.preview.empty()) entry["preview"] = encodePreview(option.preview);
                                    row["options"].push_back(std::move(entry));
                                }
                            },
                            [&](const char* name, std::span<const OSFSettings::PreviewImage> images) {
                                if (!images.empty()) row[name] = encodePreview(images);
                            });
                    } else {
                        const auto& action = std::get<OSFSettings::ActionDefinition>(control);
                        row.update({ { "key", action.id }, { "title", action.label }, { "hint", action.hint },
                            { "confirmation", action.confirmation }, { "type", "action" },
                            { "editable", true }, { "actionState", "Run" }, { "actionStatus", "ready" },
                            { "button", action.button.empty() ? "Run" : action.button }, { "message", "Ready." } });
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
