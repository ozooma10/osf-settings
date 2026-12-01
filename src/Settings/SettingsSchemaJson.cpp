#include "SettingsJson.h"
#include "Input/KeyNames.h"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>
#include <nlohmann/json.hpp>

namespace OSFSettings::SettingsJson
{
    namespace
    {
        void Require(bool condition, const std::string& message)
        {
            if (!condition) throw std::runtime_error(message);
        }

        std::string RequiredText(const nlohmann::ordered_json& object, const char* key)
        {
            const auto field = object.find(key);
            Require(field != object.end() && field->is_string(), std::string(key) + " must be a string");
            auto value = field->get<std::string>();
            Require(!value.empty(), std::string(key) + " must not be empty");
            return value;
        }

        std::optional<std::int64_t> ReadInteger(const nlohmann::ordered_json& object, const char* key)
        {
            const auto field = object.find(key);
            if (field == object.end()) return std::nullopt;
            const auto value = DecodeInteger(*field);
            Require(value.has_value(), std::string(key) + " must be a signed 64-bit integer");
            return value;
        }

        std::optional<double> ReadFloat(const nlohmann::ordered_json& object, const char* key)
        {
            const auto field = object.find(key);
            if (field == object.end()) return std::nullopt;
            const auto value = DecodeFloat(*field);
            Require(value.has_value(), std::string(key) + " must be a finite number");
            return value;
        }

        std::string OptionalText(const nlohmann::ordered_json& object, const char* key, const std::string& fallback = {})
        {
            const auto field = object.find(key);
            if (field == object.end()) return fallback;
            Require(field->is_string(), std::string(key) + " must be a string");
            return field->get<std::string>();
        }

        SettingsVersion ReadVersion(const nlohmann::ordered_json& value, const std::string& name)
        {
            Require(value.is_string(), name + " must be a major.minor.patch string");
            const auto version = SettingsVersion::Parse(value.get_ref<const std::string&>());
            Require(version.has_value(), name + " must be major.minor.patch (each component 0-65535, no leading zeros or suffixes)");
            return *version;
        }

        DependencyVersions ReadDependencies(const nlohmann::ordered_json& document)
        {
            DependencyVersions result;
            if (const auto dependencies = document.find("dependencies"); dependencies != document.end()) {
                Require(dependencies->is_object(), "dependencies must be an object mapping settings mod ids to minimum versions");
                for (const auto& [id, minimum] : dependencies->items()) {
                    Require(IsValidModId(id) && id != "internal", "dependency must name a settings mod id: " + id);
                    result.emplace(id, DependencyRequirement{ ReadVersion(minimum, "dependency " + id) });
                }
            }
            return result;
        }

        std::optional<SettingValue> DecodeDefault(const nlohmann::ordered_json& value, const SettingDefinition& setting)
        {
            if (std::holds_alternative<KeyDefinition>(setting.definition) && value.is_string()) {
                const auto code = KeyCodeFromName(value.get_ref<const std::string&>());
                if (!code) return std::nullopt;
                return KeyBinding{ *code };
            }
            return DecodeValue(value, setting);
        }
    }

