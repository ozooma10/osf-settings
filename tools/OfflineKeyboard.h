#pragma once

#include <filesystem>

// Install the game's extracted UTF-16 keyboard-name table before parsing schemas.
void LoadOfflineKeyboardTable(const std::filesystem::path& path);
