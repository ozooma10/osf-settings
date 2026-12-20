#include "SettingsService.h"
#include "Localization.h"
#include "REX/LOG.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <unordered_map>
#include <utility>

namespace OSFSettings
{
    namespace
    {
        bool ValidKey(std::string_view key)
        {
            return !key.empty() && key.find('\0') == std::string_view::npos;
        }

        std::shared_ptr<const ModSchema> LocalizedSchema(const ModSchema& schema, const std::shared_ptr<const Localization::Catalog>& catalog)
        {
            auto copy = std::make_shared<ModSchema>(schema);
            if (catalog) catalog->Apply(*copy);
            return copy;
        }
    }

    SettingsService& SettingsService::Get()
    {
        static auto* service = new SettingsService;
        return *service;
    }

    void SettingsService::Load(const std::filesystem::path& schemas, const std::filesystem::path& values)
    {
        std::unique_lock registry(m_registryMutex);
        std::lock_guard lock(m_mutex);
        if (m_loaded) return;
        m_store.LoadAll(schemas, values);
        RebuildPublished();
        m_loaded = true;
        ++m_bindingRevision;
        ++m_schemaRevision;
    }

    bool SettingsService::Start()
    {
        std::lock_guard lock(m_mutex);
        if (!m_loaded) return false;
        m_ready.store(true, std::memory_order_release);
        return true;
    }

    bool SettingsService::IsReady() const noexcept { return m_ready.load(std::memory_order_acquire); }

    void SettingsService::EnsureCatalog(const std::shared_ptr<const Localization::Catalog>& catalog) const
    {
        if (m_publishedCatalog == catalog) return;
        auto next = std::make_shared<std::vector<ModSnapshot>>();
        next->reserve(m_store.Mods().size());
        for (std::size_t i = 0; i < m_store.Mods().size(); ++i) {
            next->push_back({ LocalizedSchema(m_store.Mods()[i].schema, catalog), (*m_published)[i].values });
        }
        m_published = std::move(next);
        m_publishedCatalog = catalog;
    }

    void SettingsService::RebuildPublished(std::string_view replacedMod)
    {
        const auto catalog = Localization::Get();
        const bool reuseCatalog = m_publishedCatalog == catalog && m_published && !m_published->empty();
        std::unordered_map<std::string_view, const ModSnapshot*> previous;
        if (reuseCatalog) {
            previous.reserve(m_published->size());
            for (const auto& entry : *m_published) previous.emplace(entry.schema->id, &entry);
        }
        auto next = std::make_shared<std::vector<ModSnapshot>>();
        next->reserve(m_store.Mods().size());
        for (const auto& stored : m_store.Mods()) {
            auto& record = m_store.m_records.at(stored.schema.id);
            const auto found = previous.find(stored.schema.id);
            const bool sameMod = found != previous.end() && stored.schema.id != replacedMod;
            // A provider replacement can retype a foreign operand without moving its consumer's page.
            if (stored.schema.hasExternalConditions && (!sameMod || found->second->schema->conditionWarnings != stored.schema.conditionWarnings)) {
                for (const auto& warning : stored.schema.conditionWarnings) REX::WARN("Settings {}: {}", stored.schema.id, warning);
            }
            if (sameMod && !stored.schema.hasExternalConditions && found->second->schema->page == stored.schema.page &&
                found->second->schema->hidden == stored.schema.hidden) {
                record.resolved = found->second->values;
                next->push_back(*found->second);
                continue;
            }
            auto values = sameMod ? found->second->values :
                std::make_shared<const SettingValues>(stored.values.size() == record.keys.Size() ? stored.values : stored.ResolvedValues());
            record.resolved = values;
            next->push_back({ LocalizedSchema(stored.schema, catalog), std::move(values) });
        }
        m_published = std::move(next);
        m_publishedCatalog = catalog;
    }

    SettingsService::SnapshotPtr SettingsService::Snapshot() const
    {
        std::lock_guard lock(m_mutex);
        EnsureCatalog(Localization::Get());
        return m_published;
    }

    std::string SettingsService::ModTitle(std::string_view id) const
    {
        std::lock_guard lock(m_mutex);
        EnsureCatalog(Localization::Get());
        const auto found = m_store.m_records.find(id);
        if (found == m_store.m_records.end()) return std::string(id);
        const auto& title = (*m_published)[found->second.position].schema->title;
        return title.empty() ? std::string(id) : title;
    }

