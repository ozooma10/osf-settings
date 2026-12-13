#include "OSFSettingsMenu.h"
#include "Input/ContextHotkeys.h"
#include "Harness/TestHarness.h"
#include "SettingRow.h"
#include "GameplayOptionCommit.h"
#include "ModPage.h"
#include "Clipboard.h"
#include "Input/KeyNames.h"
#include "Input/NativeHotkeys.h"
#include <cmath>
#include "Core/Runtime.h"
#include "Core/Compatibility.h"
#include "Diagnostics/DiagnosticsService.h"
#include "Actions/ActionService.h"
#include "Settings/Localization.h"
#include "Settings/SettingsSchema.h"
#include "Settings/ProfileStore.h"
#include "Utils/Paths.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <nlohmann/json.hpp>
#include <unordered_map>
#include <Windows.h>
#undef ERROR
#include "RE/U/UI.h"
#include "RE/U/UIMessageQueue.h"
#include "RE/B/BSService.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESFile.h"

namespace OSFSettings
{
    namespace
    {
        // The capture device and code for a button event: virtual keys for keyboard and mouse, button masks for the controller.
        std::optional<std::pair<KeyCapture::Device, std::uint32_t>> CaptureInput(const RE::InputEvent* event)
        {
            if (!event || event->eventType != RE::InputEvent::EventType::kButton) return std::nullopt;
            const auto code = static_cast<std::uint32_t>(static_cast<const RE::ButtonEvent*>(event)->idCode);
            switch (event->deviceType) {
            case RE::InputEvent::DeviceType::kKeyboard: return std::pair{ KeyCapture::Device::Keyboard, code };
            case RE::InputEvent::DeviceType::kMouse: return std::pair{ KeyCapture::Device::Mouse, MouseVirtualKey(code) };
            case RE::InputEvent::DeviceType::kGamepad: return std::pair{ KeyCapture::Device::Gamepad, code };
            default: return std::nullopt;
            }
        }

        enum class Function : std::uintptr_t { GetRows = 1, SetBool, SetInt, SetFloat, SetEnum, Close, Startup, StartupFailed,
            SetKey, BeginKeyCapture, PollKeyCapture, CommitKeyCapture, CancelKeyCapture, BeginNativeBinding, EndNativeBinding, GetIssues,
            RequestBindings, PollBindings, TextInput, SetString, InvokeAction, Revision, Launch, GetLocalization, PollLaunch, OpenIssueModPage, Reset, GetGameplaySources,
            CommitGameplayChange, CommitGameplayBatch, GetProfiles, SaveProfile, UpdateProfile, LoadProfile, DeleteProfile,
            CopyIssue, GetAppearance, SelectTheme, GetLastPage, SetCurrentPage, GetValueUpdates, GetActionStates, PlayerView };
        // Movie-callable names and the dispatch id each one carries into Call.
        constexpr std::pair<const char*, Function> kMovieFunctions[]{
            { "playerView", Function::PlayerView },
            { "getLocalization", Function::GetLocalization }, { "getRows", Function::GetRows },
            { "getValueUpdates", Function::GetValueUpdates }, { "getActionStates", Function::GetActionStates },
            { "getAppearance", Function::GetAppearance }, { "selectTheme", Function::SelectTheme },
            { "getLastPage", Function::GetLastPage }, { "setCurrentPage", Function::SetCurrentPage },
            { "getGameplaySources", Function::GetGameplaySources }, { "commitGameplayChange", Function::CommitGameplayChange },
            { "commitGameplayBatch", Function::CommitGameplayBatch },
            { "getProfiles", Function::GetProfiles }, { "saveProfile", Function::SaveProfile },
            { "updateProfile", Function::UpdateProfile }, { "loadProfile", Function::LoadProfile },
            { "deleteProfile", Function::DeleteProfile },
            { "getIssues", Function::GetIssues }, { "openIssueModPage", Function::OpenIssueModPage }, { "copyIssue", Function::CopyIssue },
            { "invokeAction", Function::InvokeAction }, { "revision", Function::Revision },
            { "launch", Function::Launch }, { "pollLaunch", Function::PollLaunch },
            { "requestBindings", Function::RequestBindings }, { "pollBindings", Function::PollBindings },
            { "textInput", Function::TextInput },
            { "setBool", Function::SetBool }, { "setInt", Function::SetInt }, { "setFloat", Function::SetFloat },
            { "setEnum", Function::SetEnum }, { "setString", Function::SetString }, { "setKey", Function::SetKey },
            { "reset", Function::Reset },
            { "beginKeyCapture", Function::BeginKeyCapture }, { "pollKeyCapture", Function::PollKeyCapture },
            { "commitKeyCapture", Function::CommitKeyCapture }, { "cancelKeyCapture", Function::CancelKeyCapture },
            { "beginNativeBinding", Function::BeginNativeBinding }, { "endNativeBinding", Function::EndNativeBinding },
            { "close", Function::Close }, { "startup", Function::Startup }, { "startupFailed", Function::StartupFailed },
        };
        // Bound the loading card's wait; expiry invalidates the request.
        constexpr auto kOpenTimeout = std::chrono::seconds(30);
        // Official Gameplay Option owners on 1.16.244; labels and filename prefixes are not ownership.
        constexpr std::string_view kOfficialGameplaySources[]{
            "starfield.esm", "sfbgs007.esm", "sfbgs00d.esm", "sfbgs050.esm"
        };
        std::string ArgString(const RE::Scaleform::GFx::FunctionHandler::Params& params, std::uint32_t index)
        {
            return index < params.argCount && params.args[index].IsString() ? params.args[index].GetString() : "";
        }

        bool RememberLastPage()
        {
            const auto setting = SettingsService::Get().GetValue("osfsettings", "rememberLastPage");
            const auto* enabled = setting ? std::get_if<bool>(&*setting) : nullptr;
            return enabled && *enabled;
        }

        std::optional<std::int64_t> ParseInteger(std::string_view text)
        {
            std::int64_t value{};
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            return error == std::errc{} && end == text.data() + text.size() ? std::optional(value) : std::nullopt;
        }

        void Text(RE::Scaleform::GFx::Value& object, const char* name, const char* value)
        {
            object.SetMember(name, RE::Scaleform::GFx::Value(value));
        }

        void Text(RE::Scaleform::GFx::Value& object, const char* name, const std::string& value)
        {
            object.SetMember(name, RE::Scaleform::GFx::Value(value.c_str()));
        }

        std::optional<double> ArgNumber(const RE::Scaleform::GFx::Value& value)
        {
            if (value.IsNumber()) return value.GetNumber();
            if (value.IsUInt()) return static_cast<double>(value.GetUInt());
            if (value.IsInt()) return static_cast<double>(value.GetInt());
            return std::nullopt;
        }

        std::optional<std::uint32_t> JsonUInt32(const nlohmann::json& value)
        {
            if (value.is_number_unsigned()) {
                const auto n = value.get<std::uint64_t>();
                if (n <= UINT32_MAX) return static_cast<std::uint32_t>(n);
            } else if (value.is_number_integer()) {
                const auto n = value.get<std::int64_t>();
                if (n >= 0 && n <= UINT32_MAX) return static_cast<std::uint32_t>(n);
            }
            return std::nullopt;
        }

