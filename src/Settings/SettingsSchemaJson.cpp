#include "SettingsJson.h"
#include "Input/KeyNames.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <nlohmann/json.hpp>

namespace OSFSettings::SettingsJson
{
    namespace
    {
        template <class... Text>
        void Require(bool condition, const Text&... parts)
        {
            if (condition) return;
            std::string message;
            (message.append(parts), ...);
            throw std::runtime_error(message);
        }

        std::string RequiredText(const nlohmann::ordered_json& object, const char* key)
        {
            const auto field = object.find(key);
            Require(field != object.end() && field->is_string(), key, " must be a string");
            auto value = field->get<std::string>();
            Require(!value.empty(), key, " must not be empty");
            return value;
        }

        std::optional<std::int64_t> ReadInteger(const nlohmann::ordered_json& object, const char* key)
        {
            const auto field = object.find(key);
            if (field == object.end()) return std::nullopt;
            const auto value = DecodeInteger(*field);
            Require(value.has_value(), key, " must be a signed 64-bit integer");
            return value;
        }

        std::optional<double> ReadFloat(const nlohmann::ordered_json& object, const char* key)
        {
            const auto field = object.find(key);
            if (field == object.end()) return std::nullopt;
            const auto value = DecodeFloat(*field);
            Require(value.has_value(), key, " must be a finite number");
            return value;
        }

        std::string OptionalText(const nlohmann::ordered_json& object, const char* key, const std::string& fallback = {})
        {
            const auto field = object.find(key);
            if (field == object.end()) return fallback;
            Require(field->is_string(), key, " must be a string");
            return field->get<std::string>();
        }

