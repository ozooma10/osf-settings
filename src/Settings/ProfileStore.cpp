#include "ProfileStore.h"
#include "Localization.h"
#include "Persistence/AtomicFile.h"
#include "SettingsJson.h"
#include "SettingsSchema.h"
#include "SettingsService.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>

namespace OSFSettings::ProfileStore
{
    namespace
    {
        constexpr std::string_view kExcludedMod = "osfsettings";

        bool IsAsciiSpace(char c)
        {
            return c == ' ' || c == '\t' || c == '\r' || c == '\n';
        }

        std::uint32_t Fnv1a32(std::string_view text)
        {
            std::uint32_t hash = 2166136261u;
            for (const unsigned char c : text) {
                hash ^= c;
                hash *= 16777619u;
            }
            return hash;
        }

        bool IsHexId(std::string_view text)
        {
            if (text.empty() || text.size() > 8) return false;
            return std::ranges::all_of(text, [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        }

        std::string CurrentUtcTimestamp()
        {
            const auto now = std::chrono::system_clock::now();
            const std::time_t raw = std::chrono::system_clock::to_time_t(now);
            std::tm utc{};
            if (::gmtime_s(&utc, &raw) != 0) return {};
            return std::format("{:04d}-{:02d}-{:02d}T{:02d}:{:02d}:{:02d}Z",
                utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min, utc.tm_sec);
        }

        std::string Slugify(std::string_view name)
        {
            std::string slug;
            slug.reserve(std::min<std::size_t>(name.size(), 48));
            bool lastDash = true;
            for (const unsigned char c : name) {
                if (slug.size() >= 48) break;
                if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                    slug.push_back(static_cast<char>(c));
                    lastDash = false;
                } else if (c >= 'A' && c <= 'Z') {
                    slug.push_back(static_cast<char>(c + ('a' - 'A')));
                    lastDash = false;
                } else if (!lastDash) {
                    slug.push_back('-');
                    lastDash = true;
                }
            }
            while (!slug.empty() && slug.back() == '-') slug.pop_back();
            return slug;
        }

        std::string AllocateId(const std::filesystem::path& profilesDir, std::string_view name)
        {
            const auto slug = Slugify(name);
            const auto hash = std::format("{:08x}", Fnv1a32(name));
            std::error_code ec;
            if (!slug.empty() && IsValidProfileId(slug) && !std::filesystem::exists(profilesDir / (slug + ".json"), ec) && !ec) {
                return slug;
            }
            const std::string base = !slug.empty() ? (slug + "-" + hash) : ("profile-" + hash);
            if (IsValidProfileId(base) && !std::filesystem::exists(profilesDir / (base + ".json"), ec) && !ec) {
                return base;
            }
            for (std::uint32_t suffix = 2; suffix < 1000; ++suffix) {
                auto candidate = base + "-" + std::to_string(suffix);
                if (IsValidProfileId(candidate) && !std::filesystem::exists(profilesDir / (candidate + ".json"), ec) && !ec) {
                    return candidate;
                }
            }
            return {};
        }

        enum class ParseMode { Summary, ForLoad, ForUpdateGameplay };

        std::optional<std::uint32_t> ParseUint32(const nlohmann::json& value)
        {
            if (value.is_number_unsigned()) {
                const auto n = value.get<std::uint64_t>();
                if (n <= UINT32_MAX) return static_cast<std::uint32_t>(n);
            } else if (value.is_number_integer()) {
                const auto n = value.get<std::int64_t>();
                if (n >= 0 && n <= UINT32_MAX) return static_cast<std::uint32_t>(n);
            }
            return std::nullopt;
        }

        struct ParsedProfile
        {
            ProfileSummary summary;
            nlohmann::json settings = nlohmann::json::object();
            nlohmann::json gameplayJson = nlohmann::json::object();
            std::vector<GameplayOptionEntry> gameplayOptions;
        };

        std::optional<ParsedProfile> ParseProfileFile(const std::filesystem::path& path, std::string_view id, ParseMode mode, std::string& error)
        {
            try {
                std::ifstream input(path);
                if (!input) {
                    error = "cannot open profile file";
                    return std::nullopt;
                }
                const auto doc = nlohmann::json::parse(input);
                if (!doc.is_object()) {
                    error = "profile root must be an object";
                    return std::nullopt;
                }
                const auto version = doc.find("formatVersion");
                if (version == doc.end() || !version->is_number_integer() || version->get<std::int64_t>() != 1) {
                    error = "profile formatVersion must be 1";
                    return std::nullopt;
                }

                ParsedProfile parsed;
                parsed.summary.id = std::string(id);
                if (const auto name = doc.find("name"); name != doc.end() && name->is_string()) {
                    if (const auto normalized = NormalizeName(name->get<std::string>())) {
                        parsed.summary.name = *normalized;
                    }
                }
                if (parsed.summary.name.empty()) parsed.summary.name = std::string(id);

                if (const auto updated = doc.find("updatedAt"); updated != doc.end() && updated->is_string()) {
                    const auto text = updated->get<std::string>();
                    if (IsValidString(text, 64)) parsed.summary.updatedAt = text;
                }

                if (const auto settings = doc.find("settings"); settings != doc.end()) {
                    if (!settings->is_object()) {
                        error = "profile settings must be an object";
                        return std::nullopt;
                    }
                    for (const auto& [modId, values] : settings->items()) {
                        if (modId == kExcludedMod || !values.is_object() || values.empty()) continue;
                        if (mode == ParseMode::ForLoad) parsed.settings[modId] = values;
                        ++parsed.summary.modCount;
                        parsed.summary.settingCount += values.size();
                    }
                }

                if (const auto gameplay = doc.find("gameplayOptions"); gameplay != doc.end()) {
                    if (!gameplay->is_object()) {
                        error = "profile gameplayOptions must be an object";
                        return std::nullopt;
                    }
                    for (const auto& [pluginRaw, optionsObj] : gameplay->items()) {
                        if (pluginRaw.empty() || !optionsObj.is_object()) continue;
                        const auto plugin = mode != ParseMode::Summary ? FoldAscii(pluginRaw) : std::string{};
                        nlohmann::json* pluginOut = nullptr;
                        if (mode == ParseMode::ForUpdateGameplay) {
                            pluginOut = &parsed.gameplayJson[plugin];
                            if (!pluginOut->is_object()) *pluginOut = nlohmann::json::object();
                        }
                        for (const auto& [localRaw, entryVal] : optionsObj.items()) {
                            if (!IsHexId(localRaw)) continue;
                            std::optional<std::uint32_t> index;
                            if (entryVal.is_object()) {
                                if (const auto idx = entryVal.find("index"); idx != entryVal.end()) index = ParseUint32(*idx);
                            } else {
                                index = ParseUint32(entryVal);
                            }
                            if (!index) continue;
                            ++parsed.summary.gameplayCount;
                            if (mode == ParseMode::Summary) continue;

                            const auto localId = FoldAscii(localRaw);
                            std::string title;
                            std::string choice;
                            if (entryVal.is_object()) {
                                if (const auto t = entryVal.find("title"); t != entryVal.end() && t->is_string()) title = t->get<std::string>();
                                if (const auto c = entryVal.find("choice"); c != entryVal.end() && c->is_string()) choice = c->get<std::string>();
                            }
                            if (mode == ParseMode::ForLoad) {
                                parsed.gameplayOptions.push_back({ plugin, localId, *index, std::move(title), std::move(choice) });
                            } else {
                                nlohmann::json normalizedEntry = { { "index", *index } };
                                if (!title.empty()) normalizedEntry["title"] = std::move(title);
                                if (!choice.empty()) normalizedEntry["choice"] = std::move(choice);
                                (*pluginOut)[localId] = std::move(normalizedEntry);
                            }
                        }
                        if (pluginOut && pluginOut->empty()) parsed.gameplayJson.erase(plugin);
                    }
                }

                return parsed;
            } catch (const std::exception& ex) {
                error = ex.what();
                return std::nullopt;
            }
        }

        nlohmann::json EncodeGameplayOptions(std::span<const GameplayOptionEntry> entries, std::size_t& count)
        {
            auto encoded = nlohmann::json::object();
            count = 0;
            for (const auto& entry : entries) {
                if (entry.plugin.empty() || !IsHexId(entry.localId)) continue;
                const auto plugin = FoldAscii(entry.plugin);
                const auto localId = FoldAscii(entry.localId);
                auto& pluginObj = encoded[plugin];
                if (!pluginObj.is_object()) pluginObj = nlohmann::json::object();
                nlohmann::json item = { { "index", entry.index } };
                if (!entry.title.empty() && IsValidString(entry.title, 256)) item["title"] = entry.title;
                if (!entry.choice.empty() && IsValidString(entry.choice, 256)) item["choice"] = entry.choice;
                if (!pluginObj.contains(localId)) ++count;
                pluginObj[localId] = std::move(item);
            }
            return encoded;
        }

        SaveResult WriteProfile(const std::filesystem::path& profilesDir, SettingsService& service,
            std::string id, std::string name, std::optional<std::span<const GameplayOptionEntry>> gameplayOptions,
            const nlohmann::json* preservedGameplay, std::size_t preservedGameplayCount)
        {
            SaveResult result;
            result.id = id;
            result.name = name;

            try {
                auto settingsJson = nlohmann::json::object();
                const auto snapshot = service.Snapshot();
                for (const auto& mod : *snapshot) {
                    if (!mod.schema || !mod.values) continue;
                    if (mod.schema->id == kExcludedMod || mod.schema->hidden || mod.values->empty()) continue;
                    settingsJson[mod.schema->id] = SettingsJson::EncodeValues(*mod.values);
                    ++result.modCount;
                    result.settingCount += mod.values->size();
                }

                nlohmann::json gameplayJson = nlohmann::json::object();
                if (gameplayOptions) {
                    gameplayJson = EncodeGameplayOptions(*gameplayOptions, result.gameplayCount);
                } else if (preservedGameplay && preservedGameplay->is_object() && !preservedGameplay->empty()) {
                    gameplayJson = *preservedGameplay;
                    result.gameplayCount = preservedGameplayCount;
                    result.preservedGameplay = true;
                }

                nlohmann::json document = {
                    { "formatVersion", 1 },
                    { "name", name },
                    { "updatedAt", CurrentUtcTimestamp() },
                    { "settings", std::move(settingsJson) },
                    { "gameplayOptions", std::move(gameplayJson) }
                };

                std::string error;
                const auto path = profilesDir / (id + ".json");
                if (!Persistence::WriteAtomic(path, document.dump(2) + '\n', error)) {
                    result.error = tr("profiles.saveFailed");
                    return result;
                }
                result.ok = true;
                return result;
            } catch (const std::exception&) {
                result.error = tr("profiles.saveFailed");
                return result;
            }
        }
    }

