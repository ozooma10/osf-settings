// Real CommonLibSF ABI contract test for OSFSettingsMenu::Register() and OSFSettingsMenu::Create().
// Verifies UI::RegisterMenu's 5th stack arg slot ([rsp+0x28]) and simulates Starfield 1.16.244
// UI::ProcessMessages (+2540D28..+2540D45) adopting the returned raw IMenu* without AddRef and
// immediately releasing the temporary Ptr<IMenu>.
#include "SFSE/Impl/PCH.h"
#include "Menu/OSFSettingsMenu.h"
#include "RE/B/BSInputEventUser.h"
#include "RE/S/ScaleformMemoryHeap.h"
#include "RE/U/UI.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
    std::map<std::string, RE::BSStringPool::Entry*> g_strings;
    std::uint32_t g_ctorCalls{};
    std::uint32_t g_dtorCalls{};
    std::uint32_t g_heapAllocs{};
    std::uint32_t g_heapFrees{};
    std::uint32_t g_registerCalls{};
    std::string g_registeredName;
    bool g_registeredFlag{};
    RE::UI::UIMenuEntry::Create_t* g_registeredCreator{};
    std::uint64_t g_registeredArg5 = 0xDEADBEEF;

    alignas(RE::UI) std::byte g_uiStorage[sizeof(RE::UI)]{};
    RE::UI* g_uiPtr = reinterpret_cast<RE::UI*>(g_uiStorage);

    using MenuMapEntry = RE::BSTScatterTableEntry<RE::BSFixedString, RE::UI::UIMenuEntry>;
    alignas(MenuMapEntry) std::array<std::byte, sizeof(MenuMapEntry) * 8> g_menuMapStorage{};

    void ResetMenuMap()
    {
        auto* entries = reinterpret_cast<MenuMapEntry*>(g_menuMapStorage.data());
        for (std::size_t i = 0; i < 8; ++i) {
            std::memset(&entries[i], 0, sizeof(MenuMapEntry));
            entries[i].nextIndex = -1;
        }
        auto& map = g_uiPtr->menuMap;
        struct RawScatterTable
        {
            MenuMapEntry* table;
            std::uint64_t size;
            std::uint64_t free;
            std::uint64_t lastFree;
        };
        auto* raw = reinterpret_cast<RawScatterTable*>(
            reinterpret_cast<std::byte*>(&map) + sizeof(map) - sizeof(RawScatterTable));
        raw->table = entries;
        raw->size = 8;
        raw->free = 8;
        raw->lastFree = 0;
    }

    void* HeapAllocStub(void*, std::uint64_t a_size, void*)
    {
        ++g_heapAllocs;
        return ::operator new(static_cast<std::size_t>(a_size));
    }

    void HeapFreeStub(void*, void* a_ptr)
    {
        if (a_ptr) {
            ++g_heapFrees;
            ::operator delete(a_ptr);
        }
    }

    struct FakeMemoryHeap
    {
        void* const* vtable;
    };

    void* const g_heapVtable[16]{
        nullptr, nullptr, nullptr, nullptr, nullptr,
        nullptr, nullptr, nullptr, nullptr, nullptr,
        reinterpret_cast<void*>(&HeapAllocStub),
        nullptr,
        reinterpret_cast<void*>(&HeapFreeStub),
        nullptr, nullptr, nullptr
    };
    FakeMemoryHeap g_fakeHeap{ g_heapVtable };
    RE::Scaleform::MemoryHeapPT* g_heapPtr = reinterpret_cast<RE::Scaleform::MemoryHeapPT*>(&g_fakeHeap);

    void GetStringStub(RE::BSStringPool::Entry*& a_result, const char* a_text, bool)
    {
        if (!a_text) {
            a_result = nullptr;
            return;
        }
        auto& entry = g_strings[a_text];
        if (!entry) {
            const auto len = std::strlen(a_text);
            auto* mem = new std::byte[sizeof(RE::BSStringPool::Entry) + len + 1]{};
            entry = new (mem) RE::BSStringPool::Entry{};
            entry->_length = static_cast<std::uint32_t>(len);
            std::memcpy(entry + 1, a_text, len + 1);
        }
        ++entry->_refCount;
        a_result = entry;
    }

    void ReleaseStringStub(RE::BSStringPool::Entry*& a_entry)
    {
        if (a_entry && --a_entry->_refCount == 0) {
            g_strings.erase(a_entry->data<char>());
            delete[] reinterpret_cast<std::byte*>(a_entry);
        }
        a_entry = nullptr;
    }

    RE::IMenu* IMenuCtorStub(RE::IMenu* a_self)
    {
        ++g_ctorCalls;
        return a_self;
    }

    void IMenuDtorStub(RE::IMenu* a_self)
    {
        ++g_dtorCalls;
        a_self->menuName = RE::BSFixedString{};
    }

    void RegisterMenuStub(
        RE::UI* a_ui,
        const char* a_name,
        bool a_flag,
        RE::UI::UIMenuEntry::Create_t* a_create,
        std::uint64_t a_slot5)
    {
        ++g_registerCalls;
        g_registeredName = a_name ? a_name : "";
        g_registeredFlag = a_flag;
        g_registeredCreator = a_create;
        g_registeredArg5 = a_slot5;
        // Starfield 1.16.244 UI::RegisterMenu spills into [entry_rsp + 0x28].
        volatile std::uint64_t* slot5Ptr = &a_slot5;
        *slot5Ptr = 0xCAFEBABE12345678ULL;

        if (a_ui && a_name) {
            RE::BSFixedString key(a_name);
            const auto idx = RE::UI::UIMenuNameHash{}(key) & 7u;
            auto* entries = reinterpret_cast<MenuMapEntry*>(g_menuMapStorage.data());
            new (&entries[idx].value) decltype(entries[idx].value)(
                key, RE::UI::UIMenuEntry{ {}, a_create, nullptr, 1, 0 });
            entries[idx].nextIndex = 8;
        }
    }

    std::int32_t ReadRefCount(const RE::IMenu* a_menu) noexcept
    {
        return *reinterpret_cast<const volatile std::int32_t*>(
            reinterpret_cast<const std::byte*>(a_menu) + 0x08);
    }
}

