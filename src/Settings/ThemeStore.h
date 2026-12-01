#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OSFSettings
{
    struct MenuTheme
    {
        std::string id, name;
        std::map<std::string, std::uint32_t, std::less<>> colors;
        std::optional<std::array<std::uint32_t, 6>> badges;
    };

    // Loaded at plugin startup. Selection changes occur on the menu thread.
    class ThemeStore
    {
    public:
        void Load(const std::filesystem::path& directory, const std::filesystem::path& userData);
        const std::vector<MenuTheme>& Installed() const { return m_installed; }
        const MenuTheme* Active() const; // A missing preferred pack resolves to built-in Default.
        const std::string& Preferred() const { return m_preferred; }
        // Keyed by file; a broken saved selection is reported under PreferencesFile.
        static constexpr const char* PreferencesFile = "preferences/appearance.json";
        const auto& Errors() const { return m_errors; }
        bool HasPreferenceError() const { return m_errors.contains(PreferencesFile); }
        bool Select(std::string_view id, std::string& error);

    private:
        const MenuTheme* Find(std::string_view id) const;
        std::vector<MenuTheme> m_installed;
        std::map<std::string, std::string> m_errors;
        std::filesystem::path m_preferences;
        std::string m_preferred{"default"};
    };
}
