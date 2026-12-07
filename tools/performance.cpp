#include "API/SettingsApi.h"
#include "Diagnostics/DiagnosticsService.h"
#include "../sdk/OSFSettingsRegistry.h"
#include "Settings/SettingsSchema.h"
#include "Settings/SettingsService.h"
#include "Settings/Localization.h"
#include "Settings/SettingsJson.h"
#include "OfflineKeyboard.h"
#include "Persistence/AtomicFile.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <nlohmann/json.hpp>

// Count C++ allocations on the measured host thread in a separate, untimed pass.
// This does not measure the engine allocator, other threads, or live heap size.
namespace { thread_local bool counting{}; thread_local std::size_t allocations{}, bytes{}; }
void* operator new(std::size_t size) {
    if (auto* p = std::malloc(size ? size : 1)) {
        if (counting) { ++allocations; bytes += size; }
        return p;
    }
    throw std::bad_alloc();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
    using namespace OSFSettings;
    using Json = nlohmann::json;
    using Clock = std::chrono::steady_clock;
    std::size_t observed{};
    template<class F> Json Measure(F fn, int samples = 41, int batch = 1) {
        std::vector<double> times;
        times.reserve(samples);
        const auto first = Clock::now(); fn();
        const double firstUs = std::chrono::duration<double, std::micro>(Clock::now() - first).count();
        for (int i = 0; i < 5; ++i) fn();
        for (int i = 0; i < samples; ++i) {
            const auto start = Clock::now();
            for (int j = 0; j < batch; ++j) fn();
            times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count() / batch);
        }
        allocations = bytes = 0; counting = true; fn(); counting = false;
        const auto allocationCount = allocations, allocatedBytes = bytes;
        auto sorted = times; std::ranges::sort(sorted);
        return {{"samples_us", times}, {"first_us", firstUs}, {"batch", batch},
            {"p50_us", sorted[sorted.size()/2]}, {"p95_us", sorted[(sorted.size()-1)*95/100]},
            {"max_us", sorted.back()}, {"mean_us", std::accumulate(times.begin(), times.end(), 0.0)/times.size()},
            {"allocations", allocationCount}, {"allocated_bytes", allocatedBytes}};
    }
    void ObserveRegistry(const API::RegistryView& view, void*) noexcept {
        for (std::uint32_t m = 0; m < view.modCount; ++m)
            for (std::uint32_t g = 0; g < view.mods[m].groupCount; ++g)
                observed += view.mods[m].groups[g].settingCount;
    }
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 3 && argc != 4) throw std::runtime_error("usage: osfsettings-performance FIXTURE_DIRECTORY OUTPUT_JSON [KEYBOARD_TABLE]");
        const std::filesystem::path root = argv[1];
        const std::filesystem::path output = argv[2];
        if (output.has_parent_path() && !std::filesystem::is_directory(output.parent_path()))
            throw std::runtime_error("Report directory does not exist: " + output.parent_path().string());
        const auto table = argc == 4 ? std::filesystem::path(argv[3]) : root / "keyboard-table.utf16";
        if (argc == 4 || std::filesystem::exists(table)) LoadOfflineKeyboardTable(table);
        Json result{{"protocol", "host single-thread; 5 warmups; 41 samples; destruction included; allocations separate; OS cache uncontrolled"}};
        SettingsService service;
        result["load"] = Measure([&] { SettingsStore store; store.LoadAll(root / "schemas", root / "values"); observed += store.Mods().size(); }, 11);
        service.Load(root / "schemas", root / "values");
        if (!service.Start()) throw std::runtime_error("service failed to start");
        if (const auto errors = service.LoadErrors(); !errors.empty())
            throw std::runtime_error(errors.front().file.string() + ": " + errors.front().message);
        const auto source = service.Snapshot();
        std::vector<std::pair<std::string,std::string>> keys;
        for (const auto& mod : *source) for (const auto& [key, value] : *mod.values) keys.emplace_back(mod.schema->id, key);
        result["mods"] = source->size(); result["settings"] = keys.size();
        result["localize"] = Measure([&] { service.Localize(root / "translations", "ja"); }, 11);
        result["snapshot"] = Measure([&] { auto copy = service.Snapshot(); observed += copy->size(); });
        // Native input data used by getIssues() followed by getRows(), before GFx serialization.
        const auto collectIssues = [&] {
            const auto issues = DiagnosticsService::Get().Snapshot();
            for (const auto& issue : issues) observed += service.ModTitle(issue.modId).size();
        };
        result["menu_refresh_sources"] = Measure([&] {
            collectIssues();
            auto rows = service.Snapshot();
            observed += rows->size();
        });
        result["empty_issues"] = Measure(collectIssues, 41, 100);
        std::vector<const ModSchema*> schemas;
        schemas.reserve(source->size());
        for (const auto& mod : *source) schemas.push_back(mod.schema.get());
        std::size_t pages{}, headings{}, contributions{}, controls{};
        auto& framing = result["page_groups"];
        framing = Measure([&] {
            const auto groups = BuildPageGroups(schemas);
            headings = groups.size();
            pages = contributions = controls = 0;
            const ModSchema* page = nullptr;
            for (const auto& heading : groups) {
                if (heading.page != page) {
                    ++pages;
                    page = heading.page;
                }
                contributions += heading.contributions.size();
                for (const auto& part : heading.contributions) controls += part.group->controls.size();
            }
            observed += pages + headings + contributions + controls;
        });
        framing["pages"] = pages;
        framing["headings"] = headings;
        framing["contributions"] = contributions;
        framing["controls"] = controls;
        if (!source->empty()) {
            result["find_mod"] = Measure([&] { auto copy = service.FindMod(source->back().schema->id); observed += copy->values->size(); });
            result["overlay"] = Measure([&] { auto copy = *source->back().schema; Localization::Get()->Apply(copy); observed += copy.groups.size(); });
        }
        result["read_all"] = Measure([&] { for (const auto& [mod, key] : keys) { if (!service.GetValue(mod, key)) throw std::runtime_error("missing value"); ++observed; } });
        API::SettingsApi api(service);
        result["registry"] = Measure([&] { if (api.ReadRegistry(nullptr, ObserveRegistry, nullptr) != API::Status::Ok) throw std::runtime_error("registry read failed"); });
        result["idle_pending"] = Measure([&] { observed += service.HasPendingChanges(); }, 41, 10000);
        // Full-value providers and repeated replacement use the production ownership/token path.
        SettingsService providers; providers.Load(root / "empty", root / "unused"); providers.Start();
        std::vector<std::uint64_t> tokens(source->size());
        std::vector<ModSettings> providerInputs;
        providerInputs.reserve(source->size());
        for (const auto& mod : *source) providerInputs.push_back(ModSettings{ *mod.schema, *mod.values });
        for (std::size_t i = 0; i < providerInputs.size(); ++i)
            if (providers.RegisterProvider(providerInputs[i], [](const SettingValues&) { return true; }, tokens[i]) != SettingsError::None)
                throw std::runtime_error("provider registration failed");
        result["provider_snapshot"] = Measure([&] { auto copy = providers.Snapshot(); observed += copy->size(); });
        // Simulate an ordinary visible edit without modifying any input fixture on disk.
        for (const auto& mod : providerInputs) {
            const auto boolean = std::ranges::find_if(mod.values, [](const auto& entry) { return std::holds_alternative<bool>(entry.second); });
            if (boolean == mod.values.end()) continue;
            const auto since = providers.Revision();
            if (providers.SetValue(mod.schema.id, boolean->first, !std::get<bool>(boolean->second)) != SettingsError::None)
                throw std::runtime_error("provider edit failed");
            result["menu_single_value_update"] = Measure([&] {
                const auto updates = providers.ValueUpdates(since);
                if (!updates || updates->size() != 1) throw std::runtime_error("expected one changed setting");
                observed += updates->size();
            }, 41, 100);
            break;
        }
        if (!providerInputs.empty()) result["provider_replace"] = Measure([&] {
            if (providers.RegisterProvider(providerInputs.back(), [](const SettingValues&) { return true; }, tokens.back()) != SettingsError::None)
                throw std::runtime_error("provider replacement failed");
        });
        for (auto token : tokens) if (providers.UnregisterProvider(token) != SettingsError::None) throw std::runtime_error("provider cleanup failed");
        result["observed"] = observed;
        std::string error;
        if (!Persistence::WriteAtomic(output, result.dump(2) + '\n', error))
            throw std::runtime_error(error);
        std::cout << result.at("mods") << " mods, " << result.at("settings") << " settings; snapshot p50 " << result["snapshot"]["p50_us"] << " us\n";
    } catch (const std::exception& error) { counting = false; std::cerr << error.what() << '\n'; return 1; }
}
