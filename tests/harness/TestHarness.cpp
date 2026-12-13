#include "Harness/TestHarness.h"
#include "Harness/TranslationRegistration.h"
#include "Acceptance.h"

#include "Settings/SettingsService.h"
#include "Settings/Localization.h"
#include "Utils/Paths.h"
#include "RE/B/BSService.h"
#include "RE/C/ControlMap.h"
#include <Windows.h>
#undef ERROR
#include <nlohmann/json.hpp>
#include <atomic>
#include <cstring>
#include <mutex>

namespace OSFSettings::TestHarness
{
    nlohmann::json TranslationRegistrationSnapshot();
    namespace
    {
        using Json = nlohmann::json;
        using Value = RE::Scaleform::GFx::Value;
        std::mutex g_mutex;
        Json g_state = {
            {"inputAttached", false}, {"menuOpen", false}, {"openKeyCode", nullptr},
            {"bindingObservedAtMs", 0}, {"hotkeyInput", {{"sequence", 0}, {"pressSequence", 0}}},
            {"menuInput", {{"sequence", 0}, {"pressSequence", 0}}}, {"ui", Json::object()}
        };
        std::atomic_bool g_queued{};
        std::atomic<std::uint64_t> g_lastPoll{};

        Json CopyValue(const Value& value, unsigned depth = 0)
        {
            if (depth > 6) return nullptr;
            if (value.IsBoolean()) return value.GetBoolean();
            if (value.IsInt()) return value.GetInt();
            if (value.IsUInt()) return value.GetUInt();
            if (value.IsNumber()) return value.GetNumber();
            if (value.IsString()) return value.GetString();
            if (value.IsArray()) {
                auto result = Json::array();
                class Collector final : public Value::ArrayVisitor
                {
                public:
                    Collector(Json& result, unsigned depth) : result(result), depth(depth) {}
                    void Visit(std::uint32_t index, const Value& entry) override
                    {
                        try { if (index < 128) result.push_back(CopyValue(entry, depth + 1)); } catch (...) {}
                    }
                    Json& result;
                    unsigned depth;
                } collector(result, depth);
                auto array = value;
                array.VisitElements(&collector);
                return result;
            }
            if (value.IsObject()) {
                auto result = Json::object();
                // Deliberately only the fields this development movie emits.
                for (const auto* field : {"initialized", "closing", "refreshing", "mod", "group", "selectedIndex",
                    "selection", "rows", "stage", "capture", "kind", "index", "key", "type", "value", "valueText", "title",
                    "rect", "controlRect", "labelRect", "leftControlRect", "rightControlRect", "x", "y", "width", "height", "visibleRect", "active", "ready",
                    "editable", "minimum", "maximum", "status", "scrollPosition", "startupPhase", "state", "diagnosticError",
                    "mouse", "mouseDown", "mouseClick", "sequence", "frame", "target", "buttonDown", "saving",
                    "rootPage", "issueCount", "alternate", "action", "source", "records", "device", "slot", "modifier", "context",
                    "translations", "heading", "originalContext", "kbm", "gamepad", "unicode", "unknown", "vanilla", "requiredHeading", "conflictText",
                    "nativeRows", "divider", "presentationContext", "menuHeading", "sectionHeading", "countText",
                    "bindings", "count", "required", "requiredActions", "selectedKey", "query", "searching", "searchRect", "sourceRect", "clearRect", "primaryRect", "alternateRect",
                    "largeText", "stringEditor", "text", "valid", "feedback", "focused", "maxLength", "issueId", "severity", "impact", "nextSteps", "issueDetails", "extent", "position", "emptyText", "detailHint",
                    "home", "interfacesVisible", "expanded", "interfacesFocused", "actionConfirmation", "actionState", "available", "launch", "message", "navigation", "editingPanel", "editingValue", "inputReady",
                    "preview", "visible", "path", "frameRect", "overlayVisible", "overlayPath", "overlayState", "overlayWidth", "overlayHeight", "overlayChoices", "overlaySelected", "overlaySplit", "overlaySplitRatio", "overlayScene", "overlayScenes",
                    "playerView", "previewToken", "previewError", "overlaySplitSide", "overlayLeftPath", "overlayRightPath", "targets"}) {
                    Value member;
                    if (value.GetMember(field, &member) && !member.IsUndefined()) result[field] = CopyValue(member, depth + 1);
                }
                return result;
            }
            return nullptr;
        }

