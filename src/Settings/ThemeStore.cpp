#include "ThemeStore.h"
#include "Persistence/AtomicFile.h"
#include "SettingsSchema.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace OSFSettings
{
    namespace
    {
        using Json = nlohmann::json;
        constexpr std::string_view roles[]{
            "background", "ink", "text", "muted", "selectionFill", "selectionText", "selectionMuted", "selectionAccent",
            "row", "rowHover", "sidebar", "sidebarBorder", "panel", "panelHover", "panelBorder", "line", "sectionRule",
            "keycapBorder", "orbitLine", "arrow", "selectionArrow", "accent", "reserved", "issueError", "issueWarning",
            "warningPressed", "ornamentGold", "ornamentBlue", "ornamentRed", "moreBadge", "modalShade", "feedbackOverride", "nativeBacking"
        };

        std::string FileName(const std::filesystem::path& path)
        {
            const auto utf8 = path.u8string();
            return {utf8.begin(), utf8.end()};
        }

        Json Read(const std::filesystem::path& path)
        {
            std::ifstream input(path, std::ios::binary);
            if (!input) throw std::runtime_error("Cannot open file");
            return Json::parse(input);
        }

        std::uint32_t Color(const Json& value, const std::string& field)
        {
            if (value.is_string()) {
                const auto& s = value.get_ref<const std::string&>();
                if (s.size() == 7 && s.front() == '#') {
                    std::uint32_t rgb{};
                    const auto end = s.data() + s.size();
                    const auto result = std::from_chars(s.data() + 1, end, rgb, 16);
                    if (result.ec == std::errc{} && result.ptr == end) return rgb;
                }
            }
            throw std::runtime_error(field + " must be a #RRGGBB color");
        }

        double Luminance(std::uint32_t rgb)
        {
            const auto channel = [&](int shift) {
                const double c = ((rgb >> shift) & 255) / 255.0;
                return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
            };
            return 0.2126 * channel(16) + 0.7152 * channel(8) + 0.0722 * channel(0);
        }

        MenuTheme Parse(const std::filesystem::path& path)
        {
            MenuTheme theme;
            theme.id = FileName(path.stem());
            if (!IsValidModId(theme.id) || theme.id == "default" || theme.id == "custom")
                throw std::runtime_error("Invalid or reserved theme filename");
            const Json doc = Read(path);
            if (!doc.is_object() || !doc.contains("schemaVersion") || !doc.at("schemaVersion").is_number_integer() || doc.at("schemaVersion") != 1)
                throw std::runtime_error("schemaVersion must be 1");
            for (const auto& [key, unused] : doc.items())
                if (key != "schemaVersion" && key != "name" && key != "colors") throw std::runtime_error("Unknown field: " + key);
            if (!doc.contains("name") || !doc.at("name").is_string()) throw std::runtime_error("name must be a string");
            theme.name = doc.at("name").get<std::string>();
            if (theme.name.find_first_not_of(' ') == std::string::npos || !IsValidString(theme.name, StringDefinition::MaxLength))
                throw std::runtime_error("name must be nonempty single-line text");
            if (!doc.contains("colors") || !doc.at("colors").is_object()) throw std::runtime_error("colors must be an object");
            for (const auto& [key, value] : doc.at("colors").items()) {
                if (key == "badges") {
                    if (!value.is_array() || value.size() != 6) throw std::runtime_error("colors.badges must contain six colors");
                    auto& badges = theme.badges.emplace();
                    for (size_t i = 0; i < badges.size(); ++i) badges[i] = Color(value[i], "colors.badges[" + std::to_string(i) + "]");
                } else {
                    if (std::ranges::find(roles, key) == std::end(roles)) throw std::runtime_error("Unknown color: colors." + key);
                    theme.colors.emplace(key, Color(value, "colors." + key));
                }
            }
            // Resolve the same stock pairs as MenuPalette before admitting a theme to the selector.
            const auto contrast = [&](const char* fg, unsigned stockFg, const char* bg, unsigned stockBg) {
                const auto luminance = [&](const char* key, unsigned stock) {
                    const auto it = theme.colors.find(key);
                    return Luminance(it == theme.colors.end() ? stock : it->second);
                };
                const double a = luminance(fg, stockFg), b = luminance(bg, stockBg);
                if ((std::max(a, b) + .05) / (std::min(a, b) + .05) < 4.5)
                    throw std::runtime_error(std::string("colors.") + fg + " and colors." + bg + " need at least 4.5:1 contrast");
            };
            contrast("text", 0xF1F2EC, "background", 0x08151C);
            contrast("text", 0xF1F2EC, "row", 0x24363F);
            contrast("selectionText", 0x08151C, "selectionFill", 0xF1F2EC);
            return theme;
        }
    }

    void ThemeStore::Load(const std::filesystem::path& directory, const std::filesystem::path& userData)
    {
        m_installed.clear();
        m_errors.clear();
        m_preferred = "default";
        m_preferences = userData / "preferences" / "appearance.json";
        std::error_code ec;
        if (std::filesystem::exists(directory, ec)) {
            for (std::filesystem::directory_iterator it(directory, ec), end; it != end && !ec; it.increment(ec)) {
                const auto& path = it->path();
                if (FoldAscii(FileName(path.extension())) != ".json") continue;
                try {
                    if (it->is_regular_file()) m_installed.push_back(Parse(path));
                } catch (const std::exception& e) { m_errors[FileName(path.filename())] = e.what(); }
            }
        }
        if (ec) m_errors["themes/"] = ec.message();
        std::ranges::sort(m_installed, [](const MenuTheme& a, const MenuTheme& b) {
            const auto x = FoldAscii(a.name), y = FoldAscii(b.name);
            return x == y ? a.id < b.id : x < y;
        });
        try {
            if (std::filesystem::exists(m_preferences)) {
                const auto id = Read(m_preferences).at("theme").get<std::string>();
                if (!IsValidModId(id) || id == "custom") throw std::runtime_error("Invalid saved theme ID");
                m_preferred = id;
            }
        } catch (const std::exception& e) { m_errors["preferences/appearance.json"] = e.what(); }
    }

    const MenuTheme* ThemeStore::Find(std::string_view id) const
    {
        const auto it = std::ranges::find(m_installed, id, &MenuTheme::id);
        return it == m_installed.end() ? nullptr : &*it;
    }

    const MenuTheme* ThemeStore::Active() const { return Find(m_preferred); }

    bool ThemeStore::Select(std::string_view id, std::string& error)
    {
        if (id != "default" && !Find(id)) { error = "Unknown theme ID"; return false; }
        if (id == m_preferred && !HasPreferenceError()) return true;
        if (!Persistence::WriteAtomic(m_preferences, Json{{"theme", std::string(id)}}.dump(2) + "\n", error)) return false;
        m_preferred = id;
        m_errors.erase("preferences/appearance.json");
        return true;
    }
}