    std::optional<std::vector<SettingsService::ValueUpdate>> SettingsService::ValueUpdates(std::uint64_t since) const
    {
        std::lock_guard lock(m_mutex);
        const auto count = Revision() - since;
        if (count > m_recentChanges.size()) return std::nullopt;
        std::vector<ValueUpdate> result;
        result.reserve(static_cast<std::size_t>(count));
        for (std::uint64_t i = 0; i < count; ++i) {
            const auto& [mod, key] = m_recentChanges[(since + i) % m_recentChanges.size()];
            if (key.empty()) return std::nullopt;
            if (std::ranges::any_of(result, [&](const auto& row) { return row.mod == mod && row.key == key; })) continue;
            auto value = m_store.GetValue(mod, key);
            if (!value) return std::nullopt;
            result.push_back({ mod, key, std::move(*value) });
        }
        return result;
    }

    std::optional<SettingsService::ModSnapshot> SettingsService::FindMod(std::string_view mod) const
    {
        std::lock_guard lock(m_mutex);
        EnsureCatalog(Localization::Get());
        const auto found = m_store.m_records.find(mod);
        if (found == m_store.m_records.end()) return std::nullopt;
        return (*m_published)[found->second.position];
    }

    void SettingsService::Localize(const std::filesystem::path& directory, std::string_view language)
    {
        // Serialize catalog loads with each other and structural writes through publication.
        // Catalog construction and schema localization run outside m_mutex so readers stay unblocked.
        std::unique_lock registry(m_registryMutex);
        auto catalog = std::make_shared<Localization::Catalog>(directory, language, m_store.Mods());
        std::vector<std::shared_ptr<const ModSchema>> schemas;
        schemas.reserve(m_store.Mods().size());
        for (const auto& mod : m_store.Mods()) {
            schemas.push_back(LocalizedSchema(mod.schema, catalog));
        }
        SnapshotPtr retired;
        {
            std::lock_guard lock(m_mutex);
            Localization::Publish(catalog);
            auto next = std::make_shared<std::vector<ModSnapshot>>();
            next->reserve(schemas.size());
            for (std::size_t i = 0; i < schemas.size(); ++i) {
                next->push_back({ std::move(schemas[i]), (*m_published)[i].values });
            }
            retired = std::exchange(m_published, std::move(next));
            m_publishedCatalog = std::move(catalog);
            ++m_schemaRevision;
            for (const auto& mod : m_store.Mods()) {
                Notify(mod.schema.id, std::nullopt);
            }
        }
    }

    std::vector<SettingsLoadError> SettingsService::LoadErrors() const
    {
        std::lock_guard lock(m_mutex);
        return m_store.LoadErrors();
    }

    std::expected<SettingValue, SettingsError> SettingsService::GetValue(std::string_view mod, std::string_view key) const
    {
        if (!IsValidModId(mod) || !ValidKey(key)) return std::unexpected(SettingsError::InvalidArgument);
        std::lock_guard lock(m_mutex);
        if (!IsReady()) return std::unexpected(SettingsError::NotReady);
        const auto resolved = m_store.Lookup(mod, key);
        if (!resolved) return std::unexpected(resolved.error());
        return resolved->Value();
    }

    SettingsError SettingsService::Edit(std::string_view mod, std::optional<std::string_view> key, std::optional<SettingValue> value)
    {
        if (!IsValidModId(mod) || (key && !ValidKey(*key))) return SettingsError::InvalidArgument;
        std::shared_lock registry(m_registryMutex);
        if (!IsReady()) return SettingsError::NotReady;
        const auto found = m_store.m_records.find(mod);
        if (found == m_store.m_records.end()) return SettingsError::UnknownMod;
        auto& record = found->second;
        std::lock_guard transaction(record.writer);
        // Other writers of this mod wait here. Readers can continue using the previous committed map.
        auto saved = m_store.SaveEdit(record, key, std::move(value));
        if (saved.values) {
            std::shared_ptr<const SettingValues> nextResolved;
            if (key) {
                const auto& modRecord = m_store.m_mods[record.position];
                const auto* setting = record.keys.Find(modRecord.schema, *key);
                auto updated = *record.resolved;
                const auto entry = saved.values->find(setting->key);
                updated.insert_or_assign(setting->key, entry != saved.values->end() ? entry->second : setting->DefaultValue());
                nextResolved = std::make_shared<const SettingValues>(std::move(updated));
            } else {
                nextResolved = std::make_shared<const SettingValues>(m_store.m_mods[record.position].schema.DefaultValues());
            }
            record.resolved = nextResolved;
            SnapshotPtr retired;
            {
                std::lock_guard lock(m_mutex);
                m_store.m_mods[record.position].values.swap(*saved.values);
                auto nextPublished = std::make_shared<std::vector<ModSnapshot>>(*m_published);
                (*nextPublished)[record.position].values = std::move(nextResolved);
                retired = std::exchange(m_published, std::move(nextPublished));
                if (saved.result.changed) {
                    if (saved.affectsBindings) ++m_bindingRevision;
                    Notify(mod, key);
                }
            }
        } else if (saved.result.code == SettingsError::SaveFailed) {
            REX::ERROR("Settings: {}", saved.result.error);
        }
        return saved.result.code;
    }