        // A hotkey with a context binds through four key settings: keyboard/mouse and controller, each with a
        // primary and an alternate slot. OSF names them after the hotkey unless key/alternateKey adopt settings
        // the author already declared, which keeps players' existing assignments.
        void AddContextSlots(ModSchema& mod, HotkeyDefinition& hotkey, const nlohmann::ordered_json& source, std::set<std::string>& settingKeys)
        {
            const auto where = "hotkeys." + hotkey.id;
            Require(!hotkey.menu, where, ": a hotkey with a context cannot open a menu");
            hotkey.context = RequiredText(source, "context");
            Require(IsValidString(hotkey.context, 256), where, ".context must be single-line UTF-8 within 256 bytes");
            std::uint32_t padDefault = KeyBinding::Unbound;
            if (source.contains("gamepadDefault")) {
                const auto name = RequiredText(source, "gamepadDefault");
                const auto code = GamepadButtonFromName(name);
                Require(code.has_value(), where, ".gamepadDefault must be a controller button: A, B, X, Y, L1, R1, L2, R2, L3, R3, "
                    "Start, Select, DPad_Up, DPad_Down, DPad_Left or DPad_Right: ", name);
                padDefault = *code;
            }
            const auto claim = [&](const std::string& key) {
                Require(settingKeys.insert(FoldAscii(key)).second,
                    where, " stores a binding in setting ", key, ", which another setting already uses; rename that setting");
            };
            // Marks an authored key setting as one of this hotkey's keyboard/mouse slots and returns a copy.
            const auto adopt = [&](const char* field, bool alternate) {
                const auto key = RequiredText(source, field);
                auto* setting = mod.FindSetting(key);
                auto* binding = setting ? std::get_if<KeyDefinition>(&setting->definition) : nullptr;
                Require(binding && binding->contextualAction.empty() && !binding->gamepad,
                    where, ".", field, " must name a key setting that no other hotkey uses: ", key);
                setting->label = hotkey.label;
                binding->contextualAction = hotkey.id;
                binding->alternate = alternate;
                binding->contextLabel = hotkey.context;
                return *setting;
            };
            const auto pad = [&](SettingDefinition slot, std::uint32_t code) {
                slot.key = GamepadKey(slot.key);
                claim(slot.key);
                auto& binding = std::get<KeyDefinition>(slot.definition);
                binding.gamepad = true;
                binding.allowMouse = false;
                binding.allowUnbound = true;
                binding.defaultValue = KeyBinding{ code };
                return slot;
            };

            const bool adoptPrimary = source.contains("key");
            SettingDefinition primary;
            if (adoptPrimary) {
                Require(!source.contains("default") && !source.contains("allowMouse") && !source.contains("group"),
                    where, ": the setting named by key supplies the default, allowMouse and group; remove them from the hotkey");
                primary = adopt("key", false);
            } else {
                primary.key = "hotkey." + hotkey.id;
                claim(primary.key);
                primary.label = hotkey.label;
                KeyDefinition binding;
                binding.contextualAction = hotkey.id;
                binding.contextLabel = hotkey.context;
                if (const auto mouse = source.find("allowMouse"); mouse != source.end()) {
                    Require(mouse->is_boolean(), where, ".allowMouse must be a boolean");
                    binding.allowMouse = mouse->get<bool>();
                }
                primary.definition = binding;
                if (hotkey.defaultKey) {
                    const auto code = KeyCodeFromName(*hotkey.defaultKey);
                    Require(code && IsValidValue(primary, KeyBinding{ *code }), where, ".default must be a keyboard key name such as Space or F6",
                        (binding.allowMouse ? ", or Mouse1-Mouse5: " : " (mouse buttons need allowMouse): "), *hotkey.defaultKey);
                    std::get<KeyDefinition>(primary.definition).defaultValue = KeyBinding{ *code };
                }
            }
            const bool adoptAlternate = source.contains("alternateKey");
            SettingDefinition alternate;
            if (adoptAlternate) {
                alternate = adopt("alternateKey", true);
            } else {
                alternate = primary;
                alternate.key = primary.key + ".alternate";
                claim(alternate.key);
                auto& binding = std::get<KeyDefinition>(alternate.definition);
                binding.alternate = true;
                binding.allowUnbound = true;
                binding.defaultValue = KeyBinding{ KeyBinding::Unbound };
            }
            auto primaryPad = pad(primary, padDefault);
            auto alternatePad = pad(alternate, KeyBinding::Unbound);
            hotkey.bindingKey = primary.key;
            hotkey.alternateKey = alternate.key;

            // Generated slots follow the setting they pair with, or close the hotkey's group.
            const auto insertAfter = [&](const std::string& key, std::vector<SettingDefinition> slots) {
                for (auto& group : mod.groups) {
                    const auto row = std::ranges::find_if(group.controls, [&](const auto& control) {
                        const auto* setting = std::get_if<SettingDefinition>(&control);
                        return setting && setting->key == key;
                    });
                    if (row == group.controls.end()) continue;
                    group.controls.insert(row + 1, std::make_move_iterator(slots.begin()), std::make_move_iterator(slots.end()));
                    return group.id;
                }
                throw std::logic_error("adopted setting has no group: " + key);
            };
            std::vector<SettingDefinition> slots;
            if (!adoptPrimary) slots.push_back(std::move(primary));
            slots.push_back(std::move(primaryPad));
            if (!adoptAlternate) {
                slots.push_back(std::move(alternate));
                slots.push_back(std::move(alternatePad));
            }
            if (adoptPrimary) {
                hotkey.group = insertAfter(hotkey.bindingKey, std::move(slots));
            } else {
                auto group = std::ranges::find(mod.groups, hotkey.group, &SettingsGroup::id);
                // Only a schema without groups lacks the General group its hotkeys default to.
                if (group == mod.groups.end()) {
                    mod.groups.push_back(SettingsGroup{ hotkey.group, hotkey.group, {} });
                    group = std::prev(mod.groups.end());
                }
                group->controls.insert(group->controls.end(), std::make_move_iterator(slots.begin()), std::make_move_iterator(slots.end()));
            }
            if (adoptAlternate) insertAfter(hotkey.alternateKey, { std::move(alternatePad) });
        }

        SettingsVersion ReadVersion(const nlohmann::ordered_json& value, const std::string& name)
        {
            Require(value.is_string(), name, " must be a major.minor.patch string");
            const auto version = SettingsVersion::Parse(value.get_ref<const std::string&>());
            Require(version.has_value(), name, " must be major.minor.patch (each component 0-65535, no leading zeros or suffixes)");
            return *version;
        }

