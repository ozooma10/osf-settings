#include "Localization.h"
#include "English.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <mutex>
#include <optional>
#include <ranges>
#include <set>
#include <nlohmann/json.hpp>

namespace OSFSettings::Localization
{
    namespace
    {
        using Json = nlohmann::json;

        std::optional<std::set<std::string>> Placeholders(std::string_view text)
        {
            std::set<std::string> result;
            for (std::size_t i = 0; i < text.size(); ++i) {
                if (text[i] == '}') return std::nullopt;
                if (text[i] != '{') continue;
                const auto end = text.find('}', i + 1);
                if (end == text.npos || end == i + 1) return std::nullopt;
                const auto name = text.substr(i + 1, end - i - 1);
                if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != name.npos) return std::nullopt;
                result.emplace(name);
                i = end;
            }
            return result;
        }

        bool SamePlaceholders(std::string_view left, std::string_view right)
        {
            const auto isPlain = [](std::string_view text) { return text.find_first_of("{}") == text.npos; };
            return (isPlain(left) && isPlain(right)) || Placeholders(left) == Placeholders(right);
        }

        bool ValidText(const Json& value, bool multiline, bool empty)
        {
            if (!value.is_string()) return false;
            const auto& text = value.get_ref<const std::string&>();
            if (!empty && text.empty()) return false;
            return std::ranges::none_of(text, [multiline](unsigned char c) {
                return (c < 32 && !(multiline && (c == '\n' || c == '\r' || c == '\t'))) || c == 127;
            });
        }

        struct Overlay
        {
            std::filesystem::path file;
            std::vector<SettingsLoadError>* errors; // Null once the catalog has reported its load errors.

            void Error(const std::string& field) { if (errors) errors->push_back({ file, "invalid or unknown translation field: " + field }); }

            void Fields(const Json& object, std::initializer_list<std::string_view> names, const std::string& path)
            {
                for (const auto& [key, value] : object.items()) {
                    if (std::ranges::find(names, key) == names.end()) {
                        Error(path + key);
                    }
                }
            }

            // The field's value when present and valid; an invalid value is reported.
            const Json* Check(const Json& object, const char* key, const std::string& path, bool multiline = false, bool empty = false)
            {
                const auto found = object.find(key);
                if (found == object.end()) return nullptr;
                if (!ValidText(*found, multiline, empty)) {
                    Error(path + key);
                    return nullptr;
                }
                return &*found;
            }

            void Text(const Json& object, const char* key, std::string& target, const std::string& path, bool multiline = false, bool empty = false)
            {
                if (const auto* value = Check(object, key, path, multiline, empty)) target = value->get<std::string>();
            }

            template<class Callback>
            void Entries(const Json& object, const char* key, const std::string& path, Callback callback)
            {
                const auto found = object.find(key);
                if (found == object.end()) return;
                if (!found->is_object()) { 
                    Error(path + key); 
                    return; 
                }
                for (const auto& [id, entry] : found->items()) {
                    const auto field = path + key + "/" + id + "/";
                    if (!entry.is_object() || !callback(id, entry, field)) { 
                        Error(field); 
                    }
                }
            }

