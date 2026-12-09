#pragma once

#include "SettingsStore.h"

#include <atomic>
#include <array>
#include <condition_variable>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <thread>
#include <utility>

namespace OSFSettings
{
    namespace Localization { class Catalog; }

    class SettingsService
    {
    public:
        using Subscription = std::uint64_t;
        struct Change
        {
            const std::string& mod;
            const std::string* key; // Null requests a full refresh. Strings last through the callback.
        };
        using Changed = std::function<void(const Change&)>; // Callbacks must not throw.
        struct ModSnapshot
        {
            std::shared_ptr<const ModSchema> schema;
            std::shared_ptr<const SettingValues> values; // Complete effective values (overrides merged over defaults).
            std::optional<SettingValue> GetValue(std::string_view key) const
            {
                if (!values) return std::nullopt;
                const auto found = values->find(key);
                return found != values->end() ? std::optional{ found->second } : std::nullopt;
            }
        };
        using SnapshotPtr = std::shared_ptr<const std::vector<ModSnapshot>>;

        static SettingsService& Get();

        void Load(const std::filesystem::path& schemas, const std::filesystem::path& values);
        bool Start(); // After the notification dispatcher is installed. False when Load has not run.
        void Localize(const std::filesystem::path& directory, std::string_view language);
        // Immutable, localized snapshot of all registered mods and their effective values.
        SnapshotPtr Snapshot() const;
        std::string ModTitle(std::string_view id) const;
        struct ValueUpdate { std::string mod, key; SettingValue value; };
        // A full refresh is required if the history expired or contains a mod-wide change.
        std::optional<std::vector<ValueUpdate>> ValueUpdates(std::uint64_t since) const;
        std::optional<ModSnapshot> FindMod(std::string_view mod) const; // Immutable localized view of one mod.
        // Reads one stored record (sparse values, untranslated) under the service lock without copying it.
        // fn receives nullptr for an unknown mod and must not call back into the service.
        template <class F>
        auto Inspect(std::string_view mod, F&& fn) const
        {
            std::lock_guard lock(m_mutex);
            return std::forward<F>(fn)(m_store.FindMod(mod));
        }
        // The callback consumes a borrowed definition and committed values under the reader lock.
        // Folded lookup accepts an already ASCII-folded Papyrus key.
        template <class F>
        auto InspectSetting(std::string_view mod, std::string_view key, bool folded, F&& fn) const
        {
            std::lock_guard lock(m_mutex);
            return std::forward<F>(fn)(m_store.Lookup(mod, key, folded));
        }
        std::vector<SettingsLoadError> LoadErrors() const;
        bool HasPendingChanges() const noexcept;
        void DispatchChanges() noexcept;

        bool IsReady() const noexcept;
        std::expected<SettingValue, SettingsError> GetValue(std::string_view mod, std::string_view key) const;
        SettingsError SetValue(std::string_view mod, std::string_view key, SettingValue value);
        SettingsError Reset(std::string_view mod, std::string_view key);
        SettingsError ResetMod(std::string_view mod);
        struct ProfileApplyStats
        {
            std::size_t applied{};
            std::size_t unchanged{};
            std::size_t skipped{};
            std::size_t failedMods{};
        };
        // Applies every valid setting present in modsObject, keeping current values for anything omitted.
        ProfileApplyStats ApplyModSettings(const nlohmann::json& modsObject, std::string_view excludedMod = "osfsettings");
        SettingsError RegisterProvider(ModSettings mod, SettingsStore::Save save, std::uint64_t& registration);
        SettingsError UnregisterProvider(std::uint64_t registration);
        std::uint64_t Revision() const noexcept { return m_revision.load(); }
        // Physical key changes, full mod resets, and schema registration can affect input routing.
        std::uint64_t BindingRevision() const noexcept { return m_bindingRevision.load(); }
        // Definition/localization changes affect dependency reports; ordinary value writes do not.
        std::uint64_t SchemaRevision() const noexcept { return m_schemaRevision.load(); }
        SettingsError Subscribe(std::string_view mod, Changed callback, Subscription& out);
        SettingsError Unsubscribe(Subscription subscription);

    private:
        struct Listener
        {
            std::string mod;
            Changed callback;
            bool active{ true };
            bool fullRefresh{ true };
            std::set<std::string, std::less<>> keys;
            std::thread::id invokingThread;
        };

        SettingsError Edit(std::string_view mod, std::optional<std::string_view> key, std::optional<SettingValue> value);
        void EnsureCatalog(const std::shared_ptr<const Localization::Catalog>& catalog) const;
        void RebuildPublished(std::string_view replacedMod = {});
        void Notify(std::string_view mod, std::optional<std::string_view> key) noexcept;
        void Invoke(const std::shared_ptr<Listener>& listener, const std::string* key);

        mutable std::mutex m_mutex;
        // Writes share the registry lock to pin the record and its provider through publication.
        // Only structural changes take it exclusively. Readers only use m_mutex.
        std::shared_mutex m_registryMutex;
        std::condition_variable m_callbackFinished;
        SettingsStore m_store;
        mutable std::shared_ptr<const Localization::Catalog> m_publishedCatalog;
        mutable SnapshotPtr m_published{ std::make_shared<const std::vector<ModSnapshot>>() };
        std::map<Subscription, std::shared_ptr<Listener>> m_listeners;
        std::map<std::string, std::set<Subscription>, std::less<>> m_listenersByMod;
        std::set<Subscription> m_dirtyListeners;
        Subscription m_nextSubscription{ 1 };
        bool m_loaded{};
        std::atomic_bool m_ready{};
        std::atomic_bool m_pending{};
        std::atomic_bool m_dispatching{};
        std::atomic_uint64_t m_revision{};
        std::atomic_uint64_t m_schemaRevision{};
        std::atomic_uint64_t m_bindingRevision{};
        std::array<std::pair<std::string, std::string>, 64> m_recentChanges; // Empty key requests a full refresh.
    };
}
