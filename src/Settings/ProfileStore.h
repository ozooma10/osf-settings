#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace OSFSettings
{
    class SettingsService;

    namespace ProfileStore
    {
        inline constexpr std::uint32_t MaxNameBytes = 64;

        struct GameplayOptionEntry
        {
            std::string plugin;    // Lowercase plugin filename, e.g. "starfield.esm"
            std::string localId;   // Lowercase hex local FormID, e.g. "2b1f3a"
            std::uint32_t index{}; // Engine choice index
            std::string title;     // Optional display title for human readability
            std::string choice;    // Optional choice label for human readability
        };

        struct ProfileSummary
        {
            std::string id;
            std::string name;
            std::string updatedAt;
            std::size_t modCount{};
            std::size_t settingCount{};
            std::size_t gameplayCount{};
        };

        struct SaveResult
        {
            bool ok{};
            std::string id;
            std::string name;
            std::string error;
            std::size_t modCount{};
            std::size_t settingCount{};
            std::size_t gameplayCount{};
            bool preservedGameplay{};
        };

        struct LoadResult
        {
            bool ok{};
            std::string id;
            std::string name;
            std::string error;
            std::size_t appliedSettings{};
            std::size_t unchangedSettings{};
            std::size_t skippedSettings{};
            std::size_t failedMods{};
            std::vector<GameplayOptionEntry> gameplayOptions;
        };

        struct DeleteResult
        {
            bool ok{};
            std::string name;
            std::string error;
        };

        [[nodiscard]] bool IsValidProfileId(std::string_view id);
        [[nodiscard]] std::optional<std::string> NormalizeName(std::string_view raw);

        [[nodiscard]] std::vector<ProfileSummary> List(const std::filesystem::path& profilesDir);

        [[nodiscard]] SaveResult SaveNew(const std::filesystem::path& profilesDir, SettingsService& service,
            std::string_view name, std::optional<std::span<const GameplayOptionEntry>> gameplayOptions);

        [[nodiscard]] SaveResult Update(const std::filesystem::path& profilesDir, SettingsService& service,
            std::string_view id, std::optional<std::span<const GameplayOptionEntry>> gameplayOptions);

        [[nodiscard]] LoadResult Load(const std::filesystem::path& profilesDir, SettingsService& service,
            std::string_view id);

        [[nodiscard]] DeleteResult Delete(const std::filesystem::path& profilesDir, std::string_view id);
    }
}