            // Reports unknown entries and invalid fields against the schema registered at load. Replay
            // applies the text later against the live schema, so nothing is written here.
            void Validate(const Json& document, const ModSchema& mod)
            {
                // Index once per overlay, preserving first-match lookup.
                std::map<std::string_view, const SettingDefinition*, std::less<>> settings;
                std::map<std::string_view, const ActionDefinition*, std::less<>> actions;
                const bool hasSettings = document.contains("settings");
                const bool hasActions = document.contains("actions");
                if (hasSettings || hasActions) for (const auto& group : mod.groups) for (const auto& control : group.controls) {
                    if (const auto* setting = std::get_if<SettingDefinition>(&control); setting && hasSettings) settings.try_emplace(setting->key, setting);
                    if (const auto* action = std::get_if<ActionDefinition>(&control); action && hasActions) actions.try_emplace(action->id, action);
                }
                Check(document, "title", "");
                Check(document, "description", "", true, true);
                Entries(document, "groups", "", [&](const auto& id, const auto& entry, const auto& field) {
                    auto group = std::ranges::find(mod.groups, id, &SettingsGroup::id);
                    if (group == mod.groups.end()) return false;
                    Fields(entry, { "label" }, field);
                    Check(entry, "label", field);
                    return true;
                });
                Entries(document, "settings", "", [&](const auto& id, const auto& entry, const auto& field) {
                    const auto found = settings.find(id);
                    if (found == settings.end()) return false;
                    const auto* setting = found->second;
                    Fields(entry, { "label", "hint", "disabledHint", "optionLabels" }, field);
                    Check(entry, "label", field);
                    Check(entry, "hint", field, true, true);
                    Check(entry, "disabledHint", field, true);
                    if (auto options = entry.find("optionLabels"); options != entry.end()) {
                        const auto* definition = std::get_if<EnumDefinition>(&setting->definition);
                        if (!definition || !options->is_object()) {
                            Error(field + "optionLabels");
                        } else {
                            for (const auto& [value, label] : options->items()) {
                                auto option = std::ranges::find(definition->options, value, &EnumOption::value);
                                if (option == definition->options.end() || !ValidText(label, false, false)) Error(field + "optionLabels/" + value);
                            }
                        }
                    }
                    return true;
                });
                Entries(document, "hotkeys", "", [&](const auto& id, const auto& entry, const auto& field) {
                    auto hotkey = std::ranges::find(mod.hotkeys, id, &HotkeyDefinition::id);
                    if (hotkey == mod.hotkeys.end()) return false;
                    Fields(entry, { "label", "context" }, field);
                    Check(entry, "label", field);
                    if (entry.contains("context")) {
                        if (hotkey->context.empty()) Error(field + "context (hotkey has no context)");
                        else Check(entry, "context", field);
                    }
                    return true;
                });
                Entries(document, "actions", "", [&](const auto& id, const auto& entry, const auto& field) {
                    const auto found = actions.find(id);
                    if (found == actions.end()) return false;
                    const auto* action = found->second;
                    Fields(entry, { "label", "hint", "disabledHint", "confirmation", "button" }, field);
                    Check(entry, "label", field);
                    Check(entry, "hint", field, true, true);
                    Check(entry, "disabledHint", field, true);
                    if (action->confirmation.empty()) {
                        if (entry.contains("confirmation")) Error(field + "confirmation (action has no confirmation)");
                    } else {
                        Check(entry, "confirmation", field, true);
                    }
                    // Without an authored verb the menu shows its own translated "Run".
                    if (action->button.empty()) {
                        if (entry.contains("button")) Error(field + "button (action has no button)");
                    } else {
                        Check(entry, "button", field);
                    }
                    return true;
                });
            }

            // Diagnostics were emitted when the catalog loaded. Walk the current
            // schema and look up its translations, rather than scanning the whole
            // schema for every JSON entry on each menu/registry snapshot. Resolve
            // against the live definitions: providers may replace/reorder controls,
            // change enum options or add/remove an action's confirmation requirement.
            void Replay(const Json& document, ModSchema& mod)
            {
                const auto object = [](const Json* parent, std::string_view key) -> const Json* {
                    if (!parent) return nullptr;
                    const auto found = parent->find(key);
                    return found != parent->end() && found->is_object() ? &*found : nullptr;
                };
                Text(document, "title", mod.title, "");
                Text(document, "description", mod.description, "", true, true);
                const auto* groups = object(&document, "groups");
                const auto* settings = object(&document, "settings");
                const auto* actions = object(&document, "actions");
                for (auto& group : mod.groups) {
                    if (const auto* entry = object(groups, group.id)) Text(*entry, "label", group.label, "");
                    if (!settings && !actions) continue;
                    for (auto& control : group.controls) {
                        if (auto* setting = std::get_if<SettingDefinition>(&control)) {
                            const auto* entry = object(settings, setting->key);
                            if (!entry) continue;
                            Text(*entry, "label", setting->label, "");
                            Text(*entry, "hint", setting->hint, "", true, true);
                            if (!setting->enabledWhen.empty()) Text(*entry, "disabledHint", setting->disabledHint, "", true);
                            const auto* labels = object(entry, "optionLabels");
                            auto* definition = std::get_if<EnumDefinition>(&setting->definition);
                            if (labels && definition) for (auto& option : definition->options) {
                                const auto label = labels->find(option.value);
                                if (label != labels->end() && ValidText(*label, false, false)) option.label = label->get<std::string>();
                            }
                        } else if (auto* action = std::get_if<ActionDefinition>(&control)) {
                            const auto* entry = object(actions, action->id);
                            if (!entry) continue;
                            Text(*entry, "label", action->label, "");
                            Text(*entry, "hint", action->hint, "", true, true);
                            if (!action->enabledWhen.empty()) Text(*entry, "disabledHint", action->disabledHint, "", true);
                            if (!action->confirmation.empty()) Text(*entry, "confirmation", action->confirmation, "", true);
                            if (!action->button.empty()) Text(*entry, "button", action->button, "");
                        }
                    }
                }
                if (const auto* hotkeys = object(&document, "hotkeys")) for (auto& hotkey : mod.hotkeys) {
                    const auto* entry = object(hotkeys, hotkey.id);
                    if (!entry) continue;
                    Text(*entry, "label", hotkey.label, "");
                    if (!hotkey.context.empty()) Text(*entry, "context", hotkey.context, "");
                }
                // A contextual hotkey's slot settings show the hotkey's label and context.
                if (std::ranges::none_of(mod.hotkeys, [](const HotkeyDefinition& hotkey) { return !hotkey.context.empty(); })) return;
                for (auto& group : mod.groups) for (auto& control : group.controls) {
                    auto* setting = std::get_if<SettingDefinition>(&control);
                    auto* key = setting ? std::get_if<KeyDefinition>(&setting->definition) : nullptr;
                    if (!key || key->contextualAction.empty()) continue;
                    const auto hotkey = std::ranges::find(mod.hotkeys, key->contextualAction, &HotkeyDefinition::id);
                    if (hotkey == mod.hotkeys.end()) continue;
                    setting->label = hotkey->label;
                    key->contextLabel = hotkey->context;
                }
            }

