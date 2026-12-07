#include "LauncherService.h"
#include "Persistence/AtomicFile.h"
#include "Settings/SettingsSchema.h"
#include <utility>
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace OSFSettings
{
    namespace
    {
        bool ValidID(std::string_view id)
        {
            return !id.empty() && IsValidString(id, 256);
        }

        bool ValidMod(std::string_view mod)
        {
            return IsValidModId(mod) && mod.size() <= 128;
        }
    }
    LauncherService& LauncherService::Get() { static auto* service = new LauncherService; return *service; }

    void LauncherService::Initialize(std::span<const ModSchema* const> schemas)
    {
        for (const auto* schema : schemas) {
            for (const auto& menu : schema->menus) {
                if (Register({ schema->id, menu.id, schema->title, menu.title, menu.description, menu.menu, {} }) != LauncherError::None) {
                    REX::WARN("Launcher {}/{}: could not register schema menu", schema->id, menu.id);
                }
            }
        }
    }

    void LauncherService::Initialize(const std::vector<ModSettings>& mods)
    {
        std::vector<const ModSchema*> schemas;
        schemas.reserve(mods.size());
        for (const auto& mod : mods) schemas.push_back(&mod.schema);
        Initialize(schemas);
    }

    LauncherError LauncherService::Register(LaunchDestination destination)
    {
        if (!ValidMod(destination.mod) || !ValidID(destination.id) || destination.title.empty() || !IsValidString(destination.title, 256) || !IsValidString(destination.modTitle, 256) ||
            !IsValidString(destination.description, 4096) || !IsValidString(destination.reason, 4096) ||
            (int(!destination.menu.empty()) + int(bool(destination.open)) != 1) ||
            !IsValidString(destination.menu, 256) || destination.menu == "OSFSettingsMenu") {
                return LauncherError::InvalidArgument;
        }
        if (destination.modTitle.empty()) {
            destination.modTitle = destination.mod;
        }
        std::lock_guard lock(m_mutex);
        for (const auto& entry : m_destinations) {
            if (entry.mod == destination.mod && entry.id == destination.id) return LauncherError::AlreadyRegistered;
        }
        m_destinations.push_back(std::move(destination));
        m_revision++;
        return LauncherError::None;
    }
    LauncherError LauncherService::SetAvailable(std::string_view mod, std::string_view id, bool available, std::string reason)
    {
        if (!IsValidString(reason, 4096)) return LauncherError::InvalidArgument;
        std::lock_guard lock(m_mutex);
        for (auto& entry : m_destinations) {
            if (entry.mod != mod || entry.id != id) continue;
            if (entry.available == available && entry.reason == reason) return LauncherError::None;
            entry.available = available;
            entry.reason = std::move(reason);
            ++m_revision;
            return LauncherError::None;
        }
        return LauncherError::UnknownLauncher;
    }
    std::uint64_t LauncherService::BeginOpen(std::string_view mod, std::string_view id)
    {
        std::lock_guard lock(m_mutex);
        const auto entry = std::ranges::find_if(m_destinations, [&](const auto& value) { return value.mod == mod && value.id == id; });
        if (entry == m_destinations.end() || !entry->available || !entry->open || m_request) return 0;
        m_request = Request{ ++m_nextRequestId };
        return m_request->requestId;
    }
    LauncherError LauncherService::Complete(std::uint64_t requestId, LaunchCallback afterClose, std::string reason)
    {
        if (!requestId || !IsValidString(reason, 4096)) return LauncherError::InvalidArgument;
        std::lock_guard lock(m_mutex);
        if (!m_request || m_request->requestId != requestId || m_request->completed) return LauncherError::UnknownRequest;
        m_request->completed = true;
        m_request->result = LaunchResult{ std::move(afterClose), std::move(reason) };
        return LauncherError::None;
    }
    std::optional<LaunchResult> LauncherService::TakeResult(std::uint64_t requestId)
    {
        std::lock_guard lock(m_mutex);
        if (!m_request || m_request->requestId != requestId) return std::nullopt;
        return std::exchange(m_request->result, std::nullopt);
    }
    void LauncherService::EndOpen(std::uint64_t requestId)
    {
        std::lock_guard lock(m_mutex);
        if (m_request && m_request->requestId == requestId) m_request.reset();
    }
    void LauncherService::LoadHistory(const std::filesystem::path& directory)
    {
        std::lock_guard lock(m_mutex);
        m_dataPath = directory / "internal.json";
        m_historyDirty = false;
        m_lastPage = {};
        m_recent.clear();
        m_revision++;
        const auto warn = [&](std::string_view problem) { REX::WARN("Launcher history {}: {}", m_dataPath.string(), problem); };
        std::ifstream input(m_dataPath);
        if (!input) {
            std::error_code error;
            if (std::filesystem::exists(m_dataPath, error)) warn("cannot open internal data file");
            return;
        }
        const auto document = nlohmann::json::parse(input, nullptr, false);
        if (document.is_discarded()) return warn("invalid JSON");
        const auto last = document.find("lastPage");
        if (last != document.end() && last->is_object()) {
            const auto page = last->find("page"), section = last->find("section");
            if (page != last->end() && page->is_string() && section != last->end() && section->is_string()) {
                m_lastPage = { page->get<std::string>(), section->get<std::string>() };
            }
        }
        const auto history = document.find("recentLaunchers");
        if (history == document.end() || !history->is_array() || history->size() > 256) return warn("invalid history format");
        std::vector<std::pair<std::string, std::string>> recent;
        for (const auto& item : *history) {
            const auto mod = item.find("mod");
            const auto id = item.find("id");
            if (mod == item.end() || id == item.end() || !mod->is_string() || !id->is_string()) return warn("invalid destination identity");
            auto identity = std::pair{ mod->get<std::string>(), id->get<std::string>() };
            if (!ValidMod(identity.first) || !ValidID(identity.second)) return warn("invalid destination identity");
            if (std::ranges::find(recent, identity) == recent.end()) {
                recent.push_back(std::move(identity));
            }
        }
        m_recent = std::move(recent);
    }

    void LauncherService::SaveHistory()
    {
        if (m_dataPath.empty() || !m_historyDirty) return;
        auto recent = nlohmann::json::array();
        for (const auto& [mod, id] : m_recent) {
            recent.push_back({{"mod", mod}, {"id", id}});
        }
        nlohmann::json document = {{"recentLaunchers", recent}};
        if (m_lastPage != MenuPage{}) document["lastPage"] = {{"page", m_lastPage.page}, {"section", m_lastPage.section}};
        std::string error;
        if (!Persistence::WriteAtomic(m_dataPath, document.dump(2) + '\n', error)) {
            REX::WARN("Launcher history {}: {}", m_dataPath.string(), error);
            return;
        }
        m_historyDirty = false;
    }

    MenuPage LauncherService::LastPage() const
    {
        std::lock_guard lock(m_mutex);
        return m_lastPage;
    }

    void LauncherService::RecordPage(MenuPage page)
    {
        std::lock_guard lock(m_mutex);
        if (m_lastPage != page) {
            m_lastPage = std::move(page);
            m_historyDirty = true;
        }
        SaveHistory();
    }

    bool LauncherService::RecordOpened(std::string_view mod, std::string_view id)
    {
        std::lock_guard lock(m_mutex);
        const auto entry = std::ranges::find_if(m_destinations, [&](const auto& value) { return value.mod == mod && value.id == id; });
        if (entry == m_destinations.end() || !entry->available) return false;
        const auto identity = std::pair{ std::string(mod), std::string(id) };
        if (!m_recent.empty() && m_recent.front() == identity) {
            SaveHistory(); // Retry a failed write even when recency did not change.
            return true;
        }
        std::erase(m_recent, identity);
        m_recent.insert(m_recent.begin(), identity);
        if (m_recent.size() > 256) {
            m_recent.resize(256);
        }
        m_revision++;
        m_historyDirty = true;
        SaveHistory();
        return true;
    }

    std::vector<LaunchDestination> LauncherService::Snapshot() const
    {
        std::lock_guard lock(m_mutex);
        auto result = m_destinations;
        for (auto& entry : result) {
            const auto found = std::ranges::find(m_recent, std::pair{ entry.mod, entry.id });
            entry.recentOrder = found == m_recent.end() ? 0 : static_cast<std::uint32_t>(m_recent.end() - found);
        }
        return result;
    }
    std::optional<LaunchDestination> LauncherService::Find(std::string_view mod, std::string_view id) const
    {
        std::lock_guard lock(m_mutex);
        for (const auto& entry : m_destinations) {
            if (entry.mod == mod && entry.id == id) return entry;
        }
        return std::nullopt;
    }
}
