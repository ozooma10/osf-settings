#include "SettingsJsonInternal.h"

#include <algorithm>
#include <map>
#include <unordered_map>
#include <utility>
#include <nlohmann/json.hpp>

namespace OSFSettings
{
    struct ExternalMatcher
    {
        std::string mod;
        nlohmann::ordered_json operand;
    };

    const char* SettingCondition::ExternalMod() const
    {
        return external ? external->mod.c_str() : nullptr;
    }
}

namespace OSFSettings::SettingsJson
{
    namespace
    {
        using Json = nlohmann::ordered_json;
        using SettingsByKey = std::unordered_map<std::string_view, SettingDefinition*>;

        bool Contextual(const SettingDefinition& setting)
        {
            const auto* key = std::get_if<KeyDefinition>(&setting.definition);
            return key && !key->contextualAction.empty();
        }

        std::vector<SettingValue> DecodeOperands(const Json& operand, const SettingDefinition& target,
            std::string_view field, bool comparison)
        {
            Require(!Contextual(target), field, " cannot reference contextual hotkey setting: ", target.key);
            Require(!comparison || std::holds_alternative<IntDefinition>(target.definition) ||
                std::holds_alternative<FloatDefinition>(target.definition), field, " comparison requires an int or float: ", target.key);
            std::vector<SettingValue> values;
            values.reserve(operand.size());
            for (const auto& item : operand) {
                auto value = DecodeDefault(item, target);
                Require(value && IsValidValue(target, *value), field, " value is invalid for setting ", target.key);
                Require(!std::ranges::contains(values, *value), field, " has duplicate value for setting ", target.key);
                values.push_back(std::move(*value));
            }
            return values;
        }

        // Keep the common conjunction and each alternative contiguous. No expression
        // expansion is needed when a group and a control both declare alternatives.
        Conditions ParseRule(ModSchema& mod, const SettingsByKey& settings, const Json& rule,
            std::string_view field, std::string_view owner, bool setting = false)
        {
            Conditions result;
            std::size_t branch = 0;
            const auto append = [&](const std::string& id, const std::string& key, const std::string& op, const Json& operand) {
                Require(!key.empty() && key.find('\0') == std::string::npos, field, " key must be a non-empty setting key: ", owner);
                SettingCondition condition;
                condition.key = key;
                condition.branch = branch;
                if (op == "not") condition.negate = true;
                else if (op != "equals") {
                    Require(op == "gt" || op == "gte" || op == "lt" || op == "lte",
                        field, " unknown comparison: ", op);
                    Require(operand.is_number(), field, " comparison must have a numeric operand: ", key);
                    condition.comparison = op;
                }
                Require(!operand.is_array() || !operand.empty(), field, " value array must not be empty: ", key);
                Require(!operand.is_null() && !operand.is_object(), field, " value is invalid for setting ", key);
                if (id == mod.id) {
                    const auto target = settings.find(key);
                    Require(target != settings.end(), field, " references unknown setting: ", owner, " -> ", key);
                    Require(!setting || key != owner, field, " cannot reference itself: ", owner);
                    condition.values = DecodeOperands(operand, *target->second, field, !condition.comparison.empty());
                } else {
                    Require(IsValidModId(id) && id != "internal", field, " invalid mod id: ", id);
                    for (const auto& item : operand) {
                        Require(item.is_string() || item.is_boolean() || item.is_number(), field, " invalid operand: ", key);
                    }
                    condition.external = std::make_shared<ExternalMatcher>(id, operand);
                    mod.hasExternalConditions = true;
                }
                result.push_back(std::move(condition));
            };
            const auto conjunction = [&](const Json& clause) -> const Json* {
                Require((clause.is_object() || clause.is_array()) && !clause.empty(),
                    field, " must be a non-empty object or predicate array: ", owner);
                if (clause.is_array()) {
                    for (const auto& predicate : clause) {
                        Require(predicate.is_object(), field, " predicate must be an object: ", owner);
                        const auto key = RequiredText(predicate, "key");
                        const auto id = predicate.contains("mod") ? RequiredText(predicate, "mod") : mod.id;
                        Require(predicate.size() == (predicate.contains("mod") ? 3 : 2),
                            field, " predicate requires key, optional mod and one operator: ", owner);
                        for (const auto& [op, operand] : predicate.items()) {
                            if (op != "key" && op != "mod") append(id, key, op, operand);
                        }
                    }
                    return nullptr;
                }
                const Json* alternatives = nullptr;
                for (const auto& [key, matcher] : clause.items()) {
                    // Scalar and scalar-list matchers for an existing key named "anyOf" stay legal.
                    if (key == "anyOf" && matcher.is_array() &&
                        (matcher.empty() || matcher.front().is_structured())) {
                        Require(!branch && !matcher.empty(), field, " anyOf requires non-empty, non-nested alternatives: ", owner);
                        alternatives = &matcher;
                    } else if (!matcher.is_object()) {
                        append(mod.id, key, "equals", matcher);
                    } else if (matcher.size() == 1 && matcher.contains("not")) {
                        append(mod.id, key, "not", matcher.at("not"));
                    } else {
                        Require(!matcher.empty() && !matcher.contains("not") && !matcher.contains("equals") &&
                            !(matcher.contains("gt") && matcher.contains("gte")) && !(matcher.contains("lt") && matcher.contains("lte")),
                            field, " object matcher requires only \"not\" or numeric bounds: ", key);
                        for (const auto& [op, operand] : matcher.items()) append(mod.id, key, op, operand);
                    }
                }
                return alternatives;
            };
            if (const auto* alternatives = conjunction(rule)) {
                for (const auto& alternative : *alternatives) {
                    ++branch;
                    conjunction(alternative);
                }
            }
            return result;
        }