            // By folded key.
            Messages OwnText(const Json& document)
            {
                Messages result;
                const auto entries = document.find("text");
                if (entries == document.end()) return result;
                if (!entries->is_object()) {
                    Error("text");
                    return result;
                }
                for (const auto& [key, value] : entries->items()) {
                    if (key.empty() || !ValidText(value, true, false) || !result.emplace(FoldAscii(key), value.get<std::string>()).second) {
                        Error("text/" + key);
                    }
                }
                return result;
            }

            void Interface(const Json& document, std::string_view mod, Messages& ui)
            {
                if (auto messages = document.find("ui"); messages != document.end()) {
                    if (mod != "osfsettings" || !messages->is_object()) { Error("ui"); return; }
                    for (const auto& [key, value] : messages->items()) {
                        auto target = ui.find(key);
                        if (target == ui.end() || !ValidText(value, true, false)) { 
                            Error("ui/" + key); 
                            continue; 
                        }
                        const auto placeholders = Placeholders(value.get_ref<const std::string&>());
                        if (!placeholders || placeholders != Placeholders(target->second)) { 
                            Error("ui/" + key + " (placeholders)"); 
                            continue; 
                        }
                        target->second = value.get<std::string>();
                    }
                }
            }
        };

        std::atomic<std::shared_ptr<const Catalog>>& Current()
        {
            static auto* current = new std::atomic<std::shared_ptr<const Catalog>>(std::make_shared<Catalog>());
            return *current;
        }
    }

    namespace
    {
        std::atomic_bool g_initialized{ false };
    }

    bool Initialized() { return g_initialized.load(std::memory_order_acquire); }
    void MarkInitialized() { g_initialized.store(true, std::memory_order_release); }

    std::string NormalizeLanguage(std::string_view language)
    {
        if (language.size() > 32 || !IsValidIdentifier(language)) return "en";
        return FoldAscii(language);
    }

    std::string Format(std::string_view text, std::initializer_list<std::pair<std::string_view, std::string_view>> arguments)
    {
        std::string result;
        for (std::size_t i = 0; i < text.size();) {
            const auto end = text[i] == '{' ? text.find('}', i + 1) : text.npos;
            if (end != text.npos) {
                const auto name = text.substr(i + 1, end - i - 1);
                const auto argument = std::ranges::find(arguments, name, &std::pair<std::string_view, std::string_view>::first);
                if (argument != arguments.end()) { 
                    result += argument->second; 
                    i = end + 1; 
                    continue; 
                }
            }
            result += text[i++];
        }
        return result;
    }

    struct Catalog::Overlays : std::map<std::string, std::vector<Json>, std::less<>> {};

    struct Catalog::Texts
    {
        struct File
        {
            std::string language;
            Messages messages;
        };
        std::map<std::string, std::vector<File>, std::less<>> mods; // English first.
        std::mutex reportedMutex;
        std::set<std::pair<std::string, std::string>> reported; // Mod and key of the problems the log already has.
    };

    Catalog::Catalog() : m_ui(Json::parse(English).at("ui").get<Messages>()) {}

    Catalog::Catalog(const std::filesystem::path& directory, std::string_view language, std::span<const ModSettings> mods) : Catalog()
    {
        m_language = NormalizeLanguage(language);
        m_overlays = std::make_shared<Overlays>();
        m_texts = std::make_shared<Texts>();
        // Validate against the schemas registered now; Apply re-resolves every entry against the live schema.
        std::map<std::string_view, const ModSchema*, std::less<>> schemas;
        for (const auto& mod : mods) schemas.try_emplace(mod.schema.id, &mod.schema);
        // Interface messages must work even when the OSF hotkey schema is absent.
        const ModSchema interfaceSchema{ .id = "osfsettings" };
        const bool interfaceOnly = schemas.try_emplace(interfaceSchema.id, &interfaceSchema).second;
        // A mod without a settings page has no schema, only text of its own.
        const auto load = [&](const std::string& locale, std::string_view id, const ModSchema* schema) {
            const auto file = directory / locale / (std::string(id) + ".json");
            try {
                if (!std::filesystem::exists(file)) return;
                std::ifstream input(file, std::ios::binary);
                if (!input) { m_errors.push_back({ file, "cannot open translation catalog" }); return; }
                std::vector<std::set<std::string>> keys;
                auto document = Json::parse(input, [&](int depth, Json::parse_event_t event, Json& value) {
                    if (event == Json::parse_event_t::object_start) {
                        if (keys.size() <= static_cast<std::size_t>(depth + 1)) keys.resize(depth + 2);
                        keys[depth + 1].clear();
                    } else if (event == Json::parse_event_t::key && !keys[depth].insert(value.get<std::string>()).second) {
                        throw std::runtime_error("duplicate translation field: " + value.get<std::string>());
                    }
                    return true;
                });
                if (!document.is_object()) { m_errors.push_back({ file, "translation catalog must be an object" }); return; }
                if (document.contains("version") && (!document["version"].is_number_integer() || document["version"] != 1)) {
                    m_errors.push_back({ file, "translation version must be integer 1" }); return;
                }
                Overlay overlay{ file, &m_errors };
                m_texts->mods[std::string(id)].push_back({ locale, overlay.OwnText(document) });
                if (!schema) return;
                overlay.Fields(document, { "version", "title", "description", "groups", "settings", "hotkeys", "actions", "text", "ui" }, "");
                overlay.Interface(document, id, m_ui);
                if (interfaceOnly && id == "osfsettings") return;
                document.erase("text");
                document.erase("ui");
                overlay.Validate(document, *schema);
                (*m_overlays)[std::string(id)].push_back(std::move(document));
            } catch (const std::exception& error) { m_errors.push_back({ file, error.what() }); }
        };
        for (const auto& locale : m_language == "en" ? std::vector<std::string>{ "en" } : std::vector<std::string>{ "en", m_language }) {
            for (const auto& [id, schema] : schemas) load(locale, id, schema);
            try {
                std::error_code ignored; // Most languages have no directory.
                for (const auto& entry : std::filesystem::directory_iterator(directory / locale, ignored)) {
                    const auto name = entry.path().filename().u8string();
                    const auto file = FoldAscii({ reinterpret_cast<const char*>(name.data()), name.size() });
                    if (!file.ends_with(".json")) continue;
                    const auto id = std::string_view(file).substr(0, file.size() - 5);
                    if (IsValidModId(id) && !schemas.contains(id)) load(locale, id, nullptr);
                }
            } catch (const std::exception& error) { m_errors.push_back({ directory / locale, error.what() }); }
        }
    }

    Translation Catalog::Translate(std::string_view mod, std::string_view key, std::string_view english) const
    {
        Translation result{ .text = std::string(english) };
        if (!m_texts) return result;
        const auto files = m_texts->mods.find(FoldAscii(mod));
        if (files == m_texts->mods.end()) return result;
        const auto id = FoldAscii(key);
        const Texts::File* incomplete{};
        for (const auto& file : files->second | std::views::reverse) {
            const auto found = file.messages.find(id);
            if (found != file.messages.end() && SamePlaceholders(found->second, english)) {
                result.text = found->second;
                break;
            }
            // An English catalog only needs the texts it rewords.
            if (!incomplete && (found != file.messages.end() || file.language != "en")) incomplete = &file;
        }
        if (incomplete) {
            std::scoped_lock lock(m_texts->reportedMutex);
            if (m_texts->reported.emplace(files->first, id).second) {
                result.problem = incomplete->language + "/" + files->first + ".json: text/" + std::string(key) +
                    (incomplete->messages.contains(id) ? " needs the placeholders of the English text: " : " is missing: ") + std::string(english);
            }
        }
        return result;
    }

    void Catalog::Apply(ModSchema& schema) const
    {
        if (!m_overlays) return;
        if (const auto found = m_overlays->find(schema.id); found != m_overlays->end()) {
            for (const auto& document : found->second) {
                Overlay{ {}, nullptr }.Replay(document, schema);
            }
        }
    }

    std::shared_ptr<const Catalog> Get() { return Current().load(); }
    void Publish(std::shared_ptr<const Catalog> catalog) { Current().store(std::move(catalog)); }
    std::string Text(std::string_view key)
    {
        const auto catalog = Get();
        const auto found = catalog->UI().find(key);
        return found == catalog->UI().end() ? std::string(key) : found->second;
    }
    std::string Text(std::string_view key, std::initializer_list<std::pair<std::string_view, std::string_view>> arguments) { return Format(Text(key), arguments); }
}