        std::optional<std::vector<ProfileStore::GameplayOptionEntry>> ParseGameplaySnapshot(std::string_view jsonText)
        {
            if (jsonText.empty()) return std::nullopt;
            try {
                const auto parsed = nlohmann::json::parse(jsonText);
                if (!parsed.is_array()) return std::nullopt;
                std::vector<ProfileStore::GameplayOptionEntry> entries;
                entries.reserve(parsed.size());
                for (const auto& item : parsed) {
                    if (!item.is_object()) continue;
                    const auto plugin = item.find("plugin");
                    const auto localId = item.find("localId");
                    const auto index = item.find("index");
                    if (plugin == item.end() || !plugin->is_string() ||
                        localId == item.end() || !localId->is_string() ||
                        index == item.end()) continue;
                    const auto idx = JsonUInt32(*index);
                    if (!idx) continue;
                    ProfileStore::GameplayOptionEntry entry;
                    entry.plugin = plugin->get<std::string>();
                    entry.localId = localId->get<std::string>();
                    entry.index = *idx;
                    if (const auto title = item.find("title"); title != item.end() && title->is_string()) entry.title = title->get<std::string>();
                    if (const auto choice = item.find("choice"); choice != item.end() && choice->is_string()) entry.choice = choice->get<std::string>();
                    entries.push_back(std::move(entry));
                }
                return entries;
            } catch (const std::exception&) {
                return std::nullopt;
            }
        }

        void FillProfileSaveResult(RE::Scaleform::GFx::Value& out, const ProfileStore::SaveResult& result)
        {
            out.SetMember("ok", RE::Scaleform::GFx::Value(result.ok));
            Text(out, "id", result.id);
            Text(out, "name", result.name);
            Text(out, "error", result.error);
            out.SetMember("modCount", RE::Scaleform::GFx::Value(static_cast<double>(result.modCount)));
            out.SetMember("settingCount", RE::Scaleform::GFx::Value(static_cast<double>(result.settingCount)));
            out.SetMember("gameplayCount", RE::Scaleform::GFx::Value(static_cast<double>(result.gameplayCount)));
            out.SetMember("preservedGameplay", RE::Scaleform::GFx::Value(result.preservedGameplay));
        }

        void FillActionState(RE::Scaleform::GFx::Value& row, const ActionStatus& state)
        {
            Text(row, "message", state.message);
            Text(row, "actionState", state.state == ActionState::Running ? tr("actions.working") : !state.available ? tr("actions.stateUnavailable") :
                state.state == ActionState::Succeeded ? tr("actions.stateCompleted") : state.state == ActionState::Failed ? tr("actions.stateFailed") : tr("actions.stateRun"));
            // The row draws a button from these; actionState stays the readable status.
            Text(row, "actionStatus", state.state == ActionState::Running ? "running" : !state.available ? "unavailable" :
                state.state == ActionState::Succeeded ? "succeeded" : state.state == ActionState::Failed ? "failed" : "ready");
            row.SetMember("editable", RE::Scaleform::GFx::Value(state.available));
        }

        using Context = RE::ControlMap::InputContextID;
        // Text editing temporarily replaces these contexts.
        constexpr Context kNavigationContexts[]{ Context::kBasicMenuNav, Context::kLeftThumbstick, Context::kRightThumbstick, Context::kVirtualController };

        // Callback destinations open in place; native destinations need their menu registered.
        bool MenuRegistered(const LaunchDestination& destination)
        {
            if (destination.menu.empty()) return true;
            const auto* ui = RE::UI::GetSingleton();
            return ui && ui->IsMenuRegistered(RE::BSFixedString(destination.menu.c_str()));
        }
    }

    OSFSettingsMenu::OSFSettingsMenu()
    {
        menuName = MENU_NAME.data();
        // Native menu-mode lifecycle suppresses console-command hotkeys.
        SetFlags(RE::IMenu::kUsesMenuMode | RE::IMenu::kPausesGame | RE::IMenu::kBlocksLowerMenuInput | RE::IMenu::ShowCursor | RE::IMenu::kModal);
    }

    void OSFSettingsMenu::PostCreate()
    {
        // Dynamic context updates apply only below priority 0x0C. Match PauseMenu; the newly opened menu is stacked above it.
        depthPriority = 0x0B;
        for (const auto context : kNavigationContexts) {
            AddInputContext(context);
        }
    }

    OSFSettingsMenu::~OSFSettingsMenu()
    {
        m_preview.Close(*this);
        ++*m_textRequests;
    }

    // Queue the context change; only the latest request for this open menu applies.
    void OSFSettingsMenu::RequestTextInput(bool enabled)
    {
        const auto generation = ++*m_textRequests;
        RE::BSService::TaskQueue::GetSingleton()->AddTask([weak = std::weak_ptr(m_textRequests), generation, enabled] {
            const auto request = weak.lock();
            if (!request || request->load() != generation) return;
            auto* ui = RE::UI::GetSingleton();
            if (!ui) return;
            const RE::BSFixedString name(MENU_NAME.data());
            auto current = ui->GetMenu(name);
            if (!current || !ui->IsMenuOpen(name)) return;
            auto* menu = static_cast<OSFSettingsMenu*>(current.get());
            if (menu->m_textRequests != request || menu->m_textInputActive == enabled) return;
            // Text editing must not inherit Accept/E or navigation/WASD.
            menu->inputContexts.end = menu->inputContexts.begin;
            if (enabled) {
                menu->AddInputContext(InputContextID::kTextInput);
            } else {
                for (const auto context : kNavigationContexts) {
                    menu->AddInputContext(context);
                }
            }
            menu->m_textInputActive = enabled;
        });
    }

    void OSFSettingsMenu::MapCodeObjectFunctions()
    {
        for (const auto& [name, function] : kMovieFunctions) {
            RegisterNativeFunction(name, static_cast<std::uint64_t>(function));
        }
        TestHarness::RegisterMenuFunctions(*this);
    }

    void OSFSettingsMenu::OnStartupFailed(std::string_view message)
    {
        REX::ERROR("OSF Settings menu startup failed: {}", message);
        Close();
    }