namespace REL
{
    IDDB::IDDB() = default;

    std::uint64_t IDDB::offset(std::uint64_t a_id) const
    {
        std::uintptr_t address{};
        if (a_id == RE::ID::IMenu::ctor.id()) {
            address = reinterpret_cast<std::uintptr_t>(&IMenuCtorStub);
        } else if (a_id == RE::ID::IMenu::dtor.id()) {
            address = reinterpret_cast<std::uintptr_t>(&IMenuDtorStub);
        } else if (a_id == RE::ID::UI::Singleton.id()) {
            address = reinterpret_cast<std::uintptr_t>(&g_uiPtr);
        } else if (a_id == RE::ID::UI::RegisterMenu.id()) {
            address = reinterpret_cast<std::uintptr_t>(&RegisterMenuStub);
        } else if (a_id == RE::ID::Scaleform::MemoryHeapPT::Singleton.id()) {
            address = reinterpret_cast<std::uintptr_t>(&g_heapPtr);
        } else if (a_id == RE::ID::BSStringPool::GetEntry.id()) {
            address = reinterpret_cast<std::uintptr_t>(&GetStringStub);
        } else if (a_id == RE::ID::BSStringPool::Entry::Release.id()) {
            address = reinterpret_cast<std::uintptr_t>(&ReleaseStringStub);
        } else {
            throw std::runtime_error("Unexpected REL::ID in menu_factory_abi_tests: " + std::to_string(a_id));
        }
        return address - REX::FModule::GetExecutingModule().GetBaseAddress();
    }
}

namespace OSFSettings::SettingsDispatcher
{
    bool Install() { return false; }
}

