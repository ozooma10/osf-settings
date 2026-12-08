#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace OSFSettings::GameplayOptionCommit
{
    struct BatchEntry
    {
        std::uint32_t id{};
        std::uint32_t type{};
        std::uint32_t value{};
    };

    struct BatchResult
    {
        bool available{};
        std::size_t applied{};
        std::size_t unchanged{};
        std::size_t skipped{};
        std::size_t failed{};
        std::vector<std::uint32_t> appliedIds;
    };

    // Call only from the menu's native UI callback, with an engine-published choice index.
    // Completes the native edit and save dispatch; Papyrus listeners run independently.
    [[nodiscard]] bool Commit(std::uint32_t id, std::uint32_t type, std::uint32_t value);

    // Call only from the menu's native UI callback. Sets all changed options and flushes once.
    [[nodiscard]] BatchResult CommitBatch(std::span<const BatchEntry> entries);
}
