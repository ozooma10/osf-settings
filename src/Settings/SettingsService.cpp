#include "SettingsService.h"
#include "Localization.h"
#include "REX/LOG.h"

#include <algorithm>
#include <utility>

namespace OSFSettings
{
    namespace
    {
        bool ValidKey(std::string_view key)
        {
            return !key.empty() && key.find('\0') == std::string_view::npos;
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

    const ModSchema& SettingsService::Localized(const ModSchema& schema, const std::shared_ptr<const Localization::Catalog>& catalog) const
    {
        if (m_catalog != catalog) {
            m_localized.clear();
            m_catalog = catalog;
        }
        if (!catalog->HasOverlay(schema.id)) return schema;
        const auto [entry, added] = m_localized.try_emplace(schema.id, schema);
        if (added) catalog->Apply(entry->second);
        return entry->second;
    }

    std::vector<ModSettings> SettingsService::Snapshot() const
    {
        std::lock_guard lock(m_mutex);
        std::vector<ModSettings> mods;
        mods.reserve(m_store.Mods().size());
        const auto catalog = Localization::Get();
        for (const auto& stored : m_store.Mods()) {
            mods.emplace_back(ModSettings{ Localized(stored.schema, catalog), stored.ResolvedValues() });
        }
        return mods;
    }

    std::string SettingsService::ModTitle(std::string_view id) const
    {
        std::lock_guard lock(m_mutex);
        const auto* mod = m_store.FindMod(id);
        auto title = mod ? Localization::Get()->Title(id, mod->schema.title) : std::string{};
        return title.empty() ? std::string(id) : std::move(title);
    }

    std::vector<ModSettings> SettingsService::SnapshotMetadata(Metadata fields) const
    {
        std::vector<ModSettings> result;
        std::shared_ptr<const Localization::Catalog> catalog;
        {
            std::lock_guard lock(m_mutex);
            catalog = Localization::Get();
            result.reserve(m_store.Mods().size());
            for (const auto& mod : m_store.Mods()) {
                const auto& schema = mod.schema;
                auto& copy = result.emplace_back().schema;
                copy.id = schema.id;
                copy.title = schema.title;
                copy.hidden = schema.hidden;
                copy.page = schema.page;
                switch (fields) {
                case Metadata::Manifests:
                    copy.extends = schema.extends;
                    copy.version = schema.version;
                    copy.nexusModId = schema.nexusModId;
                    copy.dependencies = schema.dependencies;
                    break;
                case Metadata::Hotkeys:
                    copy.extendsOptional = schema.extendsOptional;
                    copy.hotkeys = schema.hotkeys;
                    break;
                case Metadata::Actions:
                    copy.description = schema.description;
                    // Even an empty group can supply the heading for another mod's actions.
                    for (const auto& group : schema.groups) {
                        auto& out = copy.groups.emplace_back(SettingsGroup{ group.id, group.label, {} });
                        for (const auto& control : group.controls) {
                            if (const auto* action = std::get_if<ActionDefinition>(&control)) out.controls.emplace_back(*action);
                        }
                    }
                    break;
                }
            }
        }
        for (auto& mod : result) {
            if (fields == Metadata::Manifests) mod.schema.title = catalog->Title(mod.schema.id, mod.schema.title);
            else catalog->Apply(mod.schema);
        }
        return result;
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

    std::optional<ModSettings> SettingsService::FindMod(std::string_view mod) const
    {
        std::lock_guard lock(m_mutex);
        const auto* stored = m_store.FindMod(mod);
        if (!stored) return std::nullopt;
        return ModSettings{ Localized(stored->schema, Localization::Get()), stored->ResolvedValues() };
    }

    void SettingsService::Localize(const std::filesystem::path& directory, std::string_view language)
    {
        // Serialize catalog loads with each other and structural writes through publication.
        // Catalog construction reads schema definitions only; readers can use the prior catalog.
        std::unique_lock registry(m_registryMutex);
        auto catalog = std::make_shared<Localization::Catalog>(directory, language, m_store.Mods());
        std::lock_guard lock(m_mutex);
        Localization::Publish(std::move(catalog));
        ++m_schemaRevision;
        for (const auto& mod : m_store.Mods()) {
            Notify(mod.schema.id, std::nullopt);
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
            std::lock_guard lock(m_mutex);
            m_store.m_mods[record.position].values.swap(*saved.values);
            if (saved.result.changed) {
                if (saved.affectsBindings) ++m_bindingRevision;
                Notify(mod, key);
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
            m_localized.clear(); // Page ownership and visibility can change on other mods.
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
            m_localized.clear();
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
        auto& change = m_recentChanges[m_revision++ % m_recentChanges.size()];
        change.first = mod;
        change.second = key.value_or("");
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