int main()
{
    unsigned checks{};
    const auto check = [&](bool a_passed, const char* a_message) {
        if (!a_passed) throw std::runtime_error(a_message);
        ++checks;
    };

    try {
        ResetMenuMap();

        using OSFSettings::PlayerPreview;
        using namespace OSFSettings::Preview;
        using OSFSettings::OSFSettings_RegisterPlayerPreview;
        const auto frame = +[](void*, const Input*, View*, Panel*) noexcept { return true; };
        const char* keys[] = { "first", "second" };
        const Provider panel{ frame, 5, "Adjust", "Preview" };
        PlayerPreview::EnableForRuntime(REL::Version(1, 16, 242, 0));
        check(!OSFSettings_RegisterPlayerPreview("mod", keys, 2, &panel), "unsupported runtime rejected");
        PlayerPreview::EnableForRuntime(REL::Version(1, 16, 244, 0));
        check(!OSFSettings_RegisterPlayerPreview("mod", keys, 2, nullptr), "null provider rejected");
        check(OSFSettings_RegisterPlayerPreview("mod", keys, 2, &panel), "editor registers");
        check(!OSFSettings_RegisterPlayerPreview("mod", keys, 2, &panel), "duplicate registration rejected");
        const auto* editor = PlayerPreview::Find("mod", "first");
        check(editor && editor == PlayerPreview::Find("mod", "second") && editor->keys.front() == "first",
            "related settings share one preview under the first key");
        const char* repeated[]{ "third", "third" };
        check(!OSFSettings_RegisterPlayerPreview("mod", repeated, 2, &panel) && !PlayerPreview::Find("mod", "third"),
            "duplicate keys leave no partial registration");
        check(!PlayerPreview::Find("other", "first"), "other mod isolated");
        const Provider maintenance{ frame, 5 };
        check(!OSFSettings_RegisterPlayerPreview("catalog", keys, 2, &maintenance), "standalone action needs one key");
        check(OSFSettings_RegisterPlayerPreview("catalog", keys, 1, &maintenance), "standalone action registers");
        unsigned frames{};
        for (unsigned i = 0; i < 11; ++i) check(!SkeletonReady(2, true, frames), "wait for a stable skeleton");
        check(SkeletonReady(2, true, frames), "reopened preview accepts a loaded skeleton in state two");
        check(!SkeletonReady(2, false, frames) && frames == 0, "missing hips resets readiness");
        OSFSettings::Preview::MenuApparel apparel{};
        check(!apparel.Request(5), "new menu actor waits for native outfit visibility");
        check(apparel.visible == 0 && apparel.requested == 0x05, "request suit and pack without faking visibility");
        apparel.visible = apparel.requested;
        check(apparel.Request(5), "ready after native outfit update");
        apparel.visible = apparel.requested = 0x07;
        check(!apparel.Request(5) && apparel.requested == 0x05, "keep the worn helmet off the preview head");

        using namespace std::chrono_literals;
        using Device = RE::InputEvent::DeviceType;
        using Type = RE::InputEvent::EventType;
        PanelInput controls;
        const PanelInput::Clock::time_point start{};
        Input drag{ .expanded = true };
        controls.Move(drag, false, start);
        RE::ThumbstickEvent stick{};
        stick.deviceType = Device::kGamepad;
        stick.eventType = Type::kThumbstick;
        stick.idCode = 0x0C;
        stick.x = 0.1F;
        check(controls.Observe(stick, true, start) && !controls.Gamepad(), "stick drift does not switch hints");
        stick.x = 0.6F;
        stick.y = -0.8F;
        stick.idCode = 0x0B;
        check(!controls.Observe(stick, true, start) && controls.Gamepad(), "left stick remains available for navigation");
        controls.Move(drag, true, start + 10ms);
        check(!drag.dx && !drag.dy, "left stick never drags the ring");
        stick.idCode = 0x0C;
        check(controls.Observe(stick, true, start + 10ms), "right stick belongs to the exposed marker");
        controls.Move(drag, true, start + 40ms);
        check(std::abs(drag.dx - 0.006F) < 0.00001F && std::abs(drag.dy + 0.008F) < 0.00001F,
            "diagonal stick motion produces a time-scaled drag in viewport units");
        drag.dx = drag.dy = 0;
        controls.Move(drag, true, start + 200ms);
        check(!drag.dx && !drag.dy, "a stale stick sample cannot keep moving the marker");
        check(!controls.Observe(stick, false, start + 200ms), "picker and inline views do not capture the stick");
        controls.Move(drag, true, start + 220ms);
        check(!drag.dx && !drag.dy, "leaving the picker cannot replay stick movement");
        RE::MouseMoveEvent mouse{};
        mouse.eventType = Type::kMouseMove;
        mouse.deviceType = Device::kMouse;
        controls.Observe(mouse, true, start);
        check(controls.Gamepad(), "stationary mouse does not switch hints");
        mouse.deltaX = 1;
        controls.Observe(mouse, true, start);
        check(!controls.Gamepad(), "moving the mouse restores mouse hints");
        RE::ButtonEvent button{};
        button.deviceType = Device::kGamepad;
        button.eventType = Type::kButton;
        button.value = 1.F;
        controls.Observe(button, true, start);
        check(controls.Gamepad(), "controller button chooses controller hints");
        button.deviceType = Device::kKeyboard;
        controls.Observe(button, true, start);
        check(!controls.Gamepad(), "keyboard button restores keyboard and mouse hints");

        // 1. OSFSettingsMenu::Register() calls 5-arg UI::RegisterMenu and registers OSFSettingsMenu::Create.
        check(OSFSettings::OSFSettingsMenu::Register(), "OSFSettingsMenu::Register() succeeds");
        check(g_registerCalls == 1, "UI::RegisterMenu invoked once");
        check(g_registeredName == OSFSettings::OSFSettingsMenu::MENU_NAME, "registered menu name matches");
        check(g_registeredFlag, "OSFSettingsMenu registered with async movie load flag");
        check(g_registeredCreator != nullptr, "registered creator pointer is non-null");
        check(g_registeredArg5 == 0, "5th stack argument slot reserved and passed as 0");

        // 2. Invoke the registered Create_t* factory just like Starfield's UI::ProcessMessages.
        RE::Scaleform::Ptr<RE::IMenu> tmp = g_registeredCreator();
        check(tmp != nullptr, "OSFSettingsMenu::Create() returns non-null Ptr<IMenu>");
        check(g_ctorCalls == 1 && g_dtorCalls == 0, "IMenu ctor ran once and dtor has not run");
        check(ReadRefCount(tmp.get()) == 2,
            "OSFSettingsMenu::Create() returns refCount == 2 (ctor 1 + Ptr AddRef 1) per Starfield 1.16.244 UI ABI");

        // 3. Simulate Starfield.exe+2540D28..+2540D45: adopt raw IMenu* without AddRef, then release tmp.
        RE::IMenu* adopted = tmp.get();
        tmp.reset();
        check(g_dtorCalls == 0 && g_heapAllocs == 1 && g_heapFrees == 0,
            "OSFSettingsMenu survives temporary Ptr release on UI adoption");
        check(ReadRefCount(adopted) == 1, "adopted OSFSettingsMenu holds exactly refCount == 1");
        check(std::string_view(adopted->GetName()) == OSFSettings::OSFSettingsMenu::MENU_NAME,
            "adopted OSFSettingsMenu remains valid after temporary Ptr release");

        // 4. Final Release() destroys OSFSettingsMenu cleanly with zero refcount leak.
        adopted->Release();
        check(g_dtorCalls == 1 && g_heapFrees == 1,
            "final Release() drops refCount 1 -> 0 and frees OSFSettingsMenu once");

        auto* entries = reinterpret_cast<MenuMapEntry*>(g_menuMapStorage.data());
        for (std::size_t i = 0; i < 8; ++i) {
            if (entries[i].nextIndex != -1) {
                std::destroy_at(&entries[i].value);
                entries[i].nextIndex = -1;
            }
        }

        std::cout << checks << '/' << checks << " OSFSettingsMenu ABI checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAILED: " << e.what() << '\n';
        return 1;
    }
}