    SettingsError SettingsService::SetValue(std::string_view mod, std::string_view key, SettingValue value)
    {
        return Edit(mod, key, std::move(value));
    }

    SettingsError SettingsService::Reset(std::string_view mod, std::string_view key)
    {
        return Edit(mod, key, std::nullopt);
    }

    SettingsError SettingsService::ResetMod(std::string_view mod)
    {
        return Edit(mod, std::nullopt, std::nullopt);
    }

    SettingsService::ProfileApplyStats SettingsService::ApplyModSettings(const nlohmann::json& modsObject, std::string_view excludedMod)
    {
        ProfileApplyStats stats;
        if (!modsObject.is_object()) return stats;
        std::shared_lock registry(m_registryMutex);
        if (!IsReady()) return stats;

        for (const auto& [modId, valuesObj] : modsObject.items()) {
            if (!valuesObj.is_object()) continue;
            if (!excludedMod.empty() && modId == excludedMod) continue;
            const auto found = m_store.m_records.find(modId);
            if (found == m_store.m_records.end() || m_store.m_mods[found->second.position].schema.hidden) {
                stats.skipped += valuesObj.size();
                continue;
            }
            auto& record = found->second;
            std::lock_guard transaction(record.writer);
            auto saved = m_store.SaveBatch(record, valuesObj);
            stats.unchanged += saved.result.unchanged;
            stats.skipped += saved.result.skipped;
            if (saved.result.saveFailed) {
                ++stats.failedMods;
                REX::ERROR("Settings profile {}: {}", modId, saved.result.error);
                continue;
            }
            if (!saved.values) continue;

            stats.applied += saved.result.applied;
            auto updated = record.resolved ? *record.resolved : m_store.m_mods[record.position].ResolvedValues();
            for (const auto& key : saved.changedKeys) {
                if (const auto it = saved.values->find(key); it != saved.values->end()) {
                    updated.insert_or_assign(key, it->second);
                }
            }
            auto nextResolved = std::make_shared<const SettingValues>(std::move(updated));
            record.resolved = nextResolved;
            SnapshotPtr retired;
            {
                std::lock_guard lock(m_mutex);
                m_store.m_mods[record.position].values.swap(*saved.values);
                auto nextPublished = std::make_shared<std::vector<ModSnapshot>>(*m_published);
                (*nextPublished)[record.position].values = std::move(nextResolved);
                retired = std::exchange(m_published, std::move(nextPublished));
                if (saved.affectsBindings) ++m_bindingRevision;
                Notify(modId, std::nullopt);
            }
        }
        return stats;
    }

    SettingsError SettingsService::Subscribe(std::string_view mod, Changed callback, Subscription& out)
    {
        if (!IsValidModId(mod) || !callback) return SettingsError::InvalidArgument;
        auto listener = std::make_shared<Listener>();
        listener->mod = mod;
        listener->callback = std::move(callback);
        std::lock_guard lock(m_mutex);
        if (!m_nextSubscription) return SettingsError::InternalError;
        m_listeners.emplace(m_nextSubscription, listener);
        m_listenersByMod[listener->mod].insert(m_nextSubscription);
        m_dirtyListeners.insert(m_nextSubscription);
        out = m_nextSubscription++; // Publish the token before dispatch can begin.
        m_pending.store(true, std::memory_order_release);
        return SettingsError::None;
    }

