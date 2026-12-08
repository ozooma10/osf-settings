#include "GameplayOptionCommit.h"

#include "Core/Compatibility.h"
#include "RE/B/BGSGameplayOption.h"
#include "RE/S/SettingsDataModel.h"
#include "RE/U/UI.h"

#include <unordered_map>

namespace OSFSettings::GameplayOptionCommit
{
    namespace
    {
        bool ValidTypeAndValue(std::uint32_t type, std::uint32_t value)
        {
            return (type == 1 || type == 2 || type == 3) && (type != 3 || value <= 1);
        }

        RE::SettingsDataModel* ReadyModel()
        {
            const auto* ui = RE::UI::GetSingleton();
            auto* model = RE::SettingsDataModel::GetSingleton();
            if (!ui || !model) return nullptr;
            if (ui->IsMenuOpen("MainMenu") || ui->IsMenuOpen("LoadingMenu")) return nullptr;
            return model;
        }
    }

    bool Commit(std::uint32_t id, std::uint32_t type, std::uint32_t value)
    {
        if (!ValidTypeAndValue(type, value)) {
            REX::WARN("Gameplay option commit rejected: id={:08X} type={} index={} invalid option type or checkbox index", id, type, value);
            return false;
        }
        auto* model = ReadyModel();
        if (!model) {
            REX::WARN("Gameplay option commit rejected: id={:08X} UI or settings model unavailable, or main/loading menu is open", id);
            return false;
        }
        const auto* option = RE::TESForm::LookupByID<RE::BGSGameplayOption>(id);
        if (!option) {
            REX::WARN("Gameplay option commit rejected: id={:08X} is not a loaded gameplay option", id);
            return false;
        }
        if (option->GetIndex() == value) {
            REX::DEBUG("Gameplay option commit: id={:08X} index={} already selected", id, value);
            return true;
        }

        model->SetGameplayOptionIndex(id, value);
        model->SaveSettings();
        const bool applied = option->GetIndex() == value;
        REX::INFO("Gameplay option commit: id={:08X} index={} applied={}", id, value, applied);
        return applied;
    }

    BatchResult CommitBatch(std::span<const BatchEntry> entries)
    {
        BatchResult result;
        auto* model = ReadyModel();
        if (!model) return result;
        result.available = true;

        struct Pending
        {
            const RE::BGSGameplayOption* option{};
            std::uint32_t id{};
            std::uint32_t value{};
        };
        std::vector<Pending> pending;
        std::unordered_map<std::uint32_t, std::size_t> pendingPos;
        pending.reserve(entries.size());
        pendingPos.reserve(entries.size());

        for (const auto& entry : entries) {
            if (!ValidTypeAndValue(entry.type, entry.value)) {
                ++result.skipped;
                continue;
            }
            const auto* option = RE::TESForm::LookupByID<RE::BGSGameplayOption>(entry.id);
            if (!option) {
                ++result.skipped;
                continue;
            }
            if (option->GetIndex() == entry.value && !pendingPos.contains(entry.id)) {
                ++result.unchanged;
                continue;
            }
            model->SetGameplayOptionIndex(entry.id, entry.value);
            if (const auto it = pendingPos.find(entry.id); it != pendingPos.end()) {
                pending[it->second].value = entry.value;
            } else {
                pendingPos.emplace(entry.id, pending.size());
                pending.push_back({ option, entry.id, entry.value });
            }
        }

        if (!pending.empty()) {
            model->SaveSettings();
            for (const auto& item : pending) {
                if (item.option->GetIndex() == item.value) {
                    ++result.applied;
                    result.appliedIds.push_back(item.id);
                } else {
                    ++result.failed;
                    REX::WARN("Gameplay option batch commit did not apply: id={:08X} index={}", item.id, item.value);
                }
            }
            REX::INFO("Gameplay option batch commit: applied={} unchanged={} skipped={} failed={}",
                result.applied, result.unchanged, result.skipped, result.failed);
        }
        return result;
    }
}