    void OSFSettingsMenu::Call(const RE::Scaleform::GFx::FunctionHandler::Params& params) noexcept
    {
        if (!params.ret || !params.movie || !params.movie->asMovieRoot) return;
        if (TestHarness::HandleMenuCall(params)) return;
        
        auto* root = params.movie->asMovieRoot.get();
        const auto function = static_cast<Function>(reinterpret_cast<std::uintptr_t>(params.userData));
        switch (function) {
        case Function::PlayerView: {
            using Value = RE::Scaleform::GFx::Value;
            const bool expanded = params.argCount == 8 || params.argCount == 9;
            if (!expanded && params.argCount != 5) {
                m_preview.Select({}, {}, {});
                *params.ret = Value(false);
                break;
            }
            const auto number = [&](unsigned slot, double limit) {
                const auto v = ArgNumber(params.args[slot]).value_or(0.);
                return static_cast<float>(std::isfinite(v) ? std::clamp(v, -limit, limit) : 0.);
            };
            Preview::Input input{ number(2, 1.e30), number(3, 1.e6), number(4, 2.), expanded };
            if (expanded) {
                input.command = static_cast<int>(number(5, 65535.));
                input.dx = number(6, 1.);
                input.dy = number(7, 1.);
                if (params.argCount == 9) input.failedImage = static_cast<int>(number(8, 65535.));
            }
            const auto result = m_preview.Select(ArgString(params, 0), ArgString(params, 1), input);
            if (!expanded) {
                // The inline view needs only visibility and the active input device.
                *params.ret = Value(result.ready ? (result.gamepad ? 2. : 1.) : 0.);
                break;
            }
            root->CreateObject(params.ret);
            auto& out = *params.ret;
            out.SetMember("ready", Value(result.ready));
            out.SetMember("failed", Value(result.failed));
            out.SetMember("busy", Value(result.busy));
            out.SetMember("gamepad", Value(result.gamepad));
            out.SetMember("marker", Value(result.marker));
            if (!result.ready) break;
            out.SetMember("mx", Value(double(result.markerX)));
            out.SetMember("my", Value(double(result.markerY)));
            if (!result.changed) break;
            const auto& panel = result.panel;
            Text(out, "subject", panel.subject);
            Text(out, "detail", panel.detail);
            Text(out, "status", panel.status);
            Text(out, "help", panel.help);
            Value list;
            root->CreateArray(&list);
            for (const auto& control : panel.controls) {
                if (!*control.label) break;
                Value item;
                root->CreateObject(&item);
                Text(item, "label", control.label);
                Text(item, "value", control.value);
                item.SetMember("primary", Value(double(control.primary)));
                item.SetMember("secondary", Value(double(control.secondary)));
                item.SetMember("enabled", Value(control.enabled));
                list.PushBack(item);
            }
            out.SetMember("controls", list);
            const auto& picker = panel.picker;
            if (picker.present) {
                Value data, tabs, choices;
                root->CreateObject(&data);
                data.SetMember("open", Value(picker.open));
                data.SetMember("activeTab", Value(double(picker.activeTab)));
                data.SetMember("page", Value(double(picker.page)));
                data.SetMember("pages", Value(double(picker.pages)));
                data.SetMember("previous", Value(double(picker.previous)));
                data.SetMember("next", Value(double(picker.next)));
                data.SetMember("close", Value(double(picker.close)));
                data.SetMember("actionBusy", Value(panel.pickerBusy));
                const auto& action = panel.pickerAction;
                if (*action.label && action.primary > 0) {
                    Text(data, "actionLabel", action.label);
                    Text(data, "actionStatus", action.value);
                    data.SetMember("actionCommand", Value(double(action.enabled ? action.primary : 0)));
                }
                root->CreateArray(&tabs);
                for (const auto& tab : picker.tabs) {
                    if (!*tab.label) break;
                    Value item;
                    root->CreateObject(&item);
                    Text(item, "label", tab.label);
                    item.SetMember("command", Value(double(tab.primary)));
                    tabs.PushBack(item);
                }
                data.SetMember("tabs", tabs);
                if (picker.open) {
                    const auto layout = Preview::Layout(panel);
                    data.SetMember("columns", Value(double(layout.columns)));
                    data.SetMember("rows", Value(double(layout.rows)));
                    data.SetMember("left", Value(double(layout.left)));
                    data.SetMember("top", Value(double(layout.top)));
                    data.SetMember("scale", Value(double(layout.scale)));
                }
                root->CreateArray(&choices);
                for (const auto& choice : picker.choices) {
                    if (!*choice.label) break;
                    Value item;
                    root->CreateObject(&item);
                    Text(item, "label", choice.label);
                    item.SetMember("command", Value(double(choice.command)));
                    item.SetMember("selected", Value(choice.selected));
                    item.SetMember("ready", Value(choice.ready));
                    item.SetMember("failed", Value(choice.failed));
                    const auto& path = panel.images[&choice - picker.choices];
                    if (*path) {
                        if (const auto image = NormalizePreviewPath(std::string_view(path, strnlen(path, sizeof(path)))))
                            Text(item, "image", *image);
                    }
                    choices.PushBack(item);
                }
                data.SetMember("choices", choices);
                out.SetMember("picker", data);
            }
            break;
        }
        case Function::Launch: {
            // 0 = rejected, 1 = closing (handoff queued), 2 = loading (pollLaunch reports the outcome).
            double result = 0;
            auto* ui = RE::UI::GetSingleton();
            if (!m_launch && ui && params.argCount == 2 && params.args[0].IsString() && params.args[1].IsString()) {
                auto destination = LauncherService::Get().Find(ArgString(params, 0), ArgString(params, 1));
                if (destination && destination->available && MenuRegistered(*destination)) {
                    if (destination->open) {
                        const auto request = LauncherService::Get().BeginOpen(destination->mod, destination->id);
                        if (request) {
                            m_launch = PendingLaunch{ std::move(*destination), request, std::chrono::steady_clock::now() + kOpenTimeout };
                            const auto& target = m_launch->destination;
                            REX::INFO("LaunchTrace: open requested request={} view='{}/{}'", request, target.mod, target.id);
                            target.open(target.mod, target.id, request);
                            result = 2;
                        }
                    } else {
                        m_launch = PendingLaunch{ std::move(*destination) };
                        CommitLaunch();
                        result = 1;
                    }
                }
            }
            *params.ret = RE::Scaleform::GFx::Value(result);
            break;
        }
        case Function::PollLaunch: {
            root->CreateObject(params.ret);
            const bool waiting = m_launch && !m_launch->closing;
            std::string state = waiting ? "pending" : m_launch ? "closing" : "idle", message;
            auto report = waiting ? LauncherService::Get().TakeResult(m_launch->requestId) : std::nullopt;
            if (report) {
                REX::INFO("LaunchTrace: open result request={} ready={} reason='{}'", m_launch->requestId, bool(report->afterClose), report->reason);
                if (report->afterClose) {
                    m_launch->afterClose = std::move(report->afterClose);
                    CommitLaunch();
                    state = "closing";
                } else {
                    state = "failed";
                    message = report->reason;
                    AbandonLaunch();
                }
            } else if (waiting && std::chrono::steady_clock::now() >= m_launch->deadline) {
                REX::INFO("LaunchTrace: open timed out request={}", m_launch->requestId);
                AbandonLaunch();
                state = "failed";
            }
            Text(*params.ret, "state", state);
            Text(*params.ret, "message", message);
            break;
        }
        case Function::GetLastPage: {
            if (RememberLastPage()) {
                const auto location = LauncherService::Get().LastPage();
                root->CreateObject(params.ret);
                Text(*params.ret, "page", location.page);
                Text(*params.ret, "section", location.section);
            }
            break;
        }
        case Function::SetCurrentPage:
            if (params.argCount == 2 && params.args[0].IsString() && params.args[1].IsString()) {
                m_currentPage = MenuPage{ ArgString(params, 0), ArgString(params, 1) };
            }
            break;
        case Function::GetAppearance: {
            const auto& themes = Runtime::Themes();
            const auto* active = themes.Active();
            root->CreateObject(params.ret);
            Text(*params.ret, "selected", active ? active->id : "default");
            Text(*params.ret, "preferred", themes.Preferred());
            params.ret->SetMember("preferenceError", RE::Scaleform::GFx::Value(themes.HasPreferenceError()));
            RE::Scaleform::GFx::Value choices, colors;
            root->CreateArray(&choices);
            for (const auto& theme : themes.Installed()) {
                RE::Scaleform::GFx::Value choice;
                root->CreateObject(&choice);
                Text(choice, "value", theme.id);
                Text(choice, "label", theme.name);
                choices.PushBack(choice);
            }
            root->CreateObject(&colors);
            if (active) {
                for (const auto& [role, value] : active->colors) colors.SetMember(role.c_str(), RE::Scaleform::GFx::Value(value));
                if (active->badges) {
                    RE::Scaleform::GFx::Value badges;
                    root->CreateArray(&badges);
                    for (const auto color : *active->badges) badges.PushBack(RE::Scaleform::GFx::Value(color));
                    colors.SetMember("badges", badges);
                }
            }
            params.ret->SetMember("options", choices);
            params.ret->SetMember("colors", colors);
            break;
        }
        case Function::SelectTheme: {
            std::string error;
            const auto id = ArgString(params, 0);
            const bool ok = params.argCount == 1 && Runtime::Themes().Select(id, error);
            if (ok) {
                DiagnosticsService::Get().Clear("osfsettings", std::string("theme:") + ThemeStore::PreferencesFile);
                REX::INFO("Menu theme selected: {}", id);
            } else REX::ERROR("Could not save menu theme '{}': {}", id, error);
            *params.ret = RE::Scaleform::GFx::Value(ok);
            break;
        }
        case Function::GetLocalization: {
            root->CreateObject(params.ret);
            const auto catalog = Localization::Get();
            for (const auto& [key, value] : catalog->UI()) {
                Text(*params.ret, key.c_str(), value);
            }
            break;
        }
        case Function::Revision:
            root->CreateString(params.ret, std::format("{}:{}:{}:{}:{}:{}", ContextHotkeys::Get().Revision(), SettingsService::Get().Revision(), ActionService::Get().Revision(),
                LauncherService::Get().Revision(), DiagnosticsService::Get().Revision(), SettingsService::Get().SchemaRevision()).c_str());
            break;
        case Function::GetValueUpdates: {
            *params.ret = nullptr;
            const auto text = ArgString(params, 0);
            std::uint64_t since{};
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), since);
            if (error != std::errc{} || end != text.data() + text.size()) break;
            const auto updates = SettingsService::Get().ValueUpdates(since);
            if (!updates) break;
            root->CreateArray(params.ret);
            for (const auto& update : *updates) {
                RE::Scaleform::GFx::Value row;
                root->CreateObject(&row);
                Text(row, "mod", update.mod);
                Text(row, "key", update.key);
                std::visit([&](const auto& value) {
                    using T = std::decay_t<decltype(value)>;
                    if constexpr (std::is_same_v<T, std::int64_t>) Text(row, "value", std::to_string(value));
                    else if constexpr (std::is_same_v<T, std::string>) Text(row, "value", value);
                    else if constexpr (std::is_same_v<T, EnumValue>) Text(row, "value", value.value);
                    else if constexpr (std::is_same_v<T, KeyBinding>) {
                        row.SetMember("value", RE::Scaleform::GFx::Value(static_cast<double>(value.keyCode)));
                        Text(row, "valueName", KeyName(value.keyCode));
                    } else row.SetMember("value", RE::Scaleform::GFx::Value(value));
                }, update.value);
                params.ret->PushBack(row);
            }
            break;
        }
        case Function::GetActionStates: {
            root->CreateArray(params.ret);
            for (const auto& action : ActionService::Get().Snapshot()) {
                RE::Scaleform::GFx::Value row;
                root->CreateObject(&row);
                Text(row, "mod", action.mod);
                Text(row, "key", action.id);
                FillActionState(row, action.status);
                params.ret->PushBack(row);
            }
            break;
        }
        case Function::InvokeAction: {
            ActionService::Invocation invocation{};
            auto result = ActionError::InvalidArgument;
            std::string error;
            if (params.argCount == 2 && params.args[0].IsString() && params.args[1].IsString()) {
                result = ActionService::Get().Invoke(ArgString(params, 0), ArgString(params, 1), invocation);
            }
            if (result != ActionError::None) {
                error = result == ActionError::Busy ? tr("actions.busy") : tr("actions.unavailable");
            }
            root->CreateObject(params.ret);
            params.ret->SetMember("ok", RE::Scaleform::GFx::Value(result == ActionError::None));
            Text(*params.ret, "error", error);
            break;
        }
        case Function::TextInput:
            RequestTextInput(params.argCount && params.args[0].IsBoolean() && params.args[0].GetBoolean());
            break;
        case Function::RequestBindings:
            *params.ret = RE::Scaleform::GFx::Value(RequestBindingSnapshot(m_bindings));
            break;
        case Function::PollBindings: {
            const auto snapshot = m_bindings->Read();
            root->CreateObject(params.ret);
            params.ret->SetMember("generation", RE::Scaleform::GFx::Value(snapshot->generation));
            Text(*params.ret, "state", snapshot->status == BindingSnapshot::Status::Ready ? "ready" :
                snapshot->status == BindingSnapshot::Status::Loading ? "loading" : "unavailable");
            RE::Scaleform::GFx::Value records;
            root->CreateArray(&records);
            for (const auto& entry : snapshot->records) {
                RE::Scaleform::GFx::Value record;
                root->CreateObject(&record);
                Text(record, "action", entry.action);
                record.SetMember("context", RE::Scaleform::GFx::Value(entry.context));
                record.SetMember("device", RE::Scaleform::GFx::Value(entry.device));
                record.SetMember("slot", RE::Scaleform::GFx::Value(entry.slot));
                record.SetMember("key", RE::Scaleform::GFx::Value(entry.key));
                record.SetMember("modifier", RE::Scaleform::GFx::Value(entry.modifier));
                record.SetMember("visibleInControls", RE::Scaleform::GFx::Value(entry.visibleInControls));
                records.PushBack(record);
            }
            params.ret->SetMember("records", records);
            break;
        }
        case Function::Close:
            Close();
            break;
        case Function::Startup:
            REX::INFO("OSF Settings menu movie: {}", ArgString(params, 0));
            break;
        case Function::StartupFailed:
            OnStartupFailed(ArgString(params, 0));
            break;
        case Function::BeginKeyCapture: {
            const auto mod = ArgString(params, 0);
            const auto key = ArgString(params, 1);
            const auto& settings = SettingsService::Get();
            struct CaptureOptions { bool mouse; bool gamepad; };
            const auto binding = settings.InspectSetting(mod, key, false, [&](const auto& setting) -> std::optional<CaptureOptions> {
                const auto* definition = setting ? std::get_if<KeyDefinition>(&setting->definition.definition) : nullptr;
                if (!definition || !settings.IsReady()) return std::nullopt;
                return CaptureOptions{ definition->allowMouse, definition->gamepad };
            });
            const bool ok = m_capture.GetSnapshot().state == KeyCapture::State::Idle && binding;
            if (ok) {
                m_captureMod = mod;
                m_captureKey = key;
                m_capture.BeginCapture(binding->mouse, binding->gamepad);
            }
            root->CreateObject(params.ret);
            params.ret->SetMember("ok", RE::Scaleform::GFx::Value(ok));
            break;
        }
        case Function::PollKeyCapture: {
            const auto snapshot = m_capture.GetSnapshot();
            const char* state = "idle";
            switch (snapshot.state) {
            case KeyCapture::State::WaitingForKey: state = "waiting"; break;
            case KeyCapture::State::KeySelected: state = "candidate"; break;
            case KeyCapture::State::ConfirmationRequested: state = "confirmed"; break;
            case KeyCapture::State::Cancelled: state = "cancelled"; break;
            default: break;
            }
            root->CreateObject(params.ret);
            Text(*params.ret, "state", state);
            if (snapshot.state == KeyCapture::State::KeySelected || snapshot.state == KeyCapture::State::ConfirmationRequested) {
                Text(*params.ret, "name", KeyName(snapshot.selectedKeyCode));
            }
            params.ret->SetMember("code", RE::Scaleform::GFx::Value(static_cast<double>(snapshot.selectedKeyCode)));
            params.ret->SetMember("released", RE::Scaleform::GFx::Value(snapshot.selectedKeyReleased));
            break;
        }
        case Function::CommitKeyCapture: {
            const auto snapshot = m_capture.GetSnapshot();
            const bool canSaveBinding = snapshot.selectedKeyReleased && (snapshot.state == KeyCapture::State::KeySelected || snapshot.state == KeyCapture::State::ConfirmationRequested);
            const bool ok = canSaveBinding && Runtime::SetValue(m_captureMod, m_captureKey, KeyBinding{ snapshot.selectedKeyCode }) == SettingsError::None;
            if (ok) m_capture.EndCapture();
            else m_capture.RetryConfirmation();
            root->CreateObject(params.ret);
            params.ret->SetMember("ok", RE::Scaleform::GFx::Value(ok));
            Text(*params.ret, "error", ok ? "" : tr("errors.save"));
            break;
        }
        case Function::CancelKeyCapture:
            m_capture.EndCapture();
            break;
        case Function::BeginNativeBinding:
            *params.ret = RE::Scaleform::GFx::Value(m_capture.GetSnapshot().state == KeyCapture::State::Idle && m_bindingEditor.Begin());
            break;
        case Function::EndNativeBinding:
            m_bindingEditor.End(params.argCount > 0 && params.args[0].IsBoolean() && params.args[0].GetBoolean());
            break;
        case Function::OpenIssueModPage: {
            const auto mod = ArgString(params, 0), id = ArgString(params, 1);
            bool opened = false;
            for (const auto& issue : DiagnosticsService::Get().Snapshot()) {
                if (issue.modId != mod || issue.id != id || !issue.nexusModId) continue;
                const auto result = OpenModPage(issue.nexusModId);
                opened = SUCCEEDED(result);
                REX::INFO("Open mod page: issue={}/{} nexusModId={} handedOff={} DesktopShellResult={:08X}",
                    mod, id, issue.nexusModId, opened, static_cast<std::uint32_t>(result));
                break;
            }
            *params.ret = RE::Scaleform::GFx::Value(opened);
            break;
        }
        case Function::CopyIssue: {
            const auto mod = ArgString(params, 0), id = ArgString(params, 1);
            bool copied = false;
            for (const auto& issue : DiagnosticsService::Get().Snapshot()) {
                if (issue.modId != mod || issue.id != id) continue;
                const auto version = SFSE::GetPluginVersion();
                copied = CopyToClipboard(IssueReport(issue, SettingsService::Get().ModTitle(issue.modId), std::format("{}.{}.{}", version[0], version[1], version[2])));
                REX::INFO("Copy issue: issue={}/{} copied={}", mod, id, copied);
                break;
            }
            *params.ret = RE::Scaleform::GFx::Value(copied);
            break;
        }
        case Function::GetIssues: {
            const auto issues = DiagnosticsService::Get().Snapshot();
            root->CreateArray(params.ret);
            if (issues.empty()) break;
            const auto settings = SettingsService::Get().Snapshot();
            std::unordered_map<std::string_view, std::string_view> titles;
            titles.reserve(settings->size());
            for (const auto& mod : *settings) {
                if (!mod.schema->title.empty()) titles.emplace(mod.schema->id, mod.schema->title);
            }
            for (const auto& issue : issues) {
                RE::Scaleform::GFx::Value row;
                root->CreateObject(&row);
                Text(row, "type", "issue");
                Text(row, "mod", issue.modId);
                Text(row, "id", issue.id);
                const auto found = titles.find(issue.modId);
                const char* reporter = found != titles.end() ? found->second.data() : issue.modId.c_str();
                Text(row, "modTitle", reporter);
                RE::Scaleform::GFx::Value affected;
                root->CreateArray(&affected);
                if (issue.affectedMods.empty()) affected.PushBack(RE::Scaleform::GFx::Value(reporter));
                for (const auto& name : issue.affectedMods) {
                    affected.PushBack(RE::Scaleform::GFx::Value(name.c_str()));
                }
                row.SetMember("affected", affected);
                Text(row, "severity", issue.severity == IssueSeverity::Error ? "ERROR" : "WARNING");
                Text(row, "severityLabel", tr(issue.severity == IssueSeverity::Error ? "issues.error" : "issues.warning"));
                Text(row, "title", issue.title);
                Text(row, "reason", issue.reason);
                Text(row, "impact", issue.impact);
                Text(row, "nextSteps", issue.nextSteps);
                Text(row, "note", issue.note);
                Text(row, "installedVersion", issue.installedVersion);
                Text(row, "requiredVersion", issue.requiredVersion);
                row.SetMember("nexusModId", RE::Scaleform::GFx::Value(issue.nexusModId));
                params.ret->PushBack(row);
            }
            break;
        }
        case Function::CommitGameplayChange: {
            std::uint32_t values[3]{};
            bool valid = params.argCount == 3;
            if (!valid) REX::WARN("Gameplay option commit rejected: expected 3 arguments, got {}", params.argCount);
            for (std::uint32_t i = 0; valid && i < 3; ++i) {
                // AS3 uint/int values have distinct GFx types from Number.
                const auto& arg = params.args[i];
                double value{};
                if (arg.IsUInt()) value = arg.GetUInt();
                else if (arg.IsInt()) value = arg.GetInt();
                else if (arg.IsNumber()) value = arg.GetNumber();
                else {
                    REX::WARN("Gameplay option commit rejected: argument {} has nonnumeric GFx type {}", i, static_cast<std::uint32_t>(arg.GetType()));
                    valid = false;
                    break;
                }
                valid = std::isfinite(value) && value >= 0 && value <= UINT32_MAX && value == std::floor(value);
                if (valid) values[i] = static_cast<std::uint32_t>(value);
                else REX::WARN("Gameplay option commit rejected: argument {} is not a uint32 value ({})", i, value);
            }
            *params.ret = RE::Scaleform::GFx::Value(valid && GameplayOptionCommit::Commit(values[0], values[1], values[2]));
            break;
        }
        case Function::CommitGameplayBatch: {
            root->CreateObject(params.ret);
            std::vector<GameplayOptionCommit::BatchEntry> batch;
            if (params.argCount == 1 && params.args[0].IsString()) {
                try {
                    const auto parsed = nlohmann::json::parse(ArgString(params, 0));
                    if (parsed.is_array()) {
                        batch.reserve(parsed.size());
                        for (const auto& item : parsed) {
                            if (!item.is_object()) continue;
                            const auto id = item.find("id");
                            const auto type = item.find("type");
                            const auto value = item.find("value");
                            if (id == item.end() || type == item.end() || value == item.end()) continue;
                            const auto rawId = JsonUInt32(*id);
                            const auto rawType = JsonUInt32(*type);
                            const auto rawValue = JsonUInt32(*value);
                            if (!rawId || !rawType || !rawValue) continue;
                            batch.push_back({ *rawId, *rawType, *rawValue });
                        }
                    }
                } catch (const std::exception&) {}
            }
            const auto result = GameplayOptionCommit::CommitBatch(batch);
            params.ret->SetMember("available", RE::Scaleform::GFx::Value(result.available));
            params.ret->SetMember("applied", RE::Scaleform::GFx::Value(static_cast<double>(result.applied)));
            params.ret->SetMember("unchanged", RE::Scaleform::GFx::Value(static_cast<double>(result.unchanged)));
            params.ret->SetMember("skipped", RE::Scaleform::GFx::Value(static_cast<double>(result.skipped)));
            params.ret->SetMember("failed", RE::Scaleform::GFx::Value(static_cast<double>(result.failed)));
            RE::Scaleform::GFx::Value appliedIds;
            root->CreateArray(&appliedIds);
            for (const auto id : result.appliedIds) appliedIds.PushBack(RE::Scaleform::GFx::Value(static_cast<double>(id)));
            params.ret->SetMember("appliedIds", appliedIds);
            break;
        }
        case Function::GetProfiles: {
            root->CreateArray(params.ret);
            for (const auto& profile : ProfileStore::List(Paths::ProfilesDir())) {
                RE::Scaleform::GFx::Value row;
                root->CreateObject(&row);
                Text(row, "id", profile.id);
                Text(row, "name", profile.name);
                Text(row, "updatedAt", profile.updatedAt);
                row.SetMember("modCount", RE::Scaleform::GFx::Value(static_cast<double>(profile.modCount)));
                row.SetMember("settingCount", RE::Scaleform::GFx::Value(static_cast<double>(profile.settingCount)));
                row.SetMember("gameplayCount", RE::Scaleform::GFx::Value(static_cast<double>(profile.gameplayCount)));
                params.ret->PushBack(row);
            }
            break;
        }
        case Function::SaveProfile: {
            root->CreateObject(params.ret);
            ProfileStore::SaveResult result;
            result.error = tr("profiles.invalidName");
            if (params.argCount >= 2 && params.args[0].IsString()) {
                const auto name = ArgString(params, 0);
                if (const auto bytes = ArgNumber(params.args[1]); bytes && *bytes == static_cast<double>(name.size())) {
                    const auto gameplay = params.argCount >= 3 && params.args[2].IsString() ? ParseGameplaySnapshot(ArgString(params, 2)) : std::nullopt;
                    const std::optional<std::span<const ProfileStore::GameplayOptionEntry>> span =
                        gameplay ? std::optional<std::span<const ProfileStore::GameplayOptionEntry>>(*gameplay) : std::nullopt;
                    result = ProfileStore::SaveNew(Paths::ProfilesDir(), SettingsService::Get(), name, span);
                }
            }
            FillProfileSaveResult(*params.ret, result);
            break;
        }
        case Function::UpdateProfile: {
            root->CreateObject(params.ret);
            ProfileStore::SaveResult result;
            result.error = tr("profiles.notFound");
            if (params.argCount >= 1 && params.args[0].IsString()) {
                const auto gameplay = params.argCount >= 2 && params.args[1].IsString() ? ParseGameplaySnapshot(ArgString(params, 1)) : std::nullopt;
                const std::optional<std::span<const ProfileStore::GameplayOptionEntry>> span =
                    gameplay ? std::optional<std::span<const ProfileStore::GameplayOptionEntry>>(*gameplay) : std::nullopt;
                result = ProfileStore::Update(Paths::ProfilesDir(), SettingsService::Get(), ArgString(params, 0), span);
            }
            FillProfileSaveResult(*params.ret, result);
            break;
        }
        case Function::LoadProfile: {
            root->CreateObject(params.ret);
            ProfileStore::LoadResult result;
            result.error = tr("profiles.notFound");
            if (params.argCount == 1 && params.args[0].IsString()) {
                result = ProfileStore::Load(Paths::ProfilesDir(), SettingsService::Get(), ArgString(params, 0));
            }
            params.ret->SetMember("ok", RE::Scaleform::GFx::Value(result.ok));
            Text(*params.ret, "id", result.id);
            Text(*params.ret, "name", result.name);
            Text(*params.ret, "error", result.error);
            params.ret->SetMember("appliedSettings", RE::Scaleform::GFx::Value(static_cast<double>(result.appliedSettings)));
            params.ret->SetMember("unchangedSettings", RE::Scaleform::GFx::Value(static_cast<double>(result.unchangedSettings)));
            params.ret->SetMember("skippedSettings", RE::Scaleform::GFx::Value(static_cast<double>(result.skippedSettings)));
            params.ret->SetMember("failedMods", RE::Scaleform::GFx::Value(static_cast<double>(result.failedMods)));
            RE::Scaleform::GFx::Value gameplay;
            root->CreateArray(&gameplay);
            for (const auto& entry : result.gameplayOptions) {
                RE::Scaleform::GFx::Value item;
                root->CreateObject(&item);
                Text(item, "plugin", entry.plugin);
                Text(item, "localId", entry.localId);
                item.SetMember("index", RE::Scaleform::GFx::Value(static_cast<double>(entry.index)));
                gameplay.PushBack(item);
            }
            params.ret->SetMember("gameplayOptions", gameplay);
            break;
        }
        case Function::DeleteProfile: {
            root->CreateObject(params.ret);
            ProfileStore::DeleteResult result;
            result.error = tr("profiles.notFound");
            if (params.argCount == 1 && params.args[0].IsString()) {
                result = ProfileStore::Delete(Paths::ProfilesDir(), ArgString(params, 0));
            }
            params.ret->SetMember("ok", RE::Scaleform::GFx::Value(result.ok));
            Text(*params.ret, "name", result.name);
            Text(*params.ret, "error", result.error);
            break;
        }
        case Function::GetGameplaySources: {
            root->CreateArray(params.ret);
            const auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) break;
            // Compiled plugin identities are fixed by the time this menu is registered.
            const auto append = [&](const auto& files, std::uint32_t mask, auto prefix) {
                for (const auto* file : files) {
                    if (!file || file->compileIndex == 0xFF) continue;
                    RE::Scaleform::GFx::Value source;
                    root->CreateObject(&source);
                    Text(source, "file", file->fileName);
                    source.SetMember("official", RE::Scaleform::GFx::Value(std::ranges::contains(kOfficialGameplaySources, FoldAscii(file->fileName))));
                    source.SetMember("mask", RE::Scaleform::GFx::Value(static_cast<double>(mask)));
                    source.SetMember("prefix", RE::Scaleform::GFx::Value(static_cast<double>(prefix(*file))));
                    source.SetMember("editable", RE::Scaleform::GFx::Value(true));
                    params.ret->PushBack(source);
                }
            };
            const auto& files = data->compiledFileCollection;
            append(files.files, 0xFF000000u, [](const RE::TESFile& file) { return std::uint32_t(file.compileIndex) << 24; });
            append(files.mediumFiles, 0xFFFF0000u, [](const RE::TESFile& file) { return 0xFD000000u | (std::uint32_t(file.fileIndex.mediumIndex) << 16); });
            append(files.smallFiles, 0xFFFFF000u, [](const RE::TESFile& file) { return 0xFE000000u | (std::uint32_t(file.fileIndex.smallIndex) << 12); });
            break;
        }
        case Function::GetRows: {
            root->CreateArray(params.ret);
            const auto section = ArgString(params, 0);
            const bool launchersOnly = section == "launchers";
            const auto settings = SettingsService::Get().Snapshot();
            std::vector<const ModSchema*> schemas;
            std::unordered_map<std::string_view, const ModSchema*> byId;
            schemas.reserve(settings->size());
            byId.reserve(settings->size());
            for (const auto& mod : *settings) {
                schemas.push_back(mod.schema.get());
                byId.emplace(mod.schema->id, mod.schema.get());
            }
            // Fields shared by setting, action, and hotkey rows. The page is where the row is shown;
            // the mod is who owns it, which every read, write and reset still goes through.
            const auto modRow = [root](const ModSchema& schema, const SettingsGroup& group, const PageGroup& heading,
                                       const std::string& key, const std::string& title) {
                RE::Scaleform::GFx::Value row;
                root->CreateObject(&row);
                Text(row, "mod", schema.id);
                Text(row, "modTitle", schema.title);
                Text(row, "modDescription", schema.description);
                Text(row, "page", heading.page->id);
                Text(row, "pageTitle", heading.page->title);
                Text(row, "group", group.id);
                Text(row, "groupTitle", heading.label);
                Text(row, "groupSource", heading.source);
                Text(row, "key", key);
                Text(row, "title", title);
                return row;
            };
            const auto headings = launchersOnly ? std::vector<PageGroup>{} : BuildPageGroups(schemas);
            for (const auto& heading : headings) {
                for (const auto& contribution : heading.contributions) {
                    const auto& mod = (*settings)[contribution.modIndex];
                    const auto& schema = *mod.schema;
                    const auto& values = *mod.values;
                    const auto& group = *contribution.group;
                    for (const auto& control : group.controls) {
                        if (const auto* action = std::get_if<ActionDefinition>(&control)) {
                            auto row = modRow(schema, group, heading, action->id, action->label);
                            Text(row, "type", "action");
                            Text(row, "hint", action->hint);
                            Text(row, "confirmation", action->confirmation);
                            const auto button = action->button.empty() ? tr("actions.stateRun") : action->button;
                            // A preview registered against an action opens only on activation.
                            // Focusing a maintenance action must never start its work.
                            if (action->confirmation.empty() && PlayerPreview::Find(schema.id, action->id)) {
                                row.SetMember("playerView", RE::Scaleform::GFx::Value(true));
                                row.SetMember("panelOnly", RE::Scaleform::GFx::Value(true));
                                row.SetMember("editable", RE::Scaleform::GFx::Value(true));
                                Text(row, "actionStatus", "ready");
                                Text(row, "actionState", button);
                            } else {
                                FillActionState(row, ActionService::Get().Status(schema.id, action->id));
                            }
                            Text(row, "button", button);
                            params.ret->PushBack(row);
                            continue;
                        }
                        const auto& setting = std::get<SettingDefinition>(control);
                        const auto value = values.find(setting.key);
                        if (value == values.end()) continue;
                        auto row = modRow(schema, group, heading, setting.key, setting.label);
                        if (const auto* preview = PlayerPreview::Find(schema.id, setting.key)) {
                            if (preview->folded) continue;
                            row.SetMember("playerView", RE::Scaleform::GFx::Value(true));
                            if (!preview->title.empty()) {
                                Text(row, "title", preview->title);
                                Text(row, "type", "action");
                                Text(row, "hint", preview->hint);
                                Text(row, "button", tr("preview.openPanel"));
                                Text(row, "actionState", tr("preview.openPanel"));
                                Text(row, "actionStatus", "ready");
                                row.SetMember("editable", RE::Scaleform::GFx::Value(true));
                                params.ret->PushBack(row);
                                continue;
                            }
                        }
                        Text(row, "hint", setting.hint);
                        const auto setPreview = [root](RE::Scaleform::GFx::Value& target, const char* name, std::span<const PreviewImage> images) {
                            if (images.empty()) return;
                            if (images.size() == 1 && images[0].label.empty()) {
                                Text(target, name, images[0].path);
                                return;
                            }
                            RE::Scaleform::GFx::Value list;
                            root->CreateArray(&list);
                            for (const auto& image : images) {
                                RE::Scaleform::GFx::Value item;
                                root->CreateObject(&item);
                                Text(item, "path", image.path);
                                if (!image.label.empty()) Text(item, "label", image.label);
                                list.PushBack(item);
                            }
                            target.SetMember(name, list);
                        };
                        VisitSettingRow(setting, value->second,
                            [&](const char* name, RowValue field) {
                                std::visit([&](const auto& content) {
                                    row.SetMember(name, RE::Scaleform::GFx::Value(content));
                                }, field);
                            },
                            [&](std::span<const EnumOption> optionList) {
                                RE::Scaleform::GFx::Value options;
                                root->CreateArray(&options);
                                for (const auto& option : optionList) {
                                    RE::Scaleform::GFx::Value choice;
                                    root->CreateObject(&choice);
                                    Text(choice, "value", option.value);
                                    Text(choice, "label", option.label);
                                    setPreview(choice, "preview", option.preview);
                                    options.PushBack(choice);
                                }
                                row.SetMember("options", options);
                            },
                            [&](const char* name, std::span<const PreviewImage> images) {
                                setPreview(row, name, images);
                            });
                        if (const auto* binding = std::get_if<KeyDefinition>(&setting.definition)) {
                            if (!binding->contextualAction.empty()) {
                                row.SetMember("contextEnabled", RE::Scaleform::GFx::Value(ContextHotkeys::Get().IsEnabled(schema.id, binding->contextualAction)));
                            }
                            Text(row, "valueName", KeyName(std::get<KeyBinding>(value->second).keyCode));
                            Text(row, "defaultName", KeyName(binding->defaultValue.keyCode));
                        }
                        params.ret->PushBack(row);
                    }
                    for (const auto& hotkey : schema.hotkeys) {
                        if (!hotkey.bindingKey.empty() || hotkey.group != group.id) continue;
                        const auto event = NativeHotkeys::EventName(schema.id, hotkey.id);
                        auto row = modRow(schema, group, heading, hotkey.id, hotkey.label);
                        Text(row, "action", event);
                        row.SetMember("registered", RE::Scaleform::GFx::Value(NativeHotkeys::FindAction(event) != nullptr));
                        Text(row, "type", "hotkey");
                        Text(row, "hint", tr("bindings.editHint"));
                        Text(row, "defaultName", hotkey.defaultKey.value_or(tr("values.unboundTitle")));
                        // Current bindings arrive through vanilla ControlBindingsData in the movie.
                        params.ret->PushBack(row);
                    }
                }
            }
            for (const auto& destination : LauncherService::Get().Snapshot()) {
                const auto owner = byId.find(destination.mod);
                if (owner != byId.end() && owner->second->hidden) continue;
                RE::Scaleform::GFx::Value row;
                root->CreateObject(&row);
                Text(row, "mod", destination.mod);
                Text(row, "modTitle", destination.modTitle);
                // An extension's interfaces open from the page its settings joined.
                const auto page = owner != byId.end() ? byId.find(owner->second->page) : byId.end();
                Text(row, "page", page != byId.end() ? page->second->id : destination.mod);
                Text(row, "pageTitle", page != byId.end() ? page->second->title : destination.modTitle);
                Text(row, "key", destination.id);
                Text(row, "title", destination.title);
                Text(row, "type", "launcher");
                row.SetMember("recentOrder", RE::Scaleform::GFx::Value(static_cast<double>(destination.recentOrder)));
                const bool registered = MenuRegistered(destination);
                const bool available = destination.available && registered;
                Text(row, "hint", destination.description);
                Text(row, "message", !registered ? "The owning mod has not registered this menu." : destination.reason);
                row.SetMember("editable", RE::Scaleform::GFx::Value(available));
                params.ret->PushBack(row);
            }
            break;
        }
        case Function::Reset:
        case Function::SetBool:
        case Function::SetInt:
        case Function::SetFloat:
        case Function::SetEnum:
        case Function::SetString:
        case Function::SetKey: {
            auto result = SettingsError::InvalidArgument;
            const auto expectedArgs = function == Function::Reset ? 2u : function == Function::SetString ? 4u : 3u;
            if (params.argCount == expectedArgs && params.args[0].IsString() && params.args[1].IsString()) {
                if (function == Function::Reset) {
                    result = SettingsService::Get().Reset(ArgString(params, 0), ArgString(params, 1));
                } else if (function == Function::SetBool && params.args[2].IsBoolean()) {
                    result = Runtime::SetValue(ArgString(params, 0), ArgString(params, 1), params.args[2].GetBoolean());
                } else if (function == Function::SetInt && params.args[2].IsString()) {
                    if (const auto value = ParseInteger(ArgString(params, 2))) {
                        result = Runtime::SetValue(ArgString(params, 0), ArgString(params, 1), *value);
                    }
                } else if (function == Function::SetFloat) {
                    if (const auto value = ArgNumber(params.args[2])) {
                        result = Runtime::SetValue(ArgString(params, 0), ArgString(params, 1), *value);
                    }
                } else if (function == Function::SetEnum && params.args[2].IsString()) {
                    result = Runtime::SetValue(ArgString(params, 0), ArgString(params, 1), EnumValue{ ArgString(params, 2) });
                } else if (function == Function::SetString && params.args[2].IsString() && params.args[3].IsNumber()) {
                    // GFx exposes a C string. The movie also supplies its UTF-8 byte count so embedded NUL cannot turn a rejected draft into a prefix.
                    auto text = ArgString(params, 2);
                    if (params.args[3].GetNumber() == static_cast<double>(text.size())) {
                        result = Runtime::SetValue(ArgString(params, 0), ArgString(params, 1), std::move(text));
                    }
                } else if (function == Function::SetKey && params.args[2].IsNumber()) {
                    const auto code = params.args[2].GetNumber();
                    if (std::isfinite(code) && code == std::floor(code) && code >= 0 && code <= KeyBinding::Unbound) {
                        result = Runtime::SetValue(ArgString(params, 0), ArgString(params, 1), KeyBinding{ static_cast<std::uint32_t>(code) });
                    }
                }
            }
            root->CreateObject(params.ret);
            const bool ok = result == SettingsError::None;
            params.ret->SetMember("ok", RE::Scaleform::GFx::Value(ok));
            // Detailed file errors go to the log. The player gets an actionable message.
            Text(*params.ret, "error", ok ? "" : tr("errors.save"));
            break;
        }
        }
    }

    bool OSFSettingsMenu::WantsMovieEventForward(const RE::InputEvent* event)
    {
        if (!event) return false;
        if (event->eventType == RE::InputEvent::EventType::kChar) return m_textInputActive;
        if (m_textInputActive && event->eventType == RE::InputEvent::EventType::kButton && event->deviceType == RE::InputEvent::DeviceType::kKeyboard) {
            // Native movie forwarding synthesizes Enter for the underlying gameplay Activate action even when the text context disables it.
            const auto* button = static_cast<const RE::ButtonEvent*>(event);
            if (button->disabled && button->strUserEvent == "Activate") return false;
        }
        return RE::GameMenuBase::WantsMovieEventForward(event);
    }

    bool OSFSettingsMenu::ShouldHandleEvent(const RE::InputEvent* event)
    {
        if (event && m_preview.ObserveInput(*event)) return false;
        const auto bindingInput = m_bindingEditor.ProcessInput(event);
        if (bindingInput == NativeBindingEditor::InputResult::Cancelled) menuObj.Invoke("onNativeBindingCancelled");
        if (bindingInput != NativeBindingEditor::InputResult::Unhandled) return false;
        if (const auto input = CaptureInput(event); input && m_capture.ShouldConsume(input->first, input->second)) return true;
        return RE::GameMenuBase::ShouldHandleEvent(event);
    }

    // Keyboard idCode is a Win32 virtual-key code, passed through without scan-code conversion.
    void OSFSettingsMenu::OnButtonEvent(const RE::ButtonEvent* event)
    {
        TestHarness::ObserveInput(event, false);
        if (const auto input = CaptureInput(event); input && m_capture.Handle(input->first, input->second, event->value > 0, event->heldDownSecs > 0)) return;
        RE::GameMenuBase::OnButtonEvent(event);
    }

    void OSFSettingsMenu::OnRemovedFromMenuStack()
    {
        m_preview.Close(*this);
        if (m_currentPage) LauncherService::Get().RecordPage(RememberLastPage() ? *m_currentPage : MenuPage{});
        REX::INFO("LaunchTrace: Settings removed from menu stack (request={}, handoff={})", m_launch ? m_launch->requestId : 0, m_launch && m_launch->closing);
        ++*m_textRequests;
        m_textInputActive = false;
        m_bindings->Invalidate();
        m_bindingEditor.End(true);
        m_capture.ResetForMenuClose();
        RE::GameMenuBase::OnRemovedFromMenuStack();
        auto* ui = RE::UI::GetSingleton();
        if (!m_launch) return;
        if (!m_launch->closing || !ui || ui->IsMenuOpen("MainMenu") || ui->IsMenuOpen("LoadingMenu")) {
            AbandonLaunch();
            return;
        }
        auto launch = std::exchange(m_launch, std::nullopt);
        LauncherService::Get().EndOpen(launch->requestId);
        const auto& destination = launch->destination;
        if (launch->afterClose) {
            // Queue only: the provider consumes this after the native message pump,
            // including CursorMenu hides produced by Settings/Pause removal.
            launch->afterClose(destination.mod, destination.id, launch->requestId);
            LauncherService::Get().RecordOpened(destination.mod, destination.id);
        } else if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
            queue->AddMessage(RE::BSFixedString(destination.menu.c_str()), RE::UI_MESSAGE_TYPE::kShow);
            LauncherService::Get().RecordOpened(destination.mod, destination.id);
        }
    }

    RE::Scaleform::Ptr<RE::IMenu> OSFSettingsMenu::Create()
    {
        return RE::Scaleform::Ptr<RE::IMenu>{ new OSFSettingsMenu() };
    }

    bool OSFSettingsMenu::Register()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui) {
            return false;
        }
        const RE::BSFixedString name(MENU_NAME.data());
        if (!ui->IsMenuRegistered(name)) {
            ui->RegisterMenu(MENU_NAME.data(), &Create, true);
        }
        const bool registered = ui->IsMenuRegistered(name);
        TestHarness::RegisterMenuObserver(*ui, registered);
        return registered;
    }

    void OSFSettingsMenu::Open() 
    { 
        if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
            queue->AddMessage(RE::BSFixedString(MENU_NAME.data()), RE::UI_MESSAGE_TYPE::kShow); 
        }
    }

    void OSFSettingsMenu::Close()
    {
        if (m_launch && !m_launch->closing) {
            AbandonLaunch();
            CloseWithPause();
            return;
        }
        if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
            queue->AddMessage(RE::BSFixedString(MENU_NAME.data()), RE::UI_MESSAGE_TYPE::kHide);
        }
    }

    void OSFSettingsMenu::AbandonLaunch()
    {
        auto launch = std::exchange(m_launch, std::nullopt);
        if (!launch || !launch->requestId) return;
        LauncherService::Get().EndOpen(launch->requestId);
        const auto& target = launch->destination;
        REX::INFO("LaunchTrace: open abandoned request={} view='{}/{}'", launch->requestId, target.mod, target.id);
    }

    void OSFSettingsMenu::CommitLaunch()
    {
        m_launch->closing = true;
        CloseWithPause();
    }

    void OSFSettingsMenu::CloseWithPause()
    {
        auto* ui = RE::UI::GetSingleton();
        auto* queue = RE::UIMessageQueue::GetSingleton();
        REX::INFO("LaunchTrace: requesting Settings close (PauseMenu={})", ui && ui->IsMenuOpen("PauseMenu"));
        if (ui && queue && ui->IsMenuOpen("PauseMenu")) {
            queue->AddMessage(RE::BSFixedString("PauseMenu"), RE::UI_MESSAGE_TYPE::kHide);
        }
        Close();
    }

}