    SettingsError SettingsService::RegisterProvider(ModSettings mod, SettingsStore::Save save, std::uint64_t& registration)
    {
        std::unique_lock registry(m_registryMutex);
        std::lock_guard lock(m_mutex);
        if (!IsReady()) return SettingsError::NotReady;
        const auto id = mod.schema.id;
        const auto result = m_store.RegisterProvider(std::move(mod), std::move(save), registration);
        if (result == SettingsError::None) {
            RebuildPublished(id);
            ++m_bindingRevision;
            ++m_schemaRevision;
            Notify(id, std::nullopt);
        }
        return result;
    }

    SettingsError SettingsService::UnregisterProvider(std::uint64_t registration)
    {
        std::unique_lock registry(m_registryMutex);
        std::lock_guard lock(m_mutex);
        if (const auto id = m_store.UnregisterProvider(registration)) {
            RebuildPublished();
            ++m_bindingRevision;
            ++m_schemaRevision;
            Notify(*id, std::nullopt);
            return SettingsError::None;
        }
        return SettingsError::InvalidArgument;
    }

    SettingsError SettingsService::Unsubscribe(Subscription subscription)
    {
        std::unique_lock lock(m_mutex);
        const auto found = m_listeners.find(subscription);
        if (found == m_listeners.end()) return SettingsError::UnknownSubscription;
        const auto listener = found->second;
        listener->active = false;
        const auto byMod = m_listenersByMod.find(listener->mod);
        byMod->second.erase(subscription);
        if (byMod->second.empty()) m_listenersByMod.erase(byMod);
        m_dirtyListeners.erase(subscription);
        m_pending.store(!m_dirtyListeners.empty(), std::memory_order_release);
        m_listeners.erase(found);
        if (listener->invokingThread != std::this_thread::get_id()) {
            m_callbackFinished.wait(lock, [&] { return listener->invokingThread == std::thread::id{}; });
        }
        lock.unlock(); // Release callback captures outside the service lock.
        return SettingsError::None;
    }

    void SettingsService::Notify(std::string_view mod, std::optional<std::string_view> key) noexcept
    {
        const auto revision = m_revision.load(std::memory_order_relaxed);
        auto& change = m_recentChanges[revision % m_recentChanges.size()];
        change.first = mod;
        change.second = key.value_or("");
        m_revision.store(revision + 1, std::memory_order_release);
        const auto byMod = m_listenersByMod.find(mod);
        if (byMod == m_listenersByMod.end()) return;
        for (const auto token : byMod->second) {
            auto& listener = m_listeners.at(token);
            if (!key) {
                listener->fullRefresh = true;
                listener->keys.clear();
            } else if (!listener->fullRefresh) {
                listener->keys.emplace(*key);
            }
            m_dirtyListeners.insert(token);
        }
        m_pending.store(true, std::memory_order_release);
    }

    bool SettingsService::HasPendingChanges() const noexcept
    {
        return m_ready.load(std::memory_order_acquire) && m_pending.load(std::memory_order_acquire);
    }

    void SettingsService::Invoke(const std::shared_ptr<Listener>& listener, const std::string* key)
    {
        {
            std::lock_guard lock(m_mutex);
            if (!listener->active) return;
            listener->invokingThread = std::this_thread::get_id();
        }
        listener->callback({ listener->mod, key });
        {
            std::lock_guard lock(m_mutex);
            listener->invokingThread = {};
        }
        m_callbackFinished.notify_all();
    }

    void SettingsService::DispatchChanges() noexcept
    {
        if (m_dispatching.exchange(true, std::memory_order_acq_rel)) {
            return;
        }
        struct Finish
        {
            std::atomic_bool& dispatching;
            ~Finish() { dispatching.store(false, std::memory_order_release); }
        } finish{ m_dispatching };

        struct Batch
        {
            std::shared_ptr<Listener> listener;
            bool fullRefresh{};
            std::set<std::string, std::less<>> keys;
        };
        std::vector<Batch> batches;
        {
            std::lock_guard lock(m_mutex);
            if (!IsReady()) return;
            batches.reserve(m_dirtyListeners.size());
            for (const auto token : m_dirtyListeners) {
                auto& batch = batches.emplace_back(Batch{ m_listeners.at(token) });
                batch.fullRefresh = std::exchange(batch.listener->fullRefresh, false);
                batch.keys.swap(batch.listener->keys);
            }
            m_dirtyListeners.clear();
            m_pending.store(false, std::memory_order_release);
        }
        for (const auto& batch : batches) {
            if (batch.fullRefresh) {
                Invoke(batch.listener, nullptr);
            } else {
                for (const auto& key : batch.keys) {
                    Invoke(batch.listener, &key);
                }
            }
        }
    }
}