        DependencyVersions ReadDependencies(const nlohmann::ordered_json& document)
        {
            DependencyVersions result;
            if (const auto dependencies = document.find("dependencies"); dependencies != document.end()) {
                Require(dependencies->is_object(), "dependencies must be an object mapping settings mod ids to minimum versions");
                for (const auto& [id, value] : dependencies->items()) {
                    Require(IsValidModId(id) && id != "internal", "dependency must name a settings mod id: ", id);
                    const auto name = "dependency " + id;
                    Require(value.is_string() || value.is_object(),
                        name, " must be \"*\", a major.minor.patch version, or an object with version and nexusModId");
                    DependencyRequirement requirement;
                    // The object form adds the provider's Nexus page, so a missing provider can still be linked.
                    const nlohmann::ordered_json* version = &value;
                    if (value.is_object()) {
                        for (const auto& [field, unused] : value.items()) {
                            Require(field == "version" || field == "nexusModId", name, " has an unknown field: ", field);
                        }
                        const auto nexusModId = ReadInteger(value, "nexusModId").value_or(0);
                        Require(nexusModId >= 0 && nexusModId <= UINT32_MAX, name, " nexusModId must be an unsigned 32-bit integer");
                        requirement.nexusModId = static_cast<std::uint32_t>(nexusModId);
                        const auto found = value.find("version");
                        version = found != value.end() ? &*found : nullptr;
                    }
                    // "*" or an omitted object version accepts any installed release.
                    if (version && !(version->is_string() && version->get_ref<const std::string&>() == "*")) {
                        requirement.minimum = ReadVersion(*version, name);
                    }
                    result.emplace(id, requirement);
                }
            }
            // OSF Settings 1.1 schemas declared their minimum here. An explicit dependency wins.
            if (const auto legacy = document.find("expectedSettingsVersion"); legacy != document.end()) {
                result.try_emplace("osfsettings", DependencyRequirement{ ReadVersion(*legacy, "expectedSettingsVersion") });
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
            std::set<std::string> previewKeys;
            std::set<std::string> previewEntryKeys;
            std::set<std::string> visibleWhenKeys;
            std::set<std::string> visibleWhenMatcherKeys;
            std::set<std::string> dependencyIds;
            bool inDependencies{};
            bool sawDependencies{};
            bool inGroups{};
            bool inHotkeys{};
            bool inMenus{};
            bool inOptions{};
            bool inPreview{};
            bool inVisibleWhen{};
            bool sawVisibleWhen{};
            const auto document = nlohmann::ordered_json::parse(input,
                [&](int depth, nlohmann::ordered_json::parse_event_t event, nlohmann::ordered_json& value) {
                    if (event == nlohmann::ordered_json::parse_event_t::object_start && inGroups && inPreview) {
                        if (depth == 4) {
                            previewKeys.clear();
                        } else if (depth >= 5) {
                            previewEntryKeys.clear();
                        }
                    } else if (event == nlohmann::ordered_json::parse_event_t::object_start && depth == 5 && inGroups && inVisibleWhen) {
                        visibleWhenMatcherKeys.clear();
                    } else if (event == nlohmann::ordered_json::parse_event_t::object_end && depth == 3 && inGroups) {
                        inOptions = false;
                        inPreview = false;
                        inVisibleWhen = false;
                        sawVisibleWhen = false;
                    } else if (event == nlohmann::ordered_json::parse_event_t::key) {
                        if (depth == 1) {
                            inDependencies = value == "dependencies";
                            if (inDependencies) {
                                Require(!sawDependencies, "duplicate dependencies object");
                                sawDependencies = true;
                            }
                            inGroups = value == "groups";
                            inHotkeys = value == "hotkeys";
                            inMenus = value == "menus";
                            inOptions = false;
                            inPreview = false;
                            inVisibleWhen = false;
                        } else if (depth == 2 && inDependencies) {
                            const auto& id = value.get_ref<const std::string&>();
                            Require(dependencyIds.insert(id).second, "duplicate dependency id: ", id);
                        } else if (depth == 2 && inGroups) {
                            const auto& name = value.get_ref<const std::string&>();
                            Require(groupNames.insert(name).second, "duplicate group name: ", name);
                        } else if (depth == 2 && inHotkeys) {
                            const auto& id = value.get_ref<const std::string&>();
                            Require(hotkeyIds.insert(id).second, "duplicate hotkey id: ", id);
                        } else if (depth == 2 && inMenus) {
                            const auto& id = value.get_ref<const std::string&>();
                            Require(menuIds.insert(id).second, "duplicate menu id: ", id);
                        } else if (depth == 4 && inGroups) {
                            inOptions = value == "options";
                            if (inOptions) {
                                optionValues.clear();
                            }
                            inPreview = value == "preview";
                            if (inPreview) {
                                previewKeys.clear();
                                previewEntryKeys.clear();
                            }
                            inVisibleWhen = value == "visibleWhen";
                            if (inVisibleWhen) {
                                Require(!sawVisibleWhen, "duplicate visibleWhen declaration on a control");
                                sawVisibleWhen = true;
                                visibleWhenKeys.clear();
                            }
                        } else if (depth == 5 && inGroups && inOptions) {
                            const auto& option = value.get_ref<const std::string&>();
                            Require(optionValues.insert(option).second, "duplicate option: ", option);
                        } else if (depth == 5 && inGroups && inPreview) {
                            const auto& key = value.get_ref<const std::string&>();
                            Require(previewKeys.insert(key).second, "duplicate preview key: ", key);
                        } else if (depth >= 6 && inGroups && inPreview) {
                            const auto& field = value.get_ref<const std::string&>();
                            Require(previewEntryKeys.insert(field).second, "duplicate preview field: ", field);
                        } else if (depth == 5 && inGroups && inVisibleWhen) {
                            const auto& key = value.get_ref<const std::string&>();
                            Require(visibleWhenKeys.insert(key).second, "duplicate visibleWhen key: ", key);
                        } else if (depth == 6 && inGroups && inVisibleWhen) {
                            const auto& field = value.get_ref<const std::string&>();
                            Require(visibleWhenMatcherKeys.insert(field).second, "duplicate visibleWhen field: ", field);
                        }
                    }
                    return true;
                });
            return ParseSchema(document, modId, error, dependencies);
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
                Require(IsValidModId(mod.extends), "extends must name a settings mod id: ", mod.extends);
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
            struct PendingVisibleWhen
            {
                bool isAction{};
                std::string owner;
                const nlohmann::ordered_json* source{};
            };
            std::vector<PendingVisibleWhen> pendingVisibleWhen;
            for (const auto& [name, settings] : groups->items()) {
                Require(!name.empty(), "group name must not be empty");
                Require(name.find('\0') == std::string::npos, "group name must not contain NUL");
                SettingsGroup group;
                group.id = name;
                group.label = name;

                Require(settings.is_array(), "group controls must be an array: ", name);
                for (const auto& sourceSetting : settings) {
                    Require(sourceSetting.is_object(), "each control must be an object");
                    const auto type = RequiredText(sourceSetting, "type");
                    if (type == "action") {
                        ActionDefinition action;
                        action.id = RequiredText(sourceSetting, "id");
                        Require(action.id.size() <= 128 && IsValidIdentifier(action.id),
                            "action id must use 1-128 ASCII letters, digits, underscores, or hyphens");
                        Require(actionIds.insert(FoldAscii(action.id)).second, "duplicate action id: ", action.id);
                        action.label = RequiredText(sourceSetting, "label");
                        action.hint = OptionalText(sourceSetting, "hint");
                        action.confirmation = OptionalText(sourceSetting, "confirmation");
                        Require(IsValidString(action.label, 256) && IsValidString(action.hint, 4096) && IsValidString(action.confirmation, 4096),
                            "action text must be single-line UTF-8 (label: 256 bytes; hint/confirmation: 4096 bytes)");
                        if (sourceSetting.contains("confirmation")) Require(!action.confirmation.empty(), "confirmation must not be empty when present");
                        action.button = OptionalText(sourceSetting, "button");
                        Require(IsValidString(action.button, 64), "action button must be single-line UTF-8 within 64 bytes");
                        if (sourceSetting.contains("button")) Require(!action.button.empty(), "button must not be empty when present");
                        Require(!sourceSetting.contains("group"), "actions use their containing group; remove the group field");
                        Require(!sourceSetting.contains("key"), "actions use id, not a setting key");
                        Require(!sourceSetting.contains("default") && !sourceSetting.contains("value"), "actions do not have a default or value");
                        Require(!sourceSetting.contains("requires"), "actions do not have a restart requirement");
                        Require(!sourceSetting.contains("preview"), "actions do not have a preview");
                        if (const auto visibleWhen = sourceSetting.find("visibleWhen"); visibleWhen != sourceSetting.end()) {
                            Require(visibleWhen->is_object() && !visibleWhen->empty(),
                                "visibleWhen must be a non-empty object: ", action.id);
                            pendingVisibleWhen.push_back({ true, action.id, &*visibleWhen });
                        }
                        group.controls.emplace_back(std::move(action));
                        continue;
                    }
                    SettingDefinition setting;
                    setting.key = RequiredText(sourceSetting, "key");
                    Require(setting.key.find('\0') == std::string::npos, "setting key must not contain NUL");
                    Require(settingKeys.insert(FoldAscii(setting.key)).second, "duplicate setting key: ", setting.key);
                    Require(type == "bool" || type == "int" || type == "float" || type == "enum" || type == "key" || type == "string", "only types bool, int, float, enum, key, and string are supported: ", setting.key);
                    std::string_view defaultError = "default must be a boolean: ";
                    if (type == "string") {
                        defaultError = "default must be valid single-line UTF-8 within maxLength bytes: ";
                        StringDefinition definition;
                        const auto limit = ReadInteger(sourceSetting, "maxLength").value_or(StringDefinition::DefaultMaxLength);
                        Require(limit >= 1 && limit <= StringDefinition::MaxLength, "maxLength must be an integer from 1 to 4096 UTF-8 bytes: ", setting.key);
                        definition.maxLength = static_cast<std::uint32_t>(limit);
                        setting.definition = definition;
                    } else if (type == "int") {
                        defaultError = "default must be an integer within its bounds: ";
                        IntDefinition definition;
                        definition.minimum = ReadInteger(sourceSetting, "min");
                        definition.maximum = ReadInteger(sourceSetting, "max");
                        Require(!definition.minimum || !definition.maximum || *definition.minimum <= *definition.maximum, "min must not exceed max: ", setting.key);
                        setting.definition = definition;
                    } else if (type == "float") {
                        defaultError = "default must be a finite number within its bounds: ";
                        FloatDefinition definition;
                        definition.minimum = ReadFloat(sourceSetting, "min");
                        definition.maximum = ReadFloat(sourceSetting, "max");
                        definition.step = ReadFloat(sourceSetting, "step").value_or(0.1);
                        Require(definition.step > 0.0, "step must be positive: ", setting.key);
                        Require(!definition.minimum || !definition.maximum || *definition.minimum <= *definition.maximum, "min must not exceed max: ", setting.key);
                        setting.definition = definition;
                    } else if (type == "key") {
                        defaultError = "default must be a keyboard virtual-key integer or recognized key name (255/UNBOUND disallowed when allowUnbound is false): ";
                        KeyDefinition definition;
                        const auto mouse = sourceSetting.find("allowMouse");
                        Require(mouse == sourceSetting.end() || mouse->is_boolean(), "allowMouse must be a boolean: ", setting.key);
                        if (mouse != sourceSetting.end()) definition.allowMouse = mouse->get<bool>();
                        const auto unbound = sourceSetting.find("allowUnbound");
                        Require(unbound == sourceSetting.end() || unbound->is_boolean(), "allowUnbound must be a boolean: ", setting.key);
                        if (unbound != sourceSetting.end()) {
                            definition.allowUnbound = unbound->get<bool>();
                        }
                        setting.definition = definition;
                    } else if (type == "enum") {
                        defaultError = "default must be a string matching an option: ";
                        EnumDefinition definition;
                        const auto options = sourceSetting.find("options");
                        Require(options != sourceSetting.end() && (options->is_array() || options->is_object()) && !options->empty(), "options must be a non-empty array or object: ", setting.key);
                        Require(!sourceSetting.contains("optionLabels"), "optionLabels is no longer supported; use an options object: ", setting.key);
                        std::set<std::string> optionValues;
                        for (const auto& [key, value] : options->items()) {
                            EnumOption option;
                            if (options->is_object()) {
                                option.value = key;
                                Require(value.is_string(), "each option label must be a string: ", setting.key);
                                option.label = value.get<std::string>();
                            } else {
                                Require(value.is_string(), "each option must be a string: ", setting.key);
                                option.value = value.get<std::string>();
                            }
                            Require(option.value.find('\0') == std::string::npos, "option value must not contain NUL: ", setting.key);
                            Require(optionValues.insert(FoldAscii(option.value)).second, "duplicate option: ", setting.key, " / ", option.value);
                            if (option.label.empty()) option.label = option.value;
                            definition.options.push_back(std::move(option));
                        }
                        setting.definition = std::move(definition);
                    }
                    const auto value = sourceSetting.find("default");
                    const auto decoded = value != sourceSetting.end() ? DecodeDefault(*value, setting) : std::nullopt;
                    Require(decoded && IsValidValue(setting, *decoded), defaultError, setting.key);
                    std::visit([&](auto& definition) {
                        definition.defaultValue = std::get<decltype(definition.defaultValue)>(*decoded);
                    }, setting.definition);
                    setting.label = OptionalText(sourceSetting, "label", setting.key);
                    setting.hint = OptionalText(sourceSetting, "hint");
                    if (const auto requirement = sourceSetting.find("requires"); requirement != sourceSetting.end()) {
                        Require(requirement->is_string() && *requirement == "restart", "requires must be \"restart\" when present: ", setting.key);
                        setting.requiresRestart = true;
                    }
                    if (const auto preview = sourceSetting.find("preview"); preview != sourceSetting.end()) {
                        const auto readPath = [&](const nlohmann::ordered_json& value, std::string_view context) {
                            Require(value.is_string(), "preview must be a relative .dds path under textures/ or interface/: ", context);
                            auto normalized = NormalizePreviewPath(value.get_ref<const std::string&>());
                            Require(normalized.has_value(), "preview must be a relative .dds path under textures/ or interface/: ", context);
                            return std::move(*normalized);
                        };
                        const auto readEntry = [&](const nlohmann::ordered_json& value, std::string_view context) -> PreviewImage {
                            if (value.is_string()) {
                                return PreviewImage{ readPath(value, context), {} };
                            }
                            if (value.is_object()) {
                                for (const auto& [field, unused] : value.items()) {
                                    Require(field == "path" || field == "label", "preview entry has an unknown field: ", context, " / ", field);
                                }
                                const auto pathField = value.find("path");
                                Require(pathField != value.end(), "preview entry must include a path: ", context);
                                PreviewImage image{ readPath(*pathField, context), {} };
                                if (const auto labelField = value.find("label"); labelField != value.end()) {
                                    Require(labelField->is_string(), "preview label must be a string: ", context);
                                    image.label = labelField->get<std::string>();
                                    Require(IsValidString(image.label, 256), "preview label must be single-line UTF-8 within 256 bytes: ", context);
                                }
                                return image;
                            }
                            Require(false, "preview must be a relative .dds path under textures/ or interface/: ", context);
                            return {};
                        };
                        const auto readList = [&](const nlohmann::ordered_json& value, std::string_view context, bool allowEntryObject) {
                            std::vector<PreviewImage> images;
                            if (value.is_string() || (allowEntryObject && value.is_object())) {
                                images.push_back(readEntry(value, context));
                            } else if (value.is_array()) {
                                Require(!value.empty(), "preview array must not be empty: ", context);
                                Require(value.size() <= PreviewImage::MaxImages,
                                    "preview array must contain at most 32 images: ", context);
                                images.reserve(value.size());
                                for (const auto& item : value) {
                                    images.push_back(readEntry(item, context));
                                }
                            } else {
                                Require(false, "preview must be a relative .dds path under textures/ or interface/: ", context);
                            }
                            return images;
                        };
                        if (preview->is_string() || preview->is_array()) {
                            setting.preview = readList(*preview, setting.key, false);
                        } else if (preview->is_object()) {
                            Require(!preview->empty(), "preview map must not be empty: ", setting.key);
                            if (auto* boolean = std::get_if<BoolDefinition>(&setting.definition)) {
                                for (const auto& [entryKey, entryValue] : preview->items()) {
                                    Require(entryKey == "true" || entryKey == "false",
                                        "bool preview keys must be \"true\" or \"false\": ", setting.key, " / ", entryKey);
                                    auto images = readList(entryValue, setting.key + " / " + entryKey, true);
                                    if (entryKey == "true") boolean->previewTrue = std::move(images);
                                    else boolean->previewFalse = std::move(images);
                                }
                            } else if (auto* enumeration = std::get_if<EnumDefinition>(&setting.definition)) {
                                for (const auto& [entryKey, entryValue] : preview->items()) {
                                    const auto option = std::ranges::find(enumeration->options, entryKey, &EnumOption::value);
                                    Require(option != enumeration->options.end(),
                                        "preview key does not match an option: ", setting.key, " / ", entryKey);
                                    option->preview = readList(entryValue, setting.key + " / " + entryKey, true);
                                }
                            } else {
                                Require(false, "preview object is only supported for bool and enum settings: ", setting.key);
                            }
                        } else {
                            Require(false, "preview must be a .dds path string, an array of preview images, or a value-to-preview object: ", setting.key);
                        }
                    }
                    if (const auto visibleWhen = sourceSetting.find("visibleWhen"); visibleWhen != sourceSetting.end()) {
                        Require(visibleWhen->is_object() && !visibleWhen->empty(),
                            "visibleWhen must be a non-empty object: ", setting.key);
                        pendingVisibleWhen.push_back({ false, setting.key, &*visibleWhen });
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
                    Require(!source.contains("id"), "hotkey id must be the object key: ", id);
                    HotkeyDefinition hotkey;
                    hotkey.id = id;
                    Require(!hotkey.id.empty(), "hotkey id must not be empty");
                    Require(IsValidIdentifier(hotkey.id), "hotkey id must use ASCII letters, digits, underscores, or hyphens");
                    Require(ids.insert(FoldAscii(hotkey.id)).second, "duplicate hotkey id: ", hotkey.id);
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
                        Require(groups->contains(hotkey.group), "unknown hotkey group: ", hotkey.group);
                    } else {
                        hotkey.group = mod.groups.empty() ? "General" : mod.groups.front().id;
                    }
                    if (source.contains("context")) {
                        Require(!source.contains("allowInDialogue"), "hotkeys.", hotkey.id, ".allowInDialogue does not apply to a contextual hotkey");
                        AddContextSlots(mod, hotkey, source, settingKeys);
                    } else {
                        for (const char* field : { "gamepadDefault", "allowMouse", "key", "alternateKey" }) {
                            Require(!source.contains(field), "hotkeys.", hotkey.id, ".", field, " applies only to a hotkey with a context");
                        }
                        if (const auto dialogue = source.find("allowInDialogue"); dialogue != source.end()) {
                            Require(!hotkey.menu, "hotkeys.", hotkey.id, ".allowInDialogue does not apply to a menu hotkey");
                            Require(dialogue->is_boolean(), "hotkeys.", hotkey.id, ".allowInDialogue must be a boolean");
                            hotkey.allowInDialogue = dialogue->get<bool>();
                        }
                    }
                    mod.hotkeys.push_back(std::move(hotkey));
                }
            }
            if (!pendingVisibleWhen.empty()) {
                SettingKeyIndex index;
                index.Build(mod);
                for (const auto& pending : pendingVisibleWhen) {
                    std::vector<VisibilityCondition>* destination = nullptr;
                    if (pending.isAction) {
                        auto* action = mod.FindAction(pending.owner);
                        Require(action != nullptr, "visibleWhen owner action missing: ", pending.owner);
                        destination = &action->visibleWhen;
                    } else {
                        auto* setting = mod.FindSetting(pending.owner);
                        Require(setting != nullptr, "visibleWhen owner setting missing: ", pending.owner);
                        const auto* ownerKey = std::get_if<KeyDefinition>(&setting->definition);
                        Require(!ownerKey || ownerKey->contextualAction.empty(),
                            "visibleWhen is not supported on contextual hotkey setting: ", setting->key);
                        destination = &setting->visibleWhen;
                    }
                    std::vector<VisibilityCondition> conditions;
                    conditions.reserve(pending.source->size());
                    for (const auto& [refKey, matcher] : pending.source->items()) {
                        Require(!refKey.empty() && refKey.find('\0') == std::string::npos,
                            "visibleWhen key must be a non-empty setting key: ", pending.owner);
                        const auto* target = index.Find(mod, refKey);
                        Require(target != nullptr, "visibleWhen references unknown setting: ", pending.owner, " -> ", refKey);
                        if (!pending.isAction) {
                            Require(target->key != pending.owner, "visibleWhen cannot reference itself: ", pending.owner);
                        }
                        const auto* targetKey = std::get_if<KeyDefinition>(&target->definition);
                        Require(!targetKey || targetKey->contextualAction.empty(),
                            "visibleWhen cannot reference contextual hotkey setting: ", pending.owner, " -> ", refKey);
                        const auto decodeOne = [&](const nlohmann::ordered_json& item) -> SettingValue {
                            const auto decoded = DecodeDefault(item, *target);
                            Require(decoded && IsValidValue(*target, *decoded),
                                "visibleWhen value is invalid for setting ", refKey, " in ", pending.owner);
                            return *decoded;
                        };
                        const auto decodeList = [&](const nlohmann::ordered_json& node) -> std::vector<SettingValue> {
                            std::vector<SettingValue> values;
                            if (node.is_array()) {
                                Require(!node.empty(), "visibleWhen value array must not be empty: ", pending.owner, " -> ", refKey);
                                values.reserve(node.size());
                                for (const auto& item : node) {
                                    auto val = decodeOne(item);
                                    Require(!std::ranges::contains(values, val),
                                        "visibleWhen has duplicate value for setting ", refKey, " in ", pending.owner);
                                    values.push_back(std::move(val));
                                }
                            } else {
                                values.push_back(decodeOne(node));
                            }
                            return values;
                        };
                        VisibilityCondition cond;
                        cond.key = refKey;
                        if (matcher.is_object()) {
                            Require(matcher.size() == 1 && matcher.contains("not"),
                                "visibleWhen object matcher must contain only \"not\": ", pending.owner, " -> ", refKey);
                            cond.negate = true;
                            cond.values = decodeList(matcher.at("not"));
                        } else {
                            cond.values = decodeList(matcher);
                        }
                        conditions.push_back(std::move(cond));
                    }
                    *destination = std::move(conditions);
                }
                // Reject dependency cycles among settings so transitive visibility is always a well-founded DAG.
                std::unordered_map<const SettingDefinition*, std::uint8_t> visitState;
                auto checkCycle = [&](auto&& self, const SettingDefinition* node) -> void {
                    auto& state = visitState[node];
                    if (state == 2) return;
                    Require(state != 1, "visibleWhen contains a dependency cycle involving: ", node->key);
                    state = 1;
                    for (const auto& cond : node->visibleWhen) {
                        if (const auto* next = index.Find(mod, cond.key)) {
                            self(self, next);
                        }
                    }
                    state = 2;
                };
                for (const auto& group : mod.groups) {
                    for (const auto& control : group.controls) {
                        if (const auto* setting = std::get_if<SettingDefinition>(&control); setting && !setting->visibleWhen.empty()) {
                            checkCycle(checkCycle, setting);
                        }
                    }
                }
            }
            Require(!document.contains("contextualHotkeys"),
                "contextualHotkeys is no longer supported; declare each action in hotkeys and add a context");
            if (const auto menus = document.find("menus"); menus != document.end()) {
                Require(menus->is_object(), "menus must be an object keyed by id");
                if (!menus->empty()) Require(IsValidString(mod.title, 256), "launcher owner title must be single-line UTF-8 within 256 bytes");
                for (const auto& [id, source] : menus->items()) {
                    Require(source.is_object(), "each menu must be an object");
                    Require(!source.contains("id"), "menu id must be the object key: ", id);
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
