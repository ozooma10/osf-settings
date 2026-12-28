#include "SFSE/Impl/PCH.h"
// Exercise the production translation hook against an executable CALL5 stub.
#include "../src/Input/ContextHotkeyInput.cpp"
#include "../sdk/OSFSettings.h"
#include "Settings/SettingsService.h"
#include "RE/B/BSInputDeviceManager.h"
#include "RE/B/BSInputEnableManager.h"
#include "REL/ASM.h"
#include "REL/Trampoline.h"

#include <Windows.h>
#undef ERROR
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

RE::BSInputEnableManager::~BSInputEnableManager() = default;
extern "C" void* OSFSettings_RequestAPI(std::uint32_t, std::uint32_t*) noexcept;

namespace
{
    using namespace OSFSettings;
    using AppendFn = void (*)(RE::ControlMap*, RE::InputEvent*);

    std::byte* appendCode{};
    RE::BSInputDeviceManager* inputManager{};
    struct LayerManager final : RE::BSInputEnableManager {};
    RE::BSInputEnableManager* layerManager{};
    bool layerBusy{};
    bool layerHeld{};

    bool TryLayerLock(RE::BSSpinLock* lock)
    {
        if (lock != &layerManager->m_layerLock || layerHeld) throw std::runtime_error("unexpected layer lock");
        layerHeld = !layerBusy;
        return layerHeld;
    }

    void AcquireLayerLock(RE::BSSpinLock* lock)
    {
        if (!TryLayerLock(lock)) throw std::runtime_error("layer update during translation");
    }

    void ReleaseLayerLock(RE::BSSpinLock** lock)
    {
        if (*lock != &layerManager->m_layerLock || !layerHeld) throw std::runtime_error("unexpected layer unlock");
        layerHeld = false;
    }
    bool gameplayAllowed{ true };
    bool dialogueOpen{ false };
    bool optionalVisible{ false };
    unsigned gameplayChecks{};
    unsigned dialogueChecks{};
    unsigned originalCalls{};
    std::string simulatedName;
    std::uint8_t simulatedReason{};
    std::map<std::string, NativeHotkeys::Action, std::less<>> actions;

    class Event final : public RE::ButtonEvent
    {
    public:
        Event(DeviceType device, std::uint32_t code, float v, float held)
        {
            deviceType = device;
            eventType = EventType::kButton;
            idCode = code;
            value = v;
            heldDownSecs = held;
        }
    };

    std::uint8_t ReadDisabledByte(const RE::ButtonEvent& button) noexcept
    {
        std::uint8_t value{};
        std::memcpy(&value, &button.disabled, sizeof(value));
        return value;
    }

    void WriteDisabledByte(RE::ButtonEvent& button, std::uint8_t value) noexcept
    {
        std::memcpy(&button.disabled, &value, sizeof(value));
    }

    void OriginalTranslate(RE::ControlMap*, RE::InputEvent* event)
    {
        ++originalCalls;
        if (event && event->eventType == RE::InputEvent::EventType::kButton) {
            auto* button = static_cast<RE::ButtonEvent*>(event);
            button->strUserEvent = simulatedName.c_str();
            WriteDisabledByte(*button, simulatedReason);
        }
    }

    void GetStringEntry(RE::BSStringPool::Entry*& result, const char* text, bool)
    {
        const auto length = std::strlen(text);
        auto* storage = new std::byte[sizeof(RE::BSStringPool::Entry) + length + 1]{};
        auto* entry = std::construct_at(reinterpret_cast<RE::BSStringPool::Entry*>(storage));
        entry->_length = static_cast<std::uint32_t>(length);
        entry->_refCount = 1;
        std::memcpy(entry + 1, text, length + 1);
        result = entry;
    }

    void ReleaseStringEntry(RE::BSStringPool::Entry*& entry)
    {
        if (!entry) return;
        REX::TAtomicRef references{ entry->_refCount };
        if (--references == 0) delete[] reinterpret_cast<std::byte*>(entry);
        entry = nullptr;
    }

    struct HookFixture
    {
        ~HookFixture()
        {
            auto& hook = HotkeyInput::TranslatorHookSlot();
            if (hook) {
                hook->Disable();
                ::FlushInstructionCache(::GetCurrentProcess(), nullptr, 0);
                hook.reset();
            }
        }
    };
}

