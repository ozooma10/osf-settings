#include "SFSE/Impl/PCH.h"
#include "RE/B/BSInputDeviceManager.h"
#include "OfflineKeyboard.h"

#include <fstream>
#include <stdexcept>
#include <string>

namespace
{
    std::wstring keyboardTable;
}

void LoadOfflineKeyboardTable(const std::filesystem::path& path)
{
    std::ifstream table(path, std::ios::binary | std::ios::ate);
    if (!table || table.tellg() <= 0 || table.tellg() % sizeof(wchar_t) != 0)
        throw std::runtime_error("Cannot read UTF-16 keyboard table: " + path.string());
    keyboardTable.resize(static_cast<std::size_t>(table.tellg()) / sizeof(wchar_t));
    table.seekg(0);
    if (!table.read(reinterpret_cast<char*>(keyboardTable.data()), keyboardTable.size() * sizeof(wchar_t)))
        throw std::runtime_error("Cannot read UTF-16 keyboard table: " + path.string());
}

// KeyNames.cpp uses the keyboard table when the game input manager is absent.
namespace RE
{
    BSInputDeviceManager* BSInputDeviceManager::GetSingleton() { return nullptr; }
}

namespace REL
{
    IDDB::IDDB() = default;

    std::uint64_t IDDB::offset(std::uint64_t id) const
    {
        if (id != RE::ID::BSWin32KeyboardDevice::KeyNameTable.id())
            throw std::runtime_error("Unexpected engine relocation in offline tool: " + std::to_string(id));
        if (keyboardTable.empty())
            throw std::runtime_error("Named keyboard defaults require keyboard-table.utf16");
        return reinterpret_cast<std::uintptr_t>(keyboardTable.c_str()) - REX::FModule::GetExecutingModule().GetBaseAddress();
    }
}