    bool IsValidProfileId(std::string_view id)
    {
        if (id.empty() || id.size() > 128 || id == "." || id == ".." || id.ends_with('.')) return false;
        const auto folded = FoldAscii(id);
        const auto base = folded.substr(0, folded.find('.'));
        if (base == "con" || base == "prn" || base == "aux" || base == "nul" ||
            (base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) && base[3] >= '0' && base[3] <= '9')) {
            return false;
        }
        return std::ranges::all_of(id, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        });
    }

    std::optional<std::string> NormalizeName(std::string_view raw)
    {
        while (!raw.empty() && IsAsciiSpace(raw.front())) raw.remove_prefix(1);
        while (!raw.empty() && IsAsciiSpace(raw.back())) raw.remove_suffix(1);
        if (raw.empty() || !IsValidString(raw, MaxNameBytes)) return std::nullopt;
        return std::string(raw);
    }

    std::vector<ProfileSummary> List(const std::filesystem::path& profilesDir)
    {
        std::vector<ProfileSummary> profiles;
        try {
            std::error_code ec;
            if (!std::filesystem::is_directory(profilesDir, ec) || ec) return profiles;

            for (std::filesystem::directory_iterator it(profilesDir, ec), end; it != end && !ec; it.increment(ec)) {
                try {
                    std::error_code entryEc;
                    if (!it->is_regular_file(entryEc) || entryEc) continue;
                    const auto& path = it->path();
                    const auto ext8 = path.extension().u8string();
                    const std::string ext(ext8.begin(), ext8.end());
                    if (FoldAscii(ext) != ".json") continue;
                    const auto stem8 = path.stem().u8string();
                    const std::string id(stem8.begin(), stem8.end());
                    if (!IsValidProfileId(id)) continue;
                    std::string error;
                    if (auto parsed = ParseProfileFile(path, id, ParseMode::Summary, error)) {
                        profiles.push_back(std::move(parsed->summary));
                    }
                } catch (const std::exception&) {
                    continue;
                }
            }

            std::ranges::sort(profiles, [](const ProfileSummary& a, const ProfileSummary& b) {
                const auto fa = FoldAscii(a.name);
                const auto fb = FoldAscii(b.name);
                if (fa != fb) return fa < fb;
                return FoldAscii(a.id) < FoldAscii(b.id);
            });
        } catch (const std::exception&) {}
        return profiles;
    }

    SaveResult SaveNew(const std::filesystem::path& profilesDir, SettingsService& service,
        std::string_view rawName, std::optional<std::span<const GameplayOptionEntry>> gameplayOptions)
    {
        SaveResult result;
        try {
            const auto name = NormalizeName(rawName);
            if (!name) {
                result.error = tr("profiles.invalidName");
                return result;
            }

            const auto folded = FoldAscii(*name);
            for (const auto& existing : List(profilesDir)) {
                if (FoldAscii(existing.name) == folded) {
                    result.error = tr("profiles.duplicateName");
                    return result;
                }
            }

            const auto id = AllocateId(profilesDir, *name);
            if (id.empty()) {
                result.error = tr("profiles.saveFailed");
                return result;
            }
            return WriteProfile(profilesDir, service, id, *name, gameplayOptions, nullptr, 0);
        } catch (const std::exception&) {
            result.error = tr("profiles.saveFailed");
            return result;
        }
    }

    SaveResult Update(const std::filesystem::path& profilesDir, SettingsService& service,
        std::string_view id, std::optional<std::span<const GameplayOptionEntry>> gameplayOptions)
    {
        SaveResult result;
        try {
            if (!IsValidProfileId(id)) {
                result.error = tr("profiles.notFound");
                return result;
            }
            const auto path = profilesDir / (std::string(id) + ".json");
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec) || ec) {
                result.error = tr("profiles.notFound");
                return result;
            }
            std::string parseError;
            const auto mode = gameplayOptions ? ParseMode::Summary : ParseMode::ForUpdateGameplay;
            const auto existing = ParseProfileFile(path, id, mode, parseError);
            if (!existing) {
                result.error = tr("profiles.loadFailed");
                return result;
            }
            return WriteProfile(profilesDir, service, std::string(id), existing->summary.name,
                gameplayOptions, &existing->gameplayJson, existing->summary.gameplayCount);
        } catch (const std::exception&) {
            result.error = tr("profiles.saveFailed");
            return result;
        }
    }

    LoadResult Load(const std::filesystem::path& profilesDir, SettingsService& service, std::string_view id)
    {
        LoadResult result;
        try {
            if (!IsValidProfileId(id)) {
                result.error = tr("profiles.notFound");
                return result;
            }
            const auto path = profilesDir / (std::string(id) + ".json");
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec) || ec) {
                result.error = tr("profiles.notFound");
                return result;
            }
            std::string parseError;
            auto parsed = ParseProfileFile(path, id, ParseMode::ForLoad, parseError);
            if (!parsed) {
                result.error = tr("profiles.loadFailed");
                return result;
            }

            const auto stats = service.ApplyModSettings(parsed->settings, kExcludedMod);
            result.ok = true;
            result.id = std::string(id);
            result.name = std::move(parsed->summary.name);
            result.appliedSettings = stats.applied;
            result.unchangedSettings = stats.unchanged;
            result.skippedSettings = stats.skipped;
            result.failedMods = stats.failedMods;
            result.gameplayOptions = std::move(parsed->gameplayOptions);
            return result;
        } catch (const std::exception&) {
            result.error = tr("profiles.loadFailed");
            return result;
        }
    }

    DeleteResult Delete(const std::filesystem::path& profilesDir, std::string_view id)
    {
        DeleteResult result;
        try {
            if (!IsValidProfileId(id)) {
                result.error = tr("profiles.notFound");
                return result;
            }
            const auto path = profilesDir / (std::string(id) + ".json");
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec) || ec) {
                result.error = tr("profiles.notFound");
                return result;
            }
            std::string parseError;
            if (const auto parsed = ParseProfileFile(path, id, ParseMode::Summary, parseError)) {
                result.name = parsed->summary.name;
            } else {
                result.name = std::string(id);
            }
            if (!std::filesystem::remove(path, ec) || ec) {
                result.error = tr("profiles.deleteFailed");
                return result;
            }
            result.ok = true;
            return result;
        } catch (const std::exception&) {
            result.error = tr("profiles.deleteFailed");
            return result;
        }
    }
}