    std::optional<ModSchema> ParseSchema(std::istream& input, std::string_view modId, std::string& error, DependencyVersions* dependencies)
    {
        error.clear();
        if (dependencies) dependencies->clear();
        try {
            std::set<std::string> groupNames;
            std::set<std::string> hotkeyIds;
            std::set<std::string> menuIds;
            std::set<std::string> optionValues;
            std::set<std::string> dependencyIds;
            bool inDependencies{};
            bool sawDependencies{};
            bool inGroups{};
            bool inHotkeys{};
            bool inMenus{};
            bool inOptions{};
            // Finish parsing valid JSON so dependency metadata survives duplicate control names too.
            std::string duplicateError;
            const auto unique = [&](bool inserted, std::string message) {
                if (!inserted && duplicateError.empty()) duplicateError = std::move(message);
            };
            const auto document = nlohmann::ordered_json::parse(input,
                [&](int depth, nlohmann::ordered_json::parse_event_t event, nlohmann::ordered_json& value) {
                    if (event == nlohmann::ordered_json::parse_event_t::key) {
                        if (depth == 1) {
                            inDependencies = value == "dependencies";
                            if (inDependencies) {
                                Require(!sawDependencies, "duplicate dependencies object");
                                sawDependencies = true;
                            }
                            inGroups = value == "groups";
                            inHotkeys = value == "hotkeys";
                            inMenus = value == "menus";
                        } else if (depth == 2 && inDependencies) {
                            const auto& id = value.get_ref<const std::string&>();
                            Require(dependencyIds.insert(id).second, "duplicate dependency id: " + id);
                        } else if (depth == 2 && inGroups) {
                            const auto& name = value.get_ref<const std::string&>();
                            unique(groupNames.insert(name).second, "duplicate group name: " + name);
                        } else if (depth == 2 && inHotkeys) {
                            const auto& id = value.get_ref<const std::string&>();
                            unique(hotkeyIds.insert(id).second, "duplicate hotkey id: " + id);
                        } else if (depth == 2 && inMenus) {
                            const auto& id = value.get_ref<const std::string&>();
                            unique(menuIds.insert(id).second, "duplicate menu id: " + id);
                        } else if (depth == 4 && inGroups) {
                            inOptions = value == "options";
                            if (inOptions) {
                                optionValues.clear();
                            }
                        } else if (depth == 5 && inGroups && inOptions) {
                            const auto& option = value.get_ref<const std::string&>();
                            unique(optionValues.insert(option).second, "duplicate option: " + option);
                        }
                    }
                    return true;
                });
            auto schema = ParseSchema(document, modId, error, dependencies);
            if (!duplicateError.empty()) {
                error = std::move(duplicateError);
                return std::nullopt;
            }
            return schema;
        } catch (const std::exception& exception) {
            error = exception.what();
            return std::nullopt;
        }
    }

