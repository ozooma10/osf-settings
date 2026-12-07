#pragma once

#include "Settings/SettingsSchema.h"
#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <span>

namespace OSFSettings
{
    enum class ActionError { None, NotReady, InvalidArgument, UnknownAction, AlreadyRegistered, Busy, UnknownInvocation };
    enum class ActionState { Ready, Running, Succeeded, Failed };

    struct ActionStatus
    {
        bool available{};
        ActionState state{};
        std::string message;
    };

    struct ActionSnapshot
    {
        std::string mod;
        std::string id;
        ActionStatus status;
    };

    class ActionService
    {
    public:
        using Invocation = std::uint64_t;
        using Callback = std::function<void(Invocation, const std::string& mod, const std::string& id)>;
        static ActionService& Get();
        void Initialize(std::span<const ModSchema* const> schemas);
        void Initialize(const std::vector<ModSettings>& mods);
        ActionError Register(std::string_view mod, std::string_view id, Callback callback, bool sessionScoped = false);
        ActionError Invoke(std::string_view mod, std::string_view id, Invocation& out);
        ActionError Complete(Invocation invocation, bool succeeded, std::string message);
        ActionStatus Status(std::string_view mod, std::string_view id) const;
        std::vector<ActionSnapshot> Snapshot() const;
        std::uint64_t Revision() const noexcept { return m_revision.load(); }

        void Suspend(std::uint8_t operation);
        void Resume(std::uint8_t operation);
        void ClearSession(); // Keeps native handlers, retires Papyrus handlers and all invocation tokens.

    private:
        using Key = std::pair<std::string, std::string>;
        using KeyView = std::pair<std::string_view, std::string_view>;
        struct KeyLess
        {
            using is_transparent = void;
            bool operator()(const Key& a, const Key& b) const noexcept { return a < b; }
            bool operator()(const Key& a, const KeyView& b) const noexcept { return KeyView{ a.first, a.second } < b; }
            bool operator()(const KeyView& a, const Key& b) const noexcept { return a < KeyView{ b.first, b.second }; }
        };
        struct Entry
        {
            Callback callback;
            bool sessionScoped{};
            Invocation invocation{};
            ActionState state{};
            std::string message;
        };
        ActionStatus StatusOf(const Entry& entry) const;
        mutable std::mutex m_mutex;
        std::map<Key, Entry, KeyLess> m_actions;
        std::map<std::uint8_t, std::uint32_t> m_transitions;
        Invocation m_nextInvocation{ 1 }; // Never reset or reused during this process.
        std::atomic_uint64_t m_revision{};
        bool m_ready{};
    };
}
