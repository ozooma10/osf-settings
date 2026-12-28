#include "NativeHotkeys.h"
#include "HotkeyInputState.h"
#include "Settings/SettingsService.h"
#include "RE/C/ControlMap.h"
#include "RE/U/UserEvents.h"
#include "KeyNames.h"
#include "HotkeyBindingMigration.h"
#include "REL/FHookStore.h"
#include "REL/THook.h"

#include <atomic>
#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace OSFSettings::NativeHotkeys
{
    namespace
    {
        constexpr std::ptrdiff_t kParseMappingsCallOffset = 0x45; // Parser call inside LoadMappings.
        constexpr std::uint32_t kUnbound = KeyBinding::Unbound;
        constexpr std::ptrdiff_t kApplyCustomMappingsCallOffset = 0x12A;

        using ParseHook = REL::THook<void(RE::ControlMap*, const char*)>;
        using CustomBlockHook = REL::THook<void(RE::ControlMap*, std::uint8_t, const char*)>;
        std::optional<ParseHook>& ParseHookSlot()
        {
            (void)REL::FHookStore::GetSingleton();
            static std::optional<ParseHook> hook;
            return hook;
        }
        std::optional<CustomBlockHook>& CustomBlockHookSlot()
        {
            (void)REL::FHookStore::GetSingleton();
            static std::optional<CustomBlockHook> hook;
            return hook;
        }
        std::string g_hotkeyDefinitions;
        std::map<std::string, Action, std::less<>> g_actions;
        std::vector<std::string> g_registeredActions;
        std::atomic_bool g_hasDialogueActions{};

        bool ExtensionVisible(std::string_view mod)
        {
            return SettingsService::Get().Inspect(mod, [](const ModSettings* settings) {
                return settings && !settings->schema.hidden;
            });
        }

        void HookedParseMappings(RE::ControlMap* map, const char* vanilla)
        {
            const auto definitions = g_hotkeyDefinitions + vanilla;
            (*ParseHookSlot())(map, definitions.c_str());
        }

        void HookedApplyCustomMappings(RE::ControlMap* map, std::uint8_t device, const char* block)
        {
            std::optional<std::string> replacement;
            if (device == 0) {
                const auto size = (static_cast<unsigned char>(block[1]) << 8) | static_cast<unsigned char>(block[2]);
                if (size >= 3 && size <= 0x4000) {
                    replacement = RepairLegacyHotkeyBindings({block, static_cast<std::size_t>(size)}, g_registeredActions);
                    if (replacement) {
                        REX::INFO("Hotkeys: migrated legacy saved bindings");
                    }
                }
            }
            // The complete device block goes through native loading exactly once; the caller still resolves links and sorts. Never rewrite the file.
            (*CustomBlockHookSlot())(map, device, replacement ? replacement->c_str() : block);
        }
    }

    bool Install()
    {
        // Native identities must exist before ControlMap loads, including optional extensions
        // whose hosts can register and unregister later.
        HotkeyInputState::Declarations declarations;
        const auto mods = SettingsService::Get().Snapshot();
        for (const auto& mod : *mods) {
            const auto& schema = *mod.schema;
            auto& targets = declarations[schema.id];
            for (const auto& hotkey : schema.hotkeys) {
                const auto event = EventName(schema.id, hotkey.id);
                auto& target = targets[hotkey.id];
                target = hotkey.menu ? HotkeyInputState::Target::Menu : HotkeyInputState::Target::Invalid;
                if (!hotkey.bindingKey.empty()) {
                    target = HotkeyInputState::Target::Callback;
                    g_actions.emplace(event, Action{ event, schema.id, hotkey.id, {}, schema.extendsOptional ? &ExtensionVisible : nullptr, true });
                    continue; // The translator supplies this name only during its context.
                }
                const auto key = hotkey.defaultKey ? GetKeyboardVirtualKey(*hotkey.defaultKey) : kUnbound;
                if (key == kUnknownKey) {
                    REX::ERROR("Hotkeys: unknown default key '{}' for {}", *hotkey.defaultKey, event);
                    continue;
                }
                // Pause's mask keeps text and context suppression without tying callbacks to walking or jumping.
                // A zero mask bypasses both checks and also fires in PauseMenu on 1.16.244.
                constexpr auto mask = RE::USER_EVENT_FLAG::TabMenuMaybe;
                // Explicit primary identity stays stable even when the default is unbound.
                const auto keyboard = std::format("{:#x}*0", key);
                g_hotkeyDefinitions += RE::ControlMap::FormatMappingRow(event.c_str(), keyboard.c_str(), "0xff", "0xff",
                    true, false, true, static_cast<std::uint32_t>(mask), 0u, false);
                g_actions.emplace(event, Action{ event, schema.id, hotkey.id, hotkey.menu,
                    schema.extendsOptional ? &ExtensionVisible : nullptr, false, hotkey.allowInDialogue });
                if (hotkey.allowInDialogue) {
                    g_hasDialogueActions.store(true, std::memory_order_relaxed);
                }
                g_registeredActions.push_back(event);
                if (!hotkey.menu) {
                    target = HotkeyInputState::Target::Callback;
                }
            }
        }
        bool migrationAvailable = true;
        if (!g_hotkeyDefinitions.empty()) {
            auto& parseHook = ParseHookSlot();
            parseHook.emplace("Hotkeys::ParseMappings", RE::ID::ControlMap::LoadMappings, kParseMappingsCallOffset, &HookedParseMappings);
            if (!parseHook->Init() || !parseHook->Enable()) {
                parseHook.reset();
                g_actions.clear();
                g_registeredActions.clear();
                g_hasDialogueActions.store(false, std::memory_order_relaxed);
                return false;
            }
            REX::INFO("Hotkeys: native defaults hook installed");
            auto& customBlockHook = CustomBlockHookSlot();
            customBlockHook.emplace("Hotkeys::SavedBindings", RE::ID::ControlMap::LoadCustomMappings, kApplyCustomMappingsCallOffset, &HookedApplyCustomMappings);
            migrationAvailable = customBlockHook->Init() && customBlockHook->Enable();
            if (!migrationAvailable) {
                customBlockHook.reset();
                REX::ERROR("Hotkeys: saved binding migration is unavailable");
            }
        }
        HotkeyInputState::Get().Initialize(std::move(declarations));
        return migrationAvailable;
    }

    const Action* FindAction(std::string_view action)
    {
        const auto found = g_actions.find(action);
        return found != g_actions.end() ? &found->second : nullptr;
    }

    bool HasDialogueActions() noexcept
    {
        return g_hasDialogueActions.load(std::memory_order_relaxed);
    }
}