    std::optional<ModSchema> ParseSchema(const nlohmann::ordered_json& document, std::string_view modId, std::string& error, DependencyVersions* dependencies)
    {
        error.clear();
        if (dependencies) dependencies->clear();
        try {
            Require(document.is_object(), "schema must be an object");
            ModSchema mod;
            mod.id = modId;
            Require(IsValidModId(mod.id), "mod id must use 1-128 lowercase ASCII letters, digits, dots, underscores, or hyphens and must not be a Windows device name");
            // Values share a folder with OSF Settings' internal.json.
            Require(mod.id != "internal", "mod id 'internal' is reserved");
            if (document.contains("id")) {
                Require(RequiredText(document, "id") == mod.id, "schema id must match the filename stem");
            }
            mod.page = mod.id; // Resolved against the other schemas once they have all loaded.
            if (const auto extends = document.find("extends"); extends != document.end()) {
                // A string names a required host; the object form can make the host optional.
                if (extends->is_object()) {
                    mod.extends = RequiredText(*extends, "mod");
                    if (const auto optional = extends->find("optional"); optional != extends->end()) {
                        Require(optional->is_boolean(), "extends optional must be a boolean");
                        mod.extendsOptional = optional->get<bool>();
                    }
                } else {
                    mod.extends = RequiredText(document, "extends");
                }
                Require(IsValidModId(mod.extends), "extends must name a settings mod id: " + mod.extends);
                Require(mod.extends != "internal", "extends must not name the reserved mod id 'internal'");
                Require(mod.extends != mod.id, "extends must not name the schema's own mod id");
            }
            mod.dependencies = ReadDependencies(document);
            if (mod.extendsOptional) {
                const auto host = mod.dependencies.find(mod.extends);
                if (host != mod.dependencies.end()) host->second.optional = true;
            } else if (!mod.extends.empty()) {
                mod.dependencies.try_emplace(mod.extends);
            }
            if (dependencies) *dependencies = mod.dependencies;
            Require(!document.contains("actions"), "top-level actions are no longer supported; move each action into a group with type: action and remove its group field");
            const auto version = document.find("schemaVersion");
            Require(version == document.end() || (version->is_number_integer() && *version == 1), "schemaVersion must be the integer 1 when present");
            mod.title = OptionalText(document, "title", mod.id);
            mod.description = OptionalText(document, "description");
            if (const auto release = document.find("version"); release != document.end()) {
                mod.version = ReadVersion(*release, "version");
            }
            const auto nexusModId = ReadInteger(document, "nexusModId").value_or(0);
            Require(nexusModId >= 0 && nexusModId <= UINT32_MAX, "nexusModId must be an unsigned 32-bit integer");
            mod.nexusModId = static_cast<std::uint32_t>(nexusModId);
            const auto groups = document.find("groups");
            Require(groups != document.end() && groups->is_object(), "groups must be an object");
            std::set<std::string> settingKeys;
            std::set<std::string> actionIds;
            for (const auto& [name, settings] : groups->items()) {
                Require(!name.empty(), "group name must not be empty");
                Require(name.find('\0') == std::string::npos, "group name must not contain NUL");
                SettingsGroup group;
                group.id = name;
                group.label = name;

                Require(settings.is_array(), "group controls must be an array: " + name);
                for (const auto& sourceSetting : settings) {
                    Require(sourceSetting.is_object(), "each control must be an object");
                    const auto type = RequiredText(sourceSetting, "type");
                    if (type == "action") {
                        ActionDefinition action;
                        action.id = RequiredText(sourceSetting, "id");
                        Require(action.id.size() <= 128 && IsValidIdentifier(action.id),
                            "action id must use 1-128 ASCII letters, digits, underscores, or hyphens");
                        Require(actionIds.insert(FoldAscii(action.id)).second, "duplicate action id: " + action.id);
                        action.label = RequiredText(sourceSetting, "label");
                        action.hint = OptionalText(sourceSetting, "hint");
                        action.confirmation = OptionalText(sourceSetting, "confirmation");
                        Require(IsValidString(action.label, 256) && IsValidString(action.hint, 4096) && IsValidString(action.confirmation, 4096),
                            "action text must be single-line UTF-8 (label: 256 bytes; hint/confirmation: 4096 bytes)");
                        if (sourceSetting.contains("confirmation")) Require(!action.confirmation.empty(), "confirmation must not be empty when present");
                        Require(!sourceSetting.contains("group"), "actions use their containing group; remove the group field");
                        Require(!sourceSetting.contains("key"), "actions use id, not a setting key");
                        Require(!sourceSetting.contains("default") && !sourceSetting.contains("value"), "actions do not have a default or value");
                        Require(!sourceSetting.contains("requires"), "actions do not have a restart requirement");
                        group.controls.emplace_back(std::move(action));
                        continue;
                    }
                    SettingDefinition setting;
                    setting.key = RequiredText(sourceSetting, "key");
                    Require(setting.key.find('\0') == std::string::npos, "setting key must not contain NUL");
                    Require(settingKeys.insert(FoldAscii(setting.key)).second, "duplicate setting key: " + setting.key);
                    Require(type == "bool" || type == "int" || type == "float" || type == "enum" || type == "key" || type == "string", "only types bool, int, float, enum, key, and string are supported: " + setting.key);
                    std::string defaultError = "default must be a boolean: ";
                    if (type == "string") {
                        defaultError = "default must be valid single-line UTF-8 within maxLength bytes: ";
                        StringDefinition definition;
                        const auto limit = ReadInteger(sourceSetting, "maxLength").value_or(StringDefinition::DefaultMaxLength);
                        Require(limit >= 1 && limit <= StringDefinition::MaxLength, "maxLength must be an integer from 1 to 4096 UTF-8 bytes: " + setting.key);
                        definition.maxLength = static_cast<std::uint32_t>(limit);
                        setting.definition = definition;
                    } else if (type == "int") {
                        defaultError = "default must be an integer within its bounds: ";
                        IntDefinition definition;
                        definition.minimum = ReadInteger(sourceSetting, "min");
                        definition.maximum = ReadInteger(sourceSetting, "max");
                        Require(!definition.minimum || !definition.maximum || *definition.minimum <= *definition.maximum, "min must not exceed max: " + setting.key);
                        setting.definition = definition;
                    } else if (type == "float") {
                        defaultError = "default must be a finite number within its bounds: ";
                        FloatDefinition definition;
                        definition.minimum = ReadFloat(sourceSetting, "min");
                        definition.maximum = ReadFloat(sourceSetting, "max");
                        definition.step = ReadFloat(sourceSetting, "step").value_or(0.1);
                        Require(definition.step > 0.0, "step must be positive: " + setting.key);
                        Require(!definition.minimum || !definition.maximum || *definition.minimum <= *definition.maximum, "min must not exceed max: " + setting.key);
                        setting.definition = definition;
                    } else if (type == "key") {
                        defaultError = "default must be a keyboard virtual-key integer or recognized key name (255/UNBOUND disallowed when allowUnbound is false): ";
                        KeyDefinition definition;
                        const auto mouse = sourceSetting.find("allowMouse");
                        Require(mouse == sourceSetting.end() || mouse->is_boolean(), "allowMouse must be a boolean: " + setting.key);
                        if (mouse != sourceSetting.end()) definition.allowMouse = mouse->get<bool>();
                        const auto unbound = sourceSetting.find("allowUnbound");
                        Require(unbound == sourceSetting.end() || unbound->is_boolean(), "allowUnbound must be a boolean: " + setting.key);
                        if (unbound != sourceSetting.end()) {
                            definition.allowUnbound = unbound->get<bool>();
                        }
                        setting.definition = definition;
                    } else if (type == "enum") {
                        defaultError = "default must be a string matching an option: ";
                        EnumDefinition definition;
                        const auto options = sourceSetting.find("options");
                        Require(options != sourceSetting.end() && (options->is_array() || options->is_object()) && !options->empty(), "options must be a non-empty array or object: " + setting.key);
                        Require(!sourceSetting.contains("optionLabels"), "optionLabels is no longer supported; use an options object: " + setting.key);
                        std::set<std::string> optionValues;
                        for (const auto& [key, value] : options->items()) {
                            EnumOption option;
                            if (options->is_object()) {
                                option.value = key;
                                Require(value.is_string(), "each option label must be a string: " + setting.key);
                                option.label = value.get<std::string>();
                            } else {
                                Require(value.is_string(), "each option must be a string: " + setting.key);
                                option.value = value.get<std::string>();
                            }
                            Require(option.value.find('\0') == std::string::npos, "option value must not contain NUL: " + setting.key);
                            Require(optionValues.insert(FoldAscii(option.value)).second, "duplicate option: " + setting.key + " / " + option.value);
                            if (option.label.empty()) option.label = option.value;
                            definition.options.push_back(std::move(option));
                        }
                        setting.definition = std::move(definition);
                    }
                    const auto value = sourceSetting.find("default");
                    const auto decoded = value != sourceSetting.end() ? DecodeDefault(*value, setting) : std::nullopt;
                    Require(decoded && IsValidValue(setting, *decoded), defaultError + setting.key);
                    std::visit([&](auto& definition) {
                        definition.defaultValue = std::get<decltype(definition.defaultValue)>(*decoded);
                    }, setting.definition);
                    setting.label = OptionalText(sourceSetting, "label", setting.key);
                    setting.hint = OptionalText(sourceSetting, "hint");
                    if (const auto requirement = sourceSetting.find("requires"); requirement != sourceSetting.end()) {
                        Require(requirement->is_string() && *requirement == "restart", "requires must be \"restart\" when present: " + setting.key);
                        setting.requiresRestart = true;
                    }
                    group.controls.emplace_back(std::move(setting));
                }
                mod.groups.push_back(std::move(group));
            }
            if (const auto hotkeys = document.find("hotkeys"); hotkeys != document.end()) {
                Require(hotkeys->is_object(), "hotkeys must be an object keyed by id");
                std::set<std::string> ids;
                for (const auto& [id, source] : hotkeys->items()) {
                    Require(source.is_object(), "each hotkey must be an object");
                    Require(!source.contains("id"), "hotkey id must be the object key: " + id);
                    HotkeyDefinition hotkey;
                    hotkey.id = id;
                    Require(!hotkey.id.empty(), "hotkey id must not be empty");
                    Require(IsValidIdentifier(hotkey.id), "hotkey id must use ASCII letters, digits, underscores, or hyphens");
                    Require(ids.insert(FoldAscii(hotkey.id)).second, "duplicate hotkey id: " + hotkey.id);
                    hotkey.label = RequiredText(source, "label");
                    Require(hotkey.label.find('\0') == std::string::npos, "hotkey label must not contain NUL");
                    if (source.contains("default")) {
                        hotkey.defaultKey = RequiredText(source, "default");
                        Require(hotkey.defaultKey->find('\0') == std::string::npos, "hotkey default must not contain NUL");
                    }
                    if (source.contains("menu")) {
                        hotkey.menu = RequiredText(source, "menu");
                        Require(hotkey.menu->find('\0') == std::string::npos, "hotkey menu must not contain NUL");
                    }
                    if (source.contains("group")) {
                        hotkey.group = RequiredText(source, "group");
                        Require(groups->contains(hotkey.group), "unknown hotkey group: " + hotkey.group);
                    } else {
                        hotkey.group = mod.groups.empty() ? "General" : mod.groups.front().id;
                    }
                    mod.hotkeys.push_back(std::move(hotkey));
                }
            }
            if (const auto contextual = document.find("contextualHotkeys"); contextual != document.end()) {
                Require(contextual->is_object(), "contextualHotkeys must map action IDs to key settings");
                std::map<std::string, std::string> alternates;
                std::set<std::string> ids;
                for (const auto& hotkey : mod.hotkeys) ids.insert(FoldAscii(hotkey.id));
                for (const auto& [id, source] : contextual->items()) {
                    Require(ids.insert(FoldAscii(id)).second, "duplicate hotkey id: " + id);
                    if (!source.contains("alternateOf")) continue;
                    const auto owner = RequiredText(source, "alternateOf");
                    Require(contextual->contains(owner) && !contextual->at(owner).contains("alternateOf"),
                        "alternateOf must name a primary contextual action: " + id);
                    Require(alternates.emplace(owner, RequiredText(source, "key")).second, "multiple alternate slots: " + owner);
                }
                for (const auto& [id, source] : contextual->items()) {
                    Require(IsValidIdentifier(id) && (source.is_string() || source.is_object()), "invalid contextual hotkey declaration: " + id);
                    const auto key = source.is_string() ? source.get<std::string>() : RequiredText(source, "key");
                    const auto action = OptionalText(source, "alternateOf", id);
                    const bool alternate = action != id;
                    const auto contextLabel = OptionalText(contextual->at(action), "context");
                    Require(IsValidString(contextLabel, 256), "context must be single-line UTF-8 within 256 bytes: " + action);
                    const auto padDefault = ReadInteger(source, "gamepadDefault").value_or(KeyBinding::Unbound);
                    Require(padDefault == KeyBinding::Unbound ||
                        (padDefault > 0 && padDefault <= 0x8000 && IsGamepadButton(static_cast<std::uint32_t>(padDefault))),
                        "invalid contextual gamepad default: " + id);
                    auto* setting = mod.FindSetting(key);
                    auto* binding = setting ? std::get_if<KeyDefinition>(&setting->definition) : nullptr;
                    Require(binding && binding->contextualAction.empty() && !binding->gamepad,
                        "contextual hotkey requires an unused keyboard setting: " + key);
                    Require(settingKeys.insert(FoldAscii(key + ".gamepad")).second, "duplicate controller setting: " + key);
                    binding->contextualAction = action;
                    binding->alternate = alternate;
                    binding->contextLabel = contextLabel;
                    SettingDefinition pad = *setting;
                    pad.key += ".gamepad";
                    auto& padBinding = std::get<KeyDefinition>(pad.definition);
                    padBinding.gamepad = true;
                    padBinding.allowMouse = false;
                    padBinding.allowUnbound = true;
                    padBinding.defaultValue = KeyBinding{ static_cast<std::uint32_t>(padDefault) };
                    for (auto& group : mod.groups) {
                        auto row = std::ranges::find_if(group.controls, [&](auto& control) {
                            return std::get_if<SettingDefinition>(&control) == setting;
                        });
                        if (row == group.controls.end()) continue;
                        if (alternate) {
                            group.controls.insert(row + 1, std::move(pad));
                            break;
                        }
                        const auto authored = alternates.find(id);
                        auto alternateKey = authored == alternates.end() ? key + ".alternate" : authored->second;
                        if (authored == alternates.end()) {
                            // Older schemas could already use this suffix for an unrelated setting.
                            for (unsigned suffix = 2; settingKeys.contains(FoldAscii(alternateKey)) ||
                                settingKeys.contains(FoldAscii(alternateKey + ".gamepad")); ++suffix)
                                alternateKey = key + ".alternate." + std::to_string(suffix);
                        }
                        mod.hotkeys.push_back({ id, setting->label, {}, {}, group.id, key, alternateKey });
                        if (authored != alternates.end()) {
                            group.controls.insert(row + 1, std::move(pad));
                            break;
                        }
                        settingKeys.insert(FoldAscii(alternateKey));
                        settingKeys.insert(FoldAscii(alternateKey + ".gamepad"));
                        SettingDefinition second = *setting;
                        second.key = alternateKey;
                        auto& secondBinding = std::get<KeyDefinition>(second.definition);
                        secondBinding.alternate = true;
                        secondBinding.allowUnbound = true;
                        secondBinding.defaultValue = KeyBinding{KeyBinding::Unbound};
                        SettingDefinition secondPad = pad;
                        secondPad.key = alternateKey + ".gamepad";
                        auto& secondPadBinding = std::get<KeyDefinition>(secondPad.definition);
                        secondPadBinding.alternate = true;
                        secondPadBinding.defaultValue = KeyBinding{KeyBinding::Unbound};
                        group.controls.insert(row + 1, {std::move(pad), std::move(second), std::move(secondPad)});
                        break;
                    }
                }
            }
            if (const auto menus = document.find("menus"); menus != document.end()) {
                Require(menus->is_object(), "menus must be an object keyed by id");
                if (!menus->empty()) Require(mod.id.size() <= 128 && IsValidString(mod.title, 256),
                    "launcher owner id must fit 128 bytes and title must be single-line UTF-8 within 256 bytes");
                for (const auto& [id, source] : menus->items()) {
                    Require(source.is_object(), "each menu must be an object");
                    Require(!source.contains("id"), "menu id must be the object key: " + id);
                    MenuDefinition menu;
                    menu.id = id;
                    Require(!menu.id.empty(), "menu id must not be empty");
                    menu.title = RequiredText(source, "title");
                    menu.description = OptionalText(source, "description");
                    menu.menu = RequiredText(source, "menu");
                    Require(IsValidString(menu.id, 256) && IsValidString(menu.title, 256) &&
                        IsValidString(menu.menu, 256) && IsValidString(menu.description, 4096),
                        "menu text must be single-line UTF-8 (id/title/menu: 256 bytes; description: 4096 bytes)");
                    Require(menu.menu != "OSFSettingsMenu", "a launcher cannot open OSFSettingsMenu itself");
                    mod.menus.push_back(std::move(menu));
                }
            }
            if (mod.groups.empty() && !mod.hotkeys.empty()) {
                mod.groups.push_back({ "General", "General", {} });
            }
            return mod;
        } catch (const std::exception& exception) {
            error = exception.what();
            return std::nullopt;
        }
    }
}
