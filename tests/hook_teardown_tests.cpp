// Regression test for REL::THook / REL::FHookStore process-exit destruction order.
// Unlike native_binding_editor_tests.cpp (whose Fixture::~Fixture resets g_validateHook
// before main() returns), this test intentionally leaves ValidateHookSlot() live across
// main() exit so atexit runs ~optional<ValidateHook> -> FHookStore::Remove(). Under ASan,
// a namespace-scope std::optional<REL::THook> triggers a deterministic heap-use-after-free.
#include "SFSE/Impl/PCH.h"
#include "../src/Input/NativeBindingEditor.cpp"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#undef ERROR

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
    using ValidateFn = std::uint8_t (*)(RE::ControlMap*, const RE::BSFixedString*,
        std::uint8_t, const std::uint32_t*, OSFSettings::Slot, OSFSettings::Context);
    std::byte* g_evaluator{};
    unsigned g_nativeCalls{};

    std::uint8_t ValidateNative(RE::ControlMap*, const RE::BSFixedString*,
        std::uint8_t, const std::uint32_t*, OSFSettings::Slot, OSFSettings::Context)
    {
        ++g_nativeCalls;
        return 0;
    }
}

namespace REL
{
    IDDB::IDDB() = default;

    std::uint64_t IDDB::offset(std::uint64_t a_id) const
    {
        if (a_id == RE::ID::SettingsDataModel::EvaluateRemapCandidate.id()) {
            return reinterpret_cast<std::uintptr_t>(g_evaluator) -
                REX::FModule::GetExecutingModule().GetBaseAddress();
        }
        throw std::runtime_error("Unexpected REL::ID in hook_teardown_tests: " + std::to_string(a_id));
    }
}

int main()
{
    unsigned checks{};
    const auto check = [&](bool a_passed, const char* a_message) {
        if (!a_passed) throw std::runtime_error(a_message);
        ++checks;
    };

    try {
        auto& trampoline = REL::GetTrampoline();
        trampoline.create(4096);
        g_evaluator = static_cast<std::byte*>(trampoline.allocate(0x200));
        std::memset(g_evaluator, 0x90, 0x200);
        // Six-argument Windows x64 forwarding stub matching EvaluateRemapCandidate + 0x185.
        const unsigned char prologue[]{ 0x48, 0x83, 0xEC, 0x38,
            0x8A, 0x44, 0x24, 0x60, 0x88, 0x44, 0x24, 0x20,
            0x8A, 0x44, 0x24, 0x68, 0x88, 0x44, 0x24, 0x28 };
        std::memcpy(g_evaluator, prologue, sizeof(prologue));
        REL::WriteData(g_evaluator + 0x185, REL::ASM::CALL5{
            reinterpret_cast<std::uintptr_t>(g_evaluator + 0x185),
            reinterpret_cast<std::uintptr_t>(&ValidateNative) });
        std::memcpy(g_evaluator + 0x18A, "\x48\x83\xC4\x38\xC3", 5);
        ::FlushInstructionCache(::GetCurrentProcess(), g_evaluator, 0x200);

        check(OSFSettings::NativeBindingEditor::Install(), "NativeBindingEditor::Install() succeeds");
        check(OSFSettings::ValidateHookSlot().has_value(), "ValidateHookSlot() holds live hook");

        RE::ControlMap map{};
        const std::uint32_t keys[2]{ 0x20, 0 };
        const auto res = reinterpret_cast<ValidateFn>(g_evaluator)(
            &map, nullptr, 0, keys, static_cast<OSFSettings::Slot>(0), OSFSettings::Context::kMainGameplay);
        check(res == 0 && g_nativeCalls == 1, "installed hook intercepts and forwards cleanly");

        std::cout << checks << '/' << checks << " OSF Settings hook teardown checks passed (exiting with hook live)\n";
        // Intentionally do NOT call ValidateHookSlot().reset() — process exit exercises atexit order.
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAILED: " << e.what() << '\n';
        return 1;
    }
}
