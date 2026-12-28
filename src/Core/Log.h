#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace spdlog::sinks
{
    class sink;
}

namespace OSFSettings::Log
{
    struct File
    {
        std::shared_ptr<spdlog::sinks::sink> sink;  // null when no file could be opened
        std::vector<std::string>             failures;
    };

    // Opens "<name>.log" and keeps the previous one as "<name>.1.log". If another process holds either file,
    // uses "<name> (2).log" or "<name> (3).log" and leaves the held file untouched.
    [[nodiscard]] File OpenFile(const std::filesystem::path& directory, std::string_view name);

    // Replaces CommonLibSF's log setup, which throws out of the noexcept SFSE::Init when the file is held and so
    // aborts the game. Call after SFSE::Init with .log = false. Only the first call has an effect.
    void Initialize();
}
