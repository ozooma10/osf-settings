#pragma once

#include "SettingsSchema.h"

#include <initializer_list>
#include <map>
#include <memory>
#include <span>

namespace OSFSettings::Localization
{
    using Messages = std::map<std::string, std::string, std::less<>>;

    std::string NormalizeLanguage(std::string_view language);
    std::string Format(std::string_view text, std::initializer_list<std::pair<std::string_view, std::string_view>> arguments);

    struct Translation
    {
        std::string text; // The English text when no catalog has one that fits.
        std::string problem; // For the log, once per text. Empty when there is nothing new to say.
    };

    class Catalog
    {
    public:
        Catalog();
        Catalog(const std::filesystem::path& directory, std::string_view language, std::span<const ModSettings> mods);
        void Apply(ModSchema& schema) const;
        // A mod's own on-screen text. The case of the mod and key does not count, as Papyrus does not keep it.
        Translation Translate(std::string_view mod, std::string_view key, std::string_view english) const;
        const Messages& UI() const { return m_ui; }
        const std::string& Language() const { return m_language; }
        const std::vector<SettingsLoadError>& Errors() const { return m_errors; }

    private:
        Messages m_ui;
        struct Overlays;
        std::shared_ptr<Overlays> m_overlays; // Validated catalog documents per mod, English first.
        struct Texts;
        std::shared_ptr<Texts> m_texts;
        std::string m_language{ "en" };
        std::vector<SettingsLoadError> m_errors;
    };

    std::shared_ptr<const Catalog> Get();
    void Publish(std::shared_ptr<const Catalog> catalog);
    std::string Text(std::string_view key);
    std::string Text(std::string_view key, std::initializer_list<std::pair<std::string_view, std::string_view>> arguments);
    void Initialize(); // Engine startup, after the stock translation resource loads.
    bool Initialized(); // True once Initialize() has applied the game's language.
    void MarkInitialized();
}

namespace OSFSettings
{
    inline std::string tr(std::string_view key)
    {
        return Localization::Text(key);
    }

    inline std::string tr(std::string_view key, std::initializer_list<std::pair<std::string_view, std::string_view>> arguments)
    {
        return Localization::Text(key, arguments);
    }
}
