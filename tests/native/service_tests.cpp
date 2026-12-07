#include "../FileLock.h"
#include "API/SettingsApi.h"
#include "Core/Compatibility.h"
#include "Diagnostics/DiagnosticsService.h"
#include "Input/HotkeyInputState.h"
#include "Settings/SettingsService.h"
#include "Settings/SettingsJson.h"

#include <iostream>
#include <chrono>
#include <future>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <nlohmann/json.hpp>

extern "C" void* OSFSettings_RequestAPI(std::uint32_t, std::uint32_t*) noexcept;

namespace
{
    using namespace OSFSettings;
    using API::Status;
    using Json = nlohmann::ordered_json;
    using namespace std::chrono_literals;

    struct Events
    {
        API::ISettings* service{};
        std::vector<std::string> keys;
        std::thread::id thread;
        bool valid{ true };

        static void Changed(const char* mod, const char* key, void* context) noexcept
        {
            auto& self = *static_cast<Events*>(context);
            self.thread = std::this_thread::get_id();
            self.valid = self.valid && std::string_view(mod) == "sample";
            bool value{};
            self.valid = self.valid && self.service->GetBool(mod, "enabled", &value) == Status::Ok;
            self.keys.emplace_back(key ? key : "*");
        }
    };

    std::string ReadFile(const std::filesystem::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
    }
}