        // Share group edges across all their member settings.
        struct Node
        {
            struct Edge
            {
                Node* target;
                SettingCondition* condition;
            };
            std::vector<Edge> edges;
            std::size_t index{}, low{};
            bool active{};
        };

        void CheckCycles(std::span<ModSchema* const> schemas, bool local)
        {
            using Key = std::pair<std::string_view, std::string_view>;
            std::map<Key, Node> nodes;
            std::map<const SettingsGroup*, Node> groups;
            for (auto* schema : schemas) {
                if (schema->hidden) continue;
                const auto link = [&](Node& node, Conditions& conditions) {
                    for (auto& condition : conditions) {
                        if (condition.values.empty()) continue;
                        const std::string_view mod = condition.external ? condition.external->mod : schema->id;
                        node.edges.push_back({ &nodes[{ mod, condition.key }], &condition });
                    }
                };
                for (auto& group : schema->groups) {
                    if (!group.visibleWhen.empty()) link(groups[&group], group.visibleWhen);
                    for (auto& control : group.controls) {
                        auto* setting = std::get_if<SettingDefinition>(&control);
                        if (!setting || (group.visibleWhen.empty() && setting->visibleWhen.empty() && setting->enabledWhen.empty())) continue;
                        auto& node = nodes[{ schema->id, setting->key }];
                        if (!group.visibleWhen.empty()) node.edges.push_back({ &groups[&group], nullptr });
                        link(node, setting->visibleWhen);
                        link(node, setting->enabledWhen);
                    }
                }
            }
            // Strongly connected components identify every cyclic external edge,
            // independent of the file order or which anyOf arm happens to match.
            std::size_t next = 0;
            std::vector<Node*> stack;
            const auto visit = [&](auto&& self, Node& node, const Key& start) -> void {
                node.index = node.low = ++next;
                node.active = true;
                stack.push_back(&node);
                for (const auto& edge : node.edges) {
                    auto& target = *edge.target;
                    if (!target.index) {
                        self(self, target, start);
                        node.low = std::min(node.low, target.low);
                    } else if (target.active) {
                        node.low = std::min(node.low, target.index);
                    }
                }
                if (node.index != node.low) return;
                const auto first = std::ranges::find(stack.rbegin(), stack.rend(), &node).base() - 1;
                if (first != stack.end() - 1) {
                    Require(!local, "groupVisibleWhen, enabledWhen or visibleWhen contains a dependency cycle reachable from: ", start.second);
                    for (auto it = first; it != stack.end(); ++it) (*it)->low = node.index;
                    for (auto it = first; it != stack.end(); ++it) {
                        for (auto [target, condition] : (*it)->edges) {
                            if (condition && condition->external && target->low == node.index) condition->values.clear();
                        }
                    }
                }
                for (auto it = first; it != stack.end(); ++it) (*it)->active = false;
                stack.erase(first, stack.end());
            };
            for (auto& [key, node] : nodes) if (!node.index) visit(visit, node, key);
        }
    }