        void ObserveBinding() noexcept
        {
            // Queue submission can execute inline during startup. Refuse that lane.
            if (RE::BSService::TaskQueue::GetDrainOwnerThreadID() != ::GetCurrentThreadId() ||
                !RE::BSService::TaskQueue::IsQueueEnabled()) return;
            try {
                Json binding = nullptr;
                std::uint32_t testBinding = 255;
                std::uint32_t acceptanceBinding = 255;
                std::uint32_t freeTestKey = 255;
                auto menuBindings = Json::object();
                auto inputContexts = Json::array();
                if (const auto* map = RE::ControlMap::GetSingleton()) {
                    for (const auto& context : map->GetActiveInputContexts())
                        inputContexts.push_back(std::string(RE::ControlMap::GetInputContextName(context.inputContextID)));
                    bool occupied[256]{};
                    for (const auto& entry : map->GetMappings(RE::ControlMap::InputContextID::kMainGameplay,
                        RE::InputEvent::DeviceType::kKeyboard)) {
                        if (entry.keyCode < 256) occupied[entry.keyCode] = true;
                        if (std::string_view(entry.eventID.c_str()) == "osfsettings/openMenu" &&
                            entry.bindingSlot == RE::ControlMap::BindingSlot::kMain) {
                            binding = entry.keyCode;
                        }
                        if (std::string_view(entry.eventID.c_str()) == "learning/testHotkey" &&
                            entry.bindingSlot == RE::ControlMap::BindingSlot::kMain) {
                            testBinding = entry.keyCode;
                        }
                        if (std::string_view(entry.eventID.c_str()) == "osfacceptance/pulse" &&
                            entry.bindingSlot == RE::ControlMap::BindingSlot::kMain) acceptanceBinding = entry.keyCode;
                    }
                    for (const std::uint32_t key : { 117u, 118u, 119u, 122u }) {
                        if (!occupied[key]) { freeTestKey = key; break; }
                    }
                    // Settings requests this native navigation context. Preserve
                    // slots/chords instead of pretending an alternate is the main key.
                    for (const auto context : { RE::ControlMap::InputContextID::kBasicMenuNav, RE::ControlMap::InputContextID::kVirtualController }) {
                        for (const auto& entry : map->GetMappings(context, RE::InputEvent::DeviceType::kKeyboard)) {
                            const auto action = std::string(entry.eventID.c_str());
                            if (!menuBindings.contains(action)) menuBindings[action] = Json::array();
                            menuBindings[action].push_back({{"keyCode", entry.keyCode},
                                {"modifierKeyCode", entry.modifierKeyCode}, {"slot", static_cast<std::uint32_t>(entry.bindingSlot)},
                                {"contextID", static_cast<std::uint32_t>(context)}});
                        }
                    }
                }
                std::scoped_lock lock(g_mutex);
                g_state["openKeyCode"] = std::move(binding);
                g_state["activeInputContexts"] = std::move(inputContexts);
                g_state["testHotkeyCode"] = testBinding;
                g_state["acceptanceHotkeyCode"] = acceptanceBinding;
                g_state["freeTestKey"] = freeTestKey;
                g_state["menuBindings"] = std::move(menuBindings);
                g_state["menuBindingsObservedAtMs"] = ::GetTickCount64();
                g_state["bindingObservedAtMs"] = ::GetTickCount64();
            } catch (...) {}
        }
    }

    void Poll() noexcept
    {
        const auto now = ::GetTickCount64();
        if (now - g_lastPoll.load() < 250 || g_queued.exchange(true)) return;
        g_lastPoll.store(now);
        try {
            if (auto* queue = RE::BSService::TaskQueue::GetSingleton(); queue && RE::BSService::TaskQueue::IsQueueEnabled()) {
                queue->AddTask([] { ObserveBinding(); g_queued.store(false); });
            } else g_queued.store(false);
        } catch (...) { g_queued.store(false); }
    }

    void SetInputAttached(bool attached) noexcept
    {
        try { std::scoped_lock lock(g_mutex); g_state["inputAttached"] = attached; } catch (...) {}
    }

    void MenuState(bool open) noexcept
    {
        try {
            std::scoped_lock lock(g_mutex);
            g_state["menuOpen"] = open;
            g_state["menuObservedAtMs"] = ::GetTickCount64();
            if (!open) g_state["ui"] = Json::object();
        } catch (...) {}
    }

    void ObserveInputMapping(const RE::InputEvent* event) noexcept
    {
        if (!event || event->eventType != RE::InputEvent::EventType::kButton) return;
        const auto* button = static_cast<const RE::ButtonEvent*>(event);
        if (button->value > 0 && button->heldDownSecs != 0) return;
        const bool keyboard = event->deviceType == RE::InputEvent::DeviceType::kKeyboard;
        if (!keyboard && (event->deviceType != RE::InputEvent::DeviceType::kGamepad || button->idCode != 0x80)) return;
        try {
            std::scoped_lock lock(g_mutex);
            if (keyboard && (button->idCode <= 0 || button->idCode >= 255 || g_state["openKeyCode"] != button->idCode)) return;
            auto& edges = g_state[keyboard ? "openingKeyQueueEdges" : "gamepadQueueEdges"];
            edges.push_back({{"observedAtMs", ::GetTickCount64()}, {"key", button->idCode},
                {"deviceID", button->deviceID}, {"userEvent", button->strUserEvent.c_str()}, {"disabled", button->disabled},
                {"menuOpen", g_state["menuOpen"]},
                {"value", button->value}, {"held", button->heldDownSecs}});
            if (edges.size() > 32) edges.erase(edges.begin());
        } catch (...) {}
    }