namespace OSFSettings::HotkeyInput
{
    bool GameplayInputAllowed()
    {
        ++gameplayChecks;
        return gameplayAllowed;
    }

    bool DialogueMenuOpen()
    {
        ++dialogueChecks;
        return dialogueOpen;
    }
}

namespace OSFSettings::NativeHotkeys
{
    const Action* FindAction(std::string_view action)
    {
        const auto found = actions.find(action);
        return found != actions.end() ? &found->second : nullptr;
    }
}

namespace REL
{
    IDDB::IDDB() = default;
    std::uint64_t IDDB::offset(std::uint64_t id) const
    {
        std::uintptr_t address{};
        if (id == 124084) {
            address = reinterpret_cast<std::uintptr_t>(appendCode);
        } else if (id == RE::ID::BSStringPool::GetEntry.id()) {
            address = reinterpret_cast<std::uintptr_t>(&GetStringEntry);
        } else if (id == RE::ID::BSStringPool::Entry::Release.id()) {
            address = reinterpret_cast<std::uintptr_t>(&ReleaseStringEntry);
        } else if (id == RE::ID::BSInputDeviceManager::Singleton.id()) {
            address = reinterpret_cast<std::uintptr_t>(&inputManager);
        } else if (id == RE::ID::BSInputEnableManager::Singleton.id()) {
            address = reinterpret_cast<std::uintptr_t>(&layerManager);
        } else if (id == RE::ID::BSSpinLock::Lock.id()) {
            address = reinterpret_cast<std::uintptr_t>(&AcquireLayerLock);
        } else if (id == RE::ID::BSSpinLock::TryLock.id()) {
            address = reinterpret_cast<std::uintptr_t>(&TryLayerLock);
        } else if (id == RE::ID::BSSpinLock::Unlock.id()) {
            address = reinterpret_cast<std::uintptr_t>(&ReleaseLayerLock);
        } else if (id == RE::ID::BSWin32KeyboardDevice::KeyNameTable.id()) {
            address = reinterpret_cast<std::uintptr_t>(L"Space\t20\nH\t48\n");
        } else {
            throw std::runtime_error("Unexpected relocation in dialogue_hotkey_tests: " + std::to_string(id));
        }
        return address - REX::FModule::GetExecutingModule().GetBaseAddress();
    }
}