    void ParseConditions(ModSchema& mod, const Json& document, std::span<const Json* const> controls)
    {
        // Contextual hotkeys may adopt and reorder authored controls. Index the final definitions.
        SettingsByKey settings;
        std::unordered_map<std::string_view, ActionDefinition*> actions;
        for (auto& group : mod.groups) {
            for (auto& control : group.controls) {
                if (auto* setting = std::get_if<SettingDefinition>(&control)) settings.emplace(setting->key, setting);
                else {
                    auto& action = std::get<ActionDefinition>(control);
                    actions.emplace(action.id, &action);
                }
            }
        }
        if (const auto groups = document.find("groupVisibleWhen"); groups != document.end()) {
            Require(groups->is_object(), "groupVisibleWhen must be an object");
            for (const auto& [name, rule] : groups->items()) {
                Require(document.at("groups").contains(name), "groupVisibleWhen references unknown group: ", name);
                auto group = std::ranges::find(mod.groups, name, &SettingsGroup::id);
                group->visibleWhen = ParseRule(mod, settings, rule, "groupVisibleWhen", name);
            }
        }
        for (const auto* row : controls) {
            const auto parse = [&](auto& control, const std::string& owner, bool setting) {
                if (row->contains("visibleWhen")) control.visibleWhen = ParseRule(mod, settings, row->at("visibleWhen"), "visibleWhen", owner, setting);
                if (row->contains("enabledWhen")) control.enabledWhen = ParseRule(mod, settings, row->at("enabledWhen"), "enabledWhen", owner, setting);
                if (row->contains("disabledHint")) {
                    control.disabledHint = RequiredText(*row, "disabledHint");
                    Require(!control.enabledWhen.empty() && IsValidString(control.disabledHint, 4096),
                        "disabledHint requires enabledWhen and single-line UTF-8 within 4096 bytes: ", owner);
                }
            };
            if (row->at("type") == "action") {
                auto& action = *actions.at(row->at("id").get_ref<const std::string&>());
                parse(action, action.id, false);
            } else {
                auto& setting = *settings.at(row->at("key").get_ref<const std::string&>());
                Require(!Contextual(setting), row->contains("visibleWhen") ? "visibleWhen" : "enabledWhen",
                    " is not supported on contextual hotkey setting: ", setting.key);
                parse(setting, setting.key, true);
            }
        }
        ModSchema* schema = &mod;
        CheckCycles({ &schema, 1 }, true);
    }

    void ResolveConditions(std::span<ModSchema* const> schemas)
    {
        if (std::ranges::none_of(schemas, &ModSchema::hasExternalConditions)) return;
        std::map<std::string_view, const ModSchema*> byId;
        for (auto* schema : schemas) if (!schema->hidden) byId.emplace(schema->id, schema);
        std::vector<std::pair<SettingCondition*, ModSchema*>> bound;
        for (auto* schema : schemas) {
            if (!schema->hasExternalConditions) continue;
            schema->conditionWarnings.clear();
            if (schema->hidden) continue;
            const auto bind = [&](Conditions& conditions, const std::string& owner, const char* field) {
                for (auto& condition : conditions) {
                    if (!condition.external) continue;
                    condition.values.clear();
                    const auto& source = *condition.external;
                    const auto found = byId.find(source.mod);
                    const auto* target = found == byId.end() ? nullptr : found->second->FindSetting(condition.key);
                    const auto describe = [&] {
                        return owner + " " + field + " -> " + source.mod + "/" + condition.key + ": ";
                    };
                    if (!target) {
                        schema->conditionWarnings.push_back(describe() + (found == byId.end() ? "mod unavailable" : "unknown setting"));
                        continue;
                    }
                    try {
                        condition.values = DecodeOperands(source.operand, *target, field, !condition.comparison.empty());
                    } catch (const std::runtime_error& error) {
                        schema->conditionWarnings.push_back(describe() + error.what());
                        continue;
                    }
                    bound.emplace_back(&condition, schema);
                }
            };
            for (auto& group : schema->groups) {
                bind(group.visibleWhen, group.id, "groupVisibleWhen");
                for (auto& control : group.controls) {
                    if (auto* setting = std::get_if<SettingDefinition>(&control)) {
                        bind(setting->visibleWhen, setting->key, "visibleWhen");
                        bind(setting->enabledWhen, setting->key, "enabledWhen");
                    } else {
                        auto& action = std::get<ActionDefinition>(control);
                        bind(action.visibleWhen, action.id, "visibleWhen");
                        bind(action.enabledWhen, action.id, "enabledWhen");
                    }
                }
            }
        }
        if (bound.empty()) return;
        CheckCycles(schemas, false);
        for (const auto& [condition, owner] : bound) {
            if (condition->values.empty()) {
                owner->conditionWarnings.push_back("dependency cycle through " + condition->external->mod + "/" + condition->key);
            }
        }
    }
}