int TestSettingsService()
{
    int checks{};
    const auto check = [&](bool passed, const char* message) {
        ++checks;
        if (!passed) throw std::runtime_error(std::string("Settings service: ") + message);
    };
    const auto root = std::filesystem::temp_directory_path() /
        ("osfsettings-service-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup
    {
        std::filesystem::path root;
        ~Cleanup() { std::error_code ignored; std::filesystem::remove_all(root, ignored); }
    } cleanup{ root };
    const auto schemas = root / "schemas";
    const auto values = root / "values";
    const auto saved = values / "sample.json";
    std::filesystem::create_directories(schemas);
    const auto schema = Json::parse(R"({
        "schemaVersion": 1, "id": "sample", "groups": {"main": [
            {"key": "enabled", "type": "bool", "default": false},
            {"key": "count", "type": "int", "default": 3, "min": 0, "max": 10},
            {"key": "scale", "type": "float", "default": 0.15, "min": 0, "max": 1, "step": 0.1},
            {"key": "mode", "type": "enum", "default": "quiet", "options": ["quiet", "verbose-mode"]}
        ]}
    })");
    { std::ofstream output(schemas / "sample.json"); output << schema.dump(); }

    std::uint32_t version = 42;
    check(!OSFSettings_RequestAPI(0x00020000u, &version) && version == 0, "export rejects a different major");
    version = 42;
    check(!OSFSettings_RequestAPI(API::kVersion + 1, &version) && version == 0, "export rejects a newer minor");
    auto* exported = static_cast<API::ISettings*>(OSFSettings_RequestAPI(API::kBaseVersion, &version));
    check(exported && version == API::kVersion && !exported->IsReady() &&
        OSFSettings_RequestAPI(API::kBaseVersion, nullptr) == exported, "export returns the same interface before readiness");

    SettingsService backend;
    HotkeyInputState hotkeys;
    API::SettingsApi service{ backend, hotkeys };
    Events events{ &service };
    API::Subscription token{};
    std::string watched = "sample";
    check(service.Subscribe(watched.c_str(), &Events::Changed, &events, &token) == Status::Ok && token != 0,
        "subscribe before readiness");
    watched = "changed-caller-storage";
    bool enabled = true;
    check(service.GetBool(nullptr, "enabled", &enabled) == Status::InvalidArgument && enabled, "arguments precede readiness");
    check(service.GetBool("sample", "enabled", &enabled) == Status::NotReady && enabled, "read before readiness preserves output");
    check(service.SetBool("sample", "enabled", false) == Status::NotReady &&
        service.Reset("sample", "enabled") == Status::NotReady && service.ResetMod("sample") == Status::NotReady,
        "writes and resets wait for readiness");
    backend.DispatchChanges();
    check(events.keys.empty() && !backend.HasPendingChanges(), "initial refresh waits for readiness");
    backend.Load(schemas, values);
    check(!service.IsReady() && backend.LoadErrors().empty(), "loading alone does not start the service");
    backend.Start();
    check(service.IsReady() && backend.HasPendingChanges(), "starting enables pending notifications");
    backend.DispatchChanges();
    check(events.keys == std::vector<std::string>{ "*" } && events.valid, "initial refresh owns the subscribed mod string and permits reads");
    backend.DispatchChanges();
    check(events.keys.size() == 1 && !backend.HasPendingChanges(), "initial refresh is delivered once");
    events.keys.clear();
    auto revision = backend.Revision();
    check(backend.ModTitle("missing") == "missing" && backend.ModTitle("sample") == backend.FindMod("sample")->schema.title,
        "reporter titles resolve without a full settings snapshot");
    const auto manifests = backend.SnapshotMetadata(SettingsService::Metadata::Manifests);
    check(manifests.size() == 1 && manifests[0].schema.id == "sample" && manifests[0].schema.groups.empty() &&
        manifests[0].values.empty(), "manifest projections omit controls and values");

    check(service.GetBool("BAD", "enabled", &enabled) == Status::InvalidArgument &&
        service.GetBool("..", "enabled", &enabled) == Status::InvalidArgument &&
        service.GetBool("sample", "", &enabled) == Status::InvalidArgument &&
        service.GetBool("sample", "enabled", nullptr) == Status::InvalidArgument, "read argument validation");
    check(service.GetBool("missing", "enabled", &enabled) == Status::UnknownMod &&
        service.GetBool("sample", "missing", &enabled) == Status::UnknownSetting &&
        service.GetBool("sample", "count", &enabled) == Status::TypeMismatch && enabled, "read errors preserve scalar output");
    std::int64_t count = -1;
    double scale = -1;
    check(service.GetBool("sample", "enabled", &enabled) == Status::Ok && !enabled &&
        service.GetInt("sample", "count", &count) == Status::Ok && count == 3 &&
        service.GetFloat("sample", "scale", &scale) == Status::Ok && scale == 0.15, "exact typed defaults");
    check(backend.Snapshot()[0].values == backend.FindMod("sample")->schema.DefaultValues() &&
        backend.FindMod("sample")->values == backend.FindMod("sample")->schema.DefaultValues() && !std::filesystem::exists(saved),
        "list and single-mod snapshots resolve all defaults without saving them");
    check(service.SetInt("sample", "enabled", 1) == Status::TypeMismatch &&
        service.SetFloat("sample", "count", 3) == Status::TypeMismatch &&
        service.SetEnum("sample", "enabled", "quiet") == Status::TypeMismatch, "setters never coerce types");
    check(service.SetInt("sample", "count", 11) == Status::InvalidValue &&
        service.SetFloat("sample", "scale", std::numeric_limits<double>::infinity()) == Status::InvalidValue &&
        service.SetFloat("sample", "scale", std::numeric_limits<double>::quiet_NaN()) == Status::InvalidValue &&
        service.SetEnum("sample", "mode", "missing") == Status::InvalidValue, "bounds, finite values, and enum membership");
    check(service.SetBool(nullptr, "enabled", true) == Status::InvalidArgument &&
        service.SetEnum("sample", "mode", nullptr) == Status::InvalidArgument &&
        service.SetBool("missing", "enabled", true) == Status::UnknownMod &&
        service.SetBool("sample", "missing", true) == Status::UnknownSetting, "setter arguments and lookup errors");
    check(service.Reset("sample", "missing") == Status::UnknownSetting &&
        service.ResetMod("missing") == Status::UnknownMod && service.ResetMod("") == Status::InvalidArgument &&
        service.Reset("sample", "") == Status::InvalidArgument, "reset arguments and lookup errors");
    check(!backend.HasPendingChanges(), "rejected writes do not notify");
    check(backend.Revision() == revision, "rejected writes do not invalidate menu snapshots");

    API::Client client;
    client.Attach(&service);
    std::string mode = "unchanged";
    check(client.GetEnum("sample", "mode", mode) == Status::Ok && mode == "quiet",
        "SDK string reads use the native enum buffer interface");
    check(client.GetEnum("sample", "enabled", mode) == Status::TypeMismatch &&
        client.GetEnum(nullptr, "mode", mode) == Status::InvalidArgument && mode == "quiet",
        "SDK string reads preserve native errors and leave output unchanged");

    std::uint32_t required = 99;
    check(service.GetEnum("sample", "mode", nullptr, 0, &required) == Status::BufferTooSmall && required == 6, "enum size query includes NUL");
    char text[32] = "unchanged";
    required = 99;
    check(service.GetEnum("sample", "mode", text, 2, &required) == Status::BufferTooSmall &&
        required == 6 && std::string_view(text) == "unchanged", "short enum buffers are not modified");
    required = 99;
    check(service.GetEnum("sample", "mode", nullptr, 1, &required) == Status::InvalidArgument && required == 99 &&
        service.GetEnum("sample", "mode", text, sizeof(text), nullptr) == Status::InvalidArgument &&
        service.GetEnum("sample", "enabled", text, sizeof(text), &required) == Status::TypeMismatch && required == 99,
        "enum errors leave required unchanged");
    check(service.SetEnum("sample", "mode", "verbose-mode") == Status::Ok &&
        service.GetEnum("sample", "mode", text, 6, &required) == Status::BufferTooSmall && required == 13 &&
        service.GetEnum("sample", "mode", text, sizeof(text), &required) == Status::Ok && std::string_view(text) == "verbose-mode",
        "enum callers can retry after growth between query and copy");
    check(mode == "quiet" && client.GetEnum("sample", "mode", mode) == Status::Ok && mode == "verbose-mode",
        "SDK enum strings own their values and can read later changes");
    check(events.keys.empty(), "writes never dispatch inline");
    check(backend.Revision() > revision, "committed values invalidate menu snapshots before notification dispatch");
    const auto delta = backend.ValueUpdates(revision);
    check(delta && delta->size() == 1 && delta->front().mod == "sample" && delta->front().key == "mode" &&
        std::get<EnumValue>(delta->front().value).value == mode, "menu value delta uses current committed enum value");
    backend.DispatchChanges();
    check(events.keys == std::vector<std::string>{ "mode" }, "changed keys notify");
    events.keys.clear();
    const auto before = backend.Snapshot();
    check(Json::parse(ReadFile(saved))["values"] == Json{{"mode", "verbose-mode"}},
        "reading complete snapshots does not persist untouched defaults");
    check(service.SetBool("sample", "enabled", true) == Status::Ok && service.SetBool("sample", "enabled", false) == Status::Ok &&
        service.SetBool("sample", "enabled", true) == Status::Ok && service.SetInt("sample", "count", 8) == Status::Ok &&
        service.SetFloat("sample", "scale", 0.27) == Status::Ok, "valid writes commit without snapping floats");
    check(std::get<bool>(before[0].values.at("enabled")) == false, "menu snapshots own their values");
    backend.DispatchChanges();
    check(events.keys == std::vector<std::string>({ "count", "enabled", "scale" }) && events.thread == std::this_thread::get_id(),
        "changes coalesce and run on the dispatching thread");
    events.keys.clear();
    const auto persisted = ReadFile(saved);
    check(Json::parse(persisted)["values"]["count"] == 8, "successful writes reach disk before returning");
    revision = backend.Revision();
    OSFSettings::Test::FileLock writeLock(saved);
    check(service.SetInt("sample", "count", 9) == Status::SaveFailed && service.ResetMod("sample") == Status::SaveFailed &&
        service.Reset("sample", "enabled") == Status::SaveFailed, "save failures propagate through setters and resets");
    check(service.GetBool("sample", "enabled", &enabled) == Status::Ok && enabled &&
        service.GetInt("sample", "count", &count) == Status::Ok && count == 8 && ReadFile(saved) == persisted &&
        !backend.HasPendingChanges(), "failed atomic reset preserves all live values, disk, and notifications");
    check(service.SetInt("sample", "count", 8) == Status::Ok && !backend.HasPendingChanges(), "unchanged writes skip failed storage");
    check(backend.Revision() == revision, "failed saves and unchanged writes do not invalidate menu snapshots");
    writeLock.Release();
    check(service.ResetMod("sample") == Status::Ok, "mod reset commits");
    check(backend.Revision() > revision, "mod reset invalidates menu snapshots");
    check(!backend.ValueUpdates(revision), "a mod-wide reset falls back to a full refresh");
    check(Json::parse(ReadFile(saved))["values"] == Json::object() &&
        backend.FindMod("sample")->values == backend.FindMod("sample")->schema.DefaultValues(),
        "mod reset removes all overrides and publishes defaults in one transaction");
    backend.DispatchChanges();
    check(events.keys == std::vector<std::string>{ "*" }, "mod reset requests one full refresh");
    events.keys.clear();
    revision = backend.Revision();
    check(service.ResetMod("sample") == Status::Ok && !backend.HasPendingChanges(), "unchanged reset does not notify");
    check(backend.Revision() == revision, "unchanged reset does not invalidate menu snapshots");
    service.SetFloat("sample", "scale", 0.4);
    revision = backend.Revision();
    check(service.Reset("sample", "scale") == Status::Ok && service.GetFloat("sample", "scale", &scale) == Status::Ok && scale == 0.15,
        "single reset restores the exact off-step default");
    check(backend.Revision() > revision, "single reset invalidates menu snapshots");
    backend.DispatchChanges();
    events.keys.clear();

    Events duplicate{ &service };
    API::Subscription duplicateToken{};
    check(service.Subscribe("sample", &Events::Changed, &duplicate, &duplicateToken) == Status::Ok && duplicateToken != token,
        "duplicate subscriptions receive independent tokens");
    backend.DispatchChanges();
    check(events.keys.empty() && duplicate.keys == std::vector<std::string>{ "*" }, "new subscriber refresh does not refresh existing subscribers");
    check(service.Unsubscribe(duplicateToken) == Status::Ok && service.Unsubscribe(duplicateToken) == Status::UnknownSubscription &&
        service.Unsubscribe(0) == Status::UnknownSubscription, "unsubscribe removes exactly one token");
    API::Subscription unchanged = 123;
    check(service.Subscribe("BAD", &Events::Changed, &events, &unchanged) == Status::InvalidArgument && unchanged == 123 &&
        service.Subscribe("sample", nullptr, nullptr, &unchanged) == Status::InvalidArgument && unchanged == 123,
        "failed subscription leaves its output unchanged");
    Status missingStatus = Status::Ok;
    struct Missing { API::ISettings* service; Status* result; } missing{ &service, &missingStatus };
    API::Subscription missingToken{};
    check(service.Subscribe("missing", [](const char* mod, const char* key, void* context) noexcept {
        auto& self = *static_cast<Missing*>(context);
        bool value{};
        *self.result = key ? Status::InternalError : self.service->GetBool(mod, "enabled", &value);
    }, &missing, &missingToken) == Status::Ok, "unknown mods can subscribe");
    backend.DispatchChanges();
    check(missingStatus == Status::UnknownMod, "unknown mod still receives an initial refresh");
    service.Unsubscribe(missingToken);

    struct Reentrant
    {
        API::ISettings* service;
        SettingsService* backend;
        API::Subscription token{};
        int calls{};
        bool valid{ true };
    } reentrant{ &service, &backend };
    service.Subscribe("sample", [](const char* mod, const char*, void* context) noexcept {
        auto& self = *static_cast<Reentrant*>(context);
        ++self.calls;
        if (self.calls == 1) {
            self.valid = self.service->SetBool(mod, "enabled", true) == Status::Ok;
            self.backend->DispatchChanges();
            self.valid = self.valid && self.calls == 1;
        } else {
            self.valid = self.valid && self.service->Unsubscribe(self.token) == Status::Ok;
        }
    }, &reentrant, &reentrant.token);
    backend.DispatchChanges();
    check(reentrant.calls == 1 && reentrant.valid && backend.HasPendingChanges(), "callback writes defer and recursive dispatch is suppressed");
    service.SetInt("sample", "count", 7);
    backend.DispatchChanges();
    check(reentrant.calls == 2 && reentrant.valid && service.Unsubscribe(reentrant.token) == Status::UnknownSubscription,
        "self-unsubscribe suppresses remaining keys from the captured pass");
    events.keys.clear();

    std::atomic_int writeErrors{};
    std::jthread booleans([&] {
        for (int i = 0; i < 16; ++i) if (service.SetBool("sample", "enabled", i % 2 != 0) != Status::Ok) ++writeErrors;
    });
    std::jthread integers([&] {
        for (int i = 0; i < 16; ++i) if (service.SetInt("sample", "count", i % 10) != Status::Ok) ++writeErrors;
    });
    bool snapshotsValid = true;
    for (int i = 0; i < 32; ++i) {
        const auto snapshot = backend.Snapshot();
        snapshotsValid = snapshotsValid && snapshot.size() == 1 && snapshot[0].values.size() == 4;
    }
    booleans.join();
    integers.join();
    const auto concurrent = Json::parse(ReadFile(saved))["values"];
    check(writeErrors == 0 && snapshotsValid && concurrent["enabled"] == true && concurrent["count"] == 5,
        "concurrent writes and menu snapshots preserve both committed settings");
    check(events.keys.empty(), "worker writes do not invoke callbacks");
    backend.DispatchChanges();
    check(events.keys == std::vector<std::string>({ "count", "enabled" }) && events.valid, "concurrent notifications coalesce");
    service.Unsubscribe(token);

    {
        auto slow = *backend.FindMod("sample");
        slow.schema.id = "slow";
        slow.values["enabled"] = false;
        auto peer = slow;
        peer.schema.id = "peer";
        std::uint64_t slowToken{}, peerToken{};
        std::promise<void> enteredSave, releaseSave;
        auto release = releaseSave.get_future();
        check(backend.RegisterProvider(std::move(slow), [&](const SettingValues&) {
            enteredSave.set_value();
            release.wait();
            return true;
        }, slowToken) == SettingsError::None, "register a provider with a controllable save");
        check(backend.RegisterProvider(std::move(peer), [](const SettingValues&) { return true; }, peerToken) == SettingsError::None,
            "register an independent writer");

        auto saving = std::async(std::launch::async, [&] { return backend.SetValue("slow", "enabled", true); });
        enteredSave.get_future().wait();
        auto reading = std::async(std::launch::async, [&] {
            return backend.GetValue("slow", "enabled") == SettingValue{false} &&
                backend.SetValue("peer", "enabled", true) == SettingsError::None &&
                backend.FindMod("peer")->values.at("enabled") == SettingValue{true};
        });
        const bool responsive = reading.wait_for(2s) == std::future_status::ready;
        std::promise<void> retiring;
        auto removing = std::async(std::launch::async, [&] {
            retiring.set_value();
            return backend.UnregisterProvider(slowToken);
        });
        retiring.get_future().wait();
        const bool pinned = removing.wait_for(50ms) == std::future_status::timeout;
        releaseSave.set_value();
        check(responsive && reading.get(), "readers see the committed value and a different provider can save during a pending write");
        check(pinned && saving.get() == SettingsError::None && removing.get() == SettingsError::None,
            "provider unregistration waits for its active save and publication");
        check(backend.GetValue("peer", "enabled") == SettingValue{true},
            "remaining provider index follows provider removal");

        const auto start = backend.Revision();
        const auto empty = backend.ValueUpdates(start);
        check(empty && empty->empty(), "an up-to-date menu receives an empty value delta");
        bool writesOk = backend.SetValue("peer", "count", std::int64_t{9}) == SettingsError::None;
        for (int i = 0; i < 63; ++i) {
            if (backend.SetValue("peer", "enabled", i % 2 != 0) != SettingsError::None) writesOk = false;
        }
        const auto window = backend.ValueUpdates(start);
        check(writesOk && backend.Revision() == start + 64 && window && window->size() == 2 &&
            (*window)[0].mod == "peer" && (*window)[0].key == "count" && (*window)[0].value == SettingValue{std::int64_t{9}} &&
            (*window)[1].mod == "peer" && (*window)[1].key == "enabled" && (*window)[1].value == SettingValue{false},
            "64 revisions retain the oldest edit and coalesce repeated edits to the current value");
        check(backend.SetValue("peer", "enabled", true) == SettingsError::None && !backend.ValueUpdates(start),
            "a menu more than 64 revisions behind requires a full refresh");
        const auto shifted = backend.ValueUpdates(start + 1);
        check(shifted && shifted->size() == 1 && shifted->front().key == "enabled" && shifted->front().value == SettingValue{true},
            "a wrapped history drops only the expired edit");
        check(backend.UnregisterProvider(peerToken) == SettingsError::None, "release the in-memory provider");
    }

    struct Blocking
    {
        std::mutex mutex;
        std::condition_variable cv;
        bool entered{};
        bool release{};
        int calls{};
    } blocking;
    API::Subscription blockingToken{};
    service.Subscribe("sample", [](const char*, const char*, void* context) noexcept {
        auto& self = *static_cast<Blocking*>(context);
        std::unique_lock lock(self.mutex);
        ++self.calls;
        self.entered = true;
        self.cv.notify_all();
        self.cv.wait(lock, [&] { return self.release; });
    }, &blocking, &blockingToken);
    std::jthread dispatch([&] { backend.DispatchChanges(); });
    bool entered{};
    {
        std::unique_lock lock(blocking.mutex);
        entered = blocking.cv.wait_for(lock, 2s, [&] { return blocking.entered; });
    }
    std::promise<void> unsubscribing;
    auto finished = std::async(std::launch::async, [&] {
        unsubscribing.set_value();
        return service.Unsubscribe(blockingToken);
    });
    unsubscribing.get_future().wait();
    const bool waited = finished.wait_for(50ms) == std::future_status::timeout;
    backend.DispatchChanges(); // An overlapping pass must not invoke another callback.
    {
        std::lock_guard lock(blocking.mutex);
        blocking.release = true;
    }
    blocking.cv.notify_all();
    dispatch.join();
    check(entered && waited && finished.get() == Status::Ok && blocking.calls == 1,
        "external unsubscribe waits for an in-flight callback and dispatch remains serial");
    revision = backend.Revision();
    check(service.SetBool("sample", "enabled", false) == Status::Ok && backend.Revision() > revision &&
        !backend.HasPendingChanges(), "writes invalidate menu snapshots without any subscribers");
    backend.DispatchChanges();
    check(blocking.calls == 1, "no callbacks occur after unsubscribe returns");

    const auto owned = backend.GetValue("sample", "mode");
    check(owned && std::get<EnumValue>(*owned).value == "quiet" &&
        backend.SetValue("sample", "mode", EnumValue{ "verbose-mode" }) == SettingsError::None &&
        service.GetEnum("sample", "mode", text, sizeof(text), &required) == Status::Ok &&
        std::string_view(text) == "verbose-mode" && std::get<EnumValue>(*owned).value == "quiet",
        "internal reads own their values and internal writes reach the native adapter");
    check(service.SetEnum("sample", "mode", "quiet") == Status::Ok &&
        std::get<EnumValue>(backend.GetValue("sample", "mode").value()).value == "quiet",
        "native writes reach the internal service");

    SettingsService::Subscription internalToken{};
    int internalCalls{};
    bool internalValid = true;
    check(backend.Subscribe("sample", [&](const SettingsService::Change& change) noexcept {
        ++internalCalls;
        internalValid = internalValid && internalToken != 0 && change.mod == "sample" &&
            backend.GetValue(change.mod, "enabled").has_value();
        if (internalCalls == 1) {
            internalValid = internalValid && !change.key;
            return;
        }
        internalValid = internalValid && change.key && *change.key == "enabled";
    }, internalToken) == SettingsError::None, "internal subscriptions accept captured callbacks");
    backend.DispatchChanges();
    backend.SetValue("sample", "enabled", true);
    backend.DispatchChanges();
    const auto internalRemoved = std::async(std::launch::async, [&] { return backend.Unsubscribe(internalToken); }).get();
    check(internalCalls == 2 && internalValid && internalRemoved == SettingsError::None,
        "internal callbacks receive initial and later notifications and release the in-flight state");

    bool released{};
    auto capture = std::shared_ptr<int>(new int{}, [&](int* value) {
        delete value;
        released = backend.GetValue("sample", "enabled").has_value();
    });
    backend.Subscribe("sample", [capture](const SettingsService::Change&) {}, internalToken);
    capture.reset();
    check(backend.Unsubscribe(internalToken) == SettingsError::None && released,
        "callback captures are destroyed outside the service lock");

    int temporaryCalls{};
    API::Subscription temporaryToken{};
    {
        API::SettingsApi temporary{ backend, hotkeys };
        check(temporary.Subscribe("sample", [](const char*, const char*, void* context) noexcept {
            ++*static_cast<int*>(context);
        }, &temporaryCalls, &temporaryToken) == Status::Ok, "temporary adapter subscribes to the same service");
    }
    backend.DispatchChanges();
    check(temporaryCalls == 1 && service.Unsubscribe(temporaryToken) == Status::Ok,
        "subscriptions belong to the service and outlive their adapter");

    auto invalid = schema;
    invalid["groups"]["main"][0]["key"] = std::string("enabled\0suffix", 14);
    std::string error;
    check(!SettingsJson::ParseSchema(invalid, "sample", error) && error.find("NUL") != std::string::npos, "schema rejects keys truncated by the ABI");
    invalid = schema;
    invalid["groups"]["main"][3]["options"][1] = std::string("bad\0option", 10);
    check(!SettingsJson::ParseSchema(invalid, "sample", error) && error.find("NUL") != std::string::npos, "schema rejects enum values truncated by the ABI");

    // A damaged settings page must still get its own diagnostic beside the DLL version check.
    std::ofstream(schemas / "osfsettings.json") << "{";
    std::ofstream(schemas / "consumer.json") << R"({"groups":{},"dependencies":{"osfsettings":"65535.65535.65535"}})";
    auto& startup = SettingsService::Get();
    startup.Load(schemas, values);
    auto& diagnostics = DiagnosticsService::Get();
    const auto failures = SchemaLoadIssues(startup.LoadErrors());
    check(failures.size() == 1 && failures.front().id == "schema:osfsettings.json" && diagnostics.Report(failures.front()),
        "a malformed OSF Settings manifest reports its file separately");
    ReportCompatibilityIssues();
    const auto issues = diagnostics.Snapshot();
    const auto dependency = std::ranges::find(issues, "dependency:osfsettings", &ModIssue::id);
    check(issues.size() == 2 && std::ranges::find(issues, "schema:osfsettings.json", &ModIssue::id) != issues.end() &&
        dependency != issues.end() && !dependency->installedVersion.empty() && dependency->requiredVersion == "65535.65535.65535",
        "a malformed page preserves its schema error and reports the running DLL as installed");
    return checks;
}

int main()
{
    try {
        const auto checks = TestSettingsService();
        std::cout << checks << " service checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