int main()
{
    unsigned checks{};
    const auto check = [&](bool passed, const char* message) {
        if (!passed) throw std::runtime_error(message);
        ++checks;
    };
    try {
        auto& trampoline = REL::GetTrampoline();
        trampoline.create(4096);
        appendCode = static_cast<std::byte*>(trampoline.allocate(0x100));
        std::memset(appendCode, 0x90, 0x100);
        std::memcpy(appendCode, "\x48\x83\xEC\x28", 4);
        const REL::ASM::CALL5 call{
            reinterpret_cast<std::uintptr_t>(appendCode + 0xA0),
            reinterpret_cast<std::uintptr_t>(&OriginalTranslate) };
        std::memcpy(appendCode + 0xA0, &call, sizeof(call));
        std::memcpy(appendCode + 0xA5, "\x48\x83\xC4\x28\xC3", 5);
        ::FlushInstructionCache(::GetCurrentProcess(), appendCode, 0x100);
        const auto append = reinterpret_cast<AppendFn>(appendCode);
        HookFixture fixture;

        API::Client client;
        API::HotkeyLayer token{};
        using API::Status;
        std::uint32_t version{};
        auto* api = static_cast<API::ISettings*>(OSFSettings_RequestAPI(API::kBaseVersion, &version));
        check(client.Attach(api, version) &&
            client.AllowHotkeysForInputLayer(0, &token) == Status::Unavailable, "layer opt-in requires routing");
        check(HotkeyInput::InstallContextTranslation(), "translation hook installs at AppendEvent + 0xA0");

        const auto checkVisible = +[](std::string_view) { return optionalVisible; };
        actions.emplace("suit/toggle", NativeHotkeys::Action{
            "suit/toggle", "suit", "toggle", std::nullopt, nullptr, false, true });
        actions.emplace("suit/normal", NativeHotkeys::Action{
            "suit/normal", "suit", "normal", std::nullopt, nullptr, false, false });
        actions.emplace("suit/optional", NativeHotkeys::Action{
            "suit/optional", "suit", "optional", std::nullopt, checkVisible, false, true });
        actions.emplace("suit/menu", NativeHotkeys::Action{
            "suit/menu", "suit", "menu", "SuitMenu", nullptr, false, true });
        actions.emplace("suit/ctx", NativeHotkeys::Action{
            "suit/ctx", "suit", "ctx", std::nullopt, nullptr, true, true });

        auto& input = HotkeyInputState::Get();
        using Target = HotkeyInputState::Target;
        input.Initialize({
            { "suit", {
                { "toggle", Target::Callback },
                { "normal", Target::Callback },
                { "optional", Target::Callback },
                { "menu", Target::Menu },
                { "ctx", Target::Callback },
                { "advance", Target::Callback }
            } }
        });

        RE::ControlMap map{};
        const auto dispatch = [&](RE::InputEvent::DeviceType device, std::uint32_t code,
            const char* name, std::uint8_t reason, float value = 1.0F, float held = 0.0F) {
            Event ev(device, code, value, held);
            simulatedName = name;
            simulatedReason = reason;
            append(&map, &ev);
            return std::pair{ std::string(ev.strUserEvent.c_str()), ReadDisabledByte(ev) };
        };

        // Listener required before enabling.
        dialogueOpen = true;
        {
            const auto [name, reason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4);
            check(originalCalls == 1 && name == "suit/toggle" && reason == 4 && dialogueChecks == 0,
                "dialogue hotkey without any registered listener stays disabled");
        }

        unsigned calls{};
        const auto listener = +[](const char*, const char*, void* data) noexcept { ++*static_cast<unsigned*>(data); };
        check(input.Register("suit", "toggle", listener, &calls) == SettingsError::None &&
            input.Register("suit", "normal", listener, &calls) == SettingsError::None &&
            input.Register("suit", "optional", listener, &calls) == SettingsError::None &&
            input.Register("suit", "ctx", listener, &calls) == SettingsError::None &&
            input.Register("suit", "advance", listener, &calls) == SettingsError::None,
            "callbacks register cleanly");

        // Enabled in dialogue for keyboard (press, repeat, release) and gamepad.
        dialogueOpen = true;
        {
            const auto [downName, downReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4, 1.0F, 0.0F);
            const auto [heldName, heldReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4, 1.0F, 0.25F);
            const auto [upName, upReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4, 0.0F, 0.25F);
            const auto [padName, padReason] = dispatch(RE::InputEvent::DeviceType::kGamepad, 0x1000, "suit/toggle", 4, 1.0F, 0.0F);
            check(downName == "suit/toggle" && downReason == 0 &&
                heldName == "suit/toggle" && heldReason == 0 &&
                upName == "suit/toggle" && upReason == 0 &&
                padName == "suit/toggle" && padReason == 0 && dialogueChecks == 4,
                "dialogue opt-in clears reason 4 for keyboard press/hold/release and gamepad buttons");
        }

        // Mouse and non-button events stay untouched.
        dialogueChecks = 0;
        {
            const auto [mouseName, mouseReason] = dispatch(RE::InputEvent::DeviceType::kMouse, 0, "suit/toggle", 4);
            check(mouseName == "suit/toggle" && mouseReason == 4 && dialogueChecks == 0,
                "mouse buttons are never re-enabled by regular dialogue hotkeys");
            Event nonButton(RE::InputEvent::DeviceType::kKeyboard, 0x48, 1.0F, 0.0F);
            nonButton.eventType = RE::InputEvent::EventType::kChar;
            nonButton.strUserEvent = "suit/toggle";
            WriteDisabledByte(nonButton, 4);
            append(&map, &nonButton);
            check(ReadDisabledByte(nonButton) == 4 && dialogueChecks == 0,
                "non-button events are untouched");
        }

        // Only reason 4 (UserEvents primary group mask) is eligible; text input (3), StopContextProcessing (5), etc. stay suppressed.
        for (const std::uint8_t other : { std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{5}, std::uint8_t{6}, std::uint8_t{7} }) {
            const auto [name, reason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", other);
            check(name == "suit/toggle" && reason == other && dialogueChecks == 0,
                "non-UserEvents disabled reasons and already-enabled events stay untouched");
        }

        // Non-opt-in, vanilla, unmapped, menu, and contextual actions stay suppressed without querying UI.
        for (const char* name : { "suit/normal", "Forward", "Unmapped", "", "suit/menu", "suit/ctx" }) {
            const auto [outName, reason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, name, 4);
            check(outName == name && reason == 4 && dialogueChecks == 0,
                "ordinary, vanilla, menu and contextual actions are not re-enabled");
        }

        // No input manager to identify the lock.
        check(client.AllowHotkeysForInputLayer(0, &token) == Status::NotReady && !token,
            "missing input manager cannot grant permission");
        dialogueOpen = false;
        {
            const auto [name, reason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4);
            check(name == "suit/toggle" && reason == 4 && dialogueChecks == 1,
                "outside dialogue, unknown Movement suppression remains in force");
        }

        LayerManager layers{};
        layerManager = &layers;
        constexpr auto enabled = ~std::uint64_t{};
        constexpr auto locked = enabled & ~static_cast<std::uint64_t>(RE::USER_EVENT_FLAG::Movement);
        std::uint64_t flags[]{ locked, enabled };
        layers.m_layerEventFlags = flags;
        layers.m_layerCount = layers.m_layerPoolCount = 2;
        const auto sceneKey = [&](const char* event = "suit/normal", std::uint8_t reason = 4) {
            return dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, event, reason).second;
        };
        check(sceneKey() == 4 && client.AllowHotkeysForInputLayer(0, nullptr) == Status::InvalidArgument &&
            client.AllowHotkeysForInputLayer(2, &token) == Status::InvalidArgument &&
            client.AllowHotkeysForInputLayer(1, &token) == Status::InvalidArgument && !token,
            "a layer must exist, block movement and supply a token destination");
        check(client.AllowHotkeysForInputLayer(0, &token) == Status::Ok && token &&
            sceneKey() == 0 && dispatch(RE::InputEvent::DeviceType::kGamepad, 0x1000, "suit/normal", 4).second == 0 &&
            flags[0] == locked && !layerHeld, "opt-in passes keyboard and controller callbacks without unlocking movement");
        API::HotkeyLayer second{};
        check(client.AllowHotkeysForInputLayer(0, &second) == Status::AlreadyRegistered && !second,
            "a duplicate cannot replace the owner's token");
        check(sceneKey("Forward") == 4 && sceneKey("Jump") == 4 && sceneKey("suit/menu") == 4 &&
            sceneKey("suit/ctx") == 4 && sceneKey("suit/normal", 3) == 3 && sceneKey("suit/normal", 5) == 5,
            "vanilla, menu, inactive context, text and stopped context events stay blocked");
        check(dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/normal", 4, 1, 0.2F).second == 4,
            "a held key does not start a scene callback");
        flags[1] &= ~static_cast<std::uint64_t>(RE::USER_EVENT_FLAG::Walking);
        check(sceneKey() == 4, "even a partial Movement restriction from another layer wins");
        check(client.AllowHotkeysForInputLayer(1, &second) == Status::Ok && sceneKey() == 0 &&
            client.ReleaseHotkeyLayer(second) == Status::Ok && sceneKey() == 4,
            "all active blockers must independently opt in");
        flags[0] = enabled;
        check(sceneKey() == 4, "an inactive scene layer cannot excuse another lock");
        flags[1] = enabled;
        check(sceneKey() == 4, "no active lock is not a scene lock");
        flags[0] = locked;
        layerBusy = true;
        check(sceneKey() == 4 && !layerHeld, "layer contention fails closed");
        layerBusy = false;
        layers.m_layerPoolCount = 1;
        check(sceneKey() == 4 && !layerHeld, "inconsistent layer counts cannot authorize a press");
        layers.m_layerPoolCount = 2;
        gameplayAllowed = false;
        check(sceneKey() == 4, "paused gameplay suppresses scene callbacks");
        dialogueOpen = true;
        check(sceneKey("suit/toggle") == 4, "pausing over dialogue also blocks opt-in actions");
        gameplayAllowed = true;
        check(sceneKey() == 4 && sceneKey("suit/toggle") == 0, "dialogue still requires opt-in during a scene");
        dialogueOpen = false;
        const auto sceneBlock = input.AcquireBlock();
        check(sceneKey() == 4 && input.ReleaseBlock(sceneBlock) && sceneKey() == 0, "hotkey blocks still apply during scenes");
        const auto [translated, disabled] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/normal", 4);
        check(!disabled && input.ProcessButton(0x48, actions.at(translated), 1, 0, 0, 0) && calls == 1,
            "the translated press reaches the registered mod callback once");
        check(client.ReleaseHotkeyLayer(token) == Status::Ok && sceneKey() == 4 &&
            client.AllowHotkeysForInputLayer(0, &second) == Status::Ok && second != token &&
            client.ReleaseHotkeyLayer(token) == Status::UnknownHotkeyLayer && sceneKey() == 0,
            "reusing a layer ID cannot transfer or revoke a later permission");
        input.ResetLayers();
        check(sceneKey() == 4 && client.AllowHotkeysForInputLayer(0, &token) == Status::Ok &&
            client.ReleaseHotkeyLayer(second) == Status::UnknownHotkeyLayer && sceneKey() == 0,
            "world replacement expires permissions and stale releases cannot affect the new world");
        layerManager = nullptr;

        // Optional extension visibility gate.
        dialogueOpen = true;
        dialogueChecks = 0;
        optionalVisible = false;
        {
            const auto [hiddenName, hiddenReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/optional", 4);
            check(hiddenName == "suit/optional" && hiddenReason == 4 && dialogueChecks == 0,
                "hidden optional extension stays disabled without querying UI");
            optionalVisible = true;
            const auto [shownName, shownReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/optional", 4);
            check(shownName == "suit/optional" && shownReason == 0 && dialogueChecks == 1,
                "visible optional extension activates in dialogue");
        }

        // Hotkey block suppresses dialogue hotkeys.
        dialogueChecks = 0;
        {
            const auto block = input.AcquireBlock();
            const auto [blockedName, blockedReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4);
            check(blockedName == "suit/toggle" && blockedReason == 4 && dialogueChecks == 0,
                "active hotkey block prevents dialogue re-enabling");
            check(input.ReleaseBlock(block), "release hotkey block");
            const auto [restoredName, restoredReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4);
            check(restoredName == "suit/toggle" && restoredReason == 0 && dialogueChecks == 1,
                "releasing hotkey block restores dialogue activation");
        }

        // Coexistence with an active contextual hotkey: unmatched keys fall through to dialogue hotkeys,
        // while a claimed contextual key still takes precedence.
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() /
            ("osf-dialogue-hotkeys-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        struct Cleanup { fs::path root; ~Cleanup() { std::error_code ec; fs::remove_all(root, ec); } } cleanup{root};
        fs::create_directories(root / "schemas");
        std::ofstream(root / "schemas/suit.json") << R"({
            "groups": {},
            "hotkeys": {
                "advance": { "label": "Advance", "default": "Space", "context": "Scene playback" }
            }
        })";
        auto& settings = SettingsService::Get();
        settings.Load(root / "schemas", root / "values");
        check(settings.Start() && settings.LoadErrors().empty(), "contextual coexistence schema loads");
        auto& contexts = ContextHotkeys::Get();
        check(contexts.SetEnabled("suit", "advance", true) == SettingsError::None && contexts.HasInput(),
            "contextual hotkey enables");
        gameplayAllowed = true;
        dialogueOpen = true;
        {
            // Different key (H = 0x48) falls through ContextHotkeys to the dialogue hotkey.
            const auto [name, reason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x48, "suit/toggle", 4);
            check(name == "suit/toggle" && reason == 0,
                "an active contextual hotkey on another key does not block a dialogue hotkey");
            // Same key (Space = 0x20): active contextual hotkey takes precedence and renames the event.
            const auto [ctxName, ctxReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x20, "suit/toggle", 4);
            check(ctxName == "suit/advance" && ctxReason == 0,
                "an active contextual hotkey on the same key takes precedence over a dialogue hotkey");
        }
        contexts.ResetHeld();
        dialogueOpen = false;
        layerManager = &layers;
        const auto [sceneName, sceneReason] = dispatch(RE::InputEvent::DeviceType::kKeyboard, 0x20, "suit/normal", 4);
        check(sceneName == "suit/advance" && sceneReason == 0,
            "a contextual binding wins over the regular callback during a scene");
        check(client.ReleaseHotkeyLayer(token) == Status::Ok, "release succeeds after contextual input");
        layerManager = nullptr;
        contexts.ResetHeld();
        contexts.ResetWorld();

        std::cout << checks << '/' << checks << " dialogue hotkey translation checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