    void ObserveInput(const RE::ButtonEvent* event, bool hotkey) noexcept
    {
        if (!event) return;
        try {
            std::scoped_lock lock(g_mutex);
            auto& input = g_state[hotkey ? "hotkeyInput" : "menuInput"];
            const auto sequence = input.value("sequence", std::uint64_t{}) + 1;
            const auto presses = input.value("pressSequence", std::uint64_t{}) +
                (event->value > 0 && event->heldDownSecs == 0 ? 1 : 0);
            input = {{"sequence", sequence}, {"pressSequence", presses}, {"observedAtMs", ::GetTickCount64()},
                {"device", static_cast<std::uint32_t>(event->deviceType)}, {"key", event->idCode},
                {"userEvent", event->QUserEvent().c_str()}, {"value", event->value}, {"held", event->heldDownSecs}};
            // Preserve the edges across menu transitions, even if a different event arrives before polling.
            using Device = RE::InputEvent::DeviceType;
            const bool forward = event->deviceType == Device::kKeyboard && event->idCode == 'W';
            const bool rightMouse = event->deviceType == Device::kMouse && event->idCode == 1;
            if ((forward || rightMouse) && (event->value == 0 || event->heldDownSecs == 0)) {
                auto& edges = g_state[forward ? "forwardEdges" : "rightMouseEdges"];
                auto edge = input;
                edge["menuOpen"] = g_state["menuOpen"];
                edge["handler"] = hotkey ? "hotkey" : "menu";
                edges.push_back(std::move(edge));
                if (edges.size() > 32) edges.erase(edges.begin());
            }
        } catch (...) {}
    }

    void ObserveUI(std::uint64_t frame, const Value* state) noexcept
    {
        try {
            ObserveTranslationRegistration();
            Json copy;
            if (state && state->IsObject()) copy = CopyValue(*state);
            std::scoped_lock lock(g_mutex);
            if (copy.is_object()) {
                g_state["ui"] = std::move(copy);
                g_state["ui"]["layoutObservedAtMs"] = ::GetTickCount64();
            }
            g_state["ui"]["frame"] = frame;
            g_state["ui"]["observedAtMs"] = ::GetTickCount64();
        } catch (...) {}
    }

    std::uint32_t Snapshot(char* buffer, std::uint32_t capacity) noexcept
    {
        if (buffer && capacity) buffer[0] = '\0';
        try {
            Json result;
            { std::scoped_lock lock(g_mutex); result = g_state; }
            auto& service = SettingsService::Get();
            result["ready"] = service.IsReady();
            const auto catalog = Localization::Get();
            result["localization"] = {{"language", catalog->Language()}, {"errors", catalog->Errors().size()}};
            result["valuesDirectory"] = Paths::UserDataDir().string();
            result["sampledAtMs"] = ::GetTickCount64();
            auto values = Json::object();
            for (const auto* key : {"notifications", "notificationLimit", "notificationVolume", "notificationMode", "notificationKey"}) {
                if (const auto value = service.GetValue("learning", key)) {
                    std::visit([&](const auto& current) {
                        if constexpr (std::is_same_v<std::decay_t<decltype(current)>, KeyBinding>) values[key] = current.keyCode;
                        else if constexpr (std::is_same_v<std::decay_t<decltype(current)>, EnumValue>) values[key] = current.value;
                        else values[key] = current;
                    }, *value);
                }
            }
            result["learning"] = std::move(values);
            result["translationRegistration"] = TranslationRegistrationSnapshot();
            result["acceptance"] = AcceptanceSnapshot();
            const auto text = result.dump();
            const auto required = static_cast<std::uint32_t>(text.size() + 1);
            if (buffer && capacity >= required) std::memcpy(buffer, text.c_str(), required);
            return required;
        } catch (const std::exception& error) {
            REX::ERROR("Settings test snapshot failed: {}", error.what());
            return 0;
        } catch (...) { return 0; }
    }
}

// Caller retries when the required capacity changes between the two calls.
extern "C" __declspec(dllexport) std::uint32_t __cdecl OSFSettings_TestSnapshot(char* buffer, std::uint32_t capacity) noexcept
{
    return OSFSettings::TestHarness::Snapshot(buffer, capacity);
}
