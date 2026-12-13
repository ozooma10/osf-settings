#include "Harness/TestHarness.h"
#include "Acceptance.h"
#include "Menu/OSFSettingsMenu.h"
#include "RE/E/Events.h"
#include "RE/U/UI.h"
#include <limits>
#include <chrono>
#include <mutex>
#include <optional>

namespace OSFSettings::TestHarness
{
    namespace
    {
        // Keep the test callback separate from the production menu's function IDs.
        constexpr auto kSnapshotFunction = std::numeric_limits<std::uintptr_t>::max();

        constexpr auto kPreviewFunction = kSnapshotFunction - 1;
        struct PreviewStep
        {
            std::string action, mod, key, token;
            int index{};
            std::int64_t deadline{};
        };
        std::mutex previewLock;
        std::optional<PreviewStep> pending;
        auto NowMs()
        {
            using namespace std::chrono;
            return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        }

        class MenuObserver final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (std::string_view(event.menuName.c_str()) == OSFSettingsMenu::MENU_NAME) {
                    if (!event.opening) {
                        std::scoped_lock lock(previewLock);
                        pending.reset();
                    }
                    // The engine also emits an opening event after refused admission.
                    auto* ui = RE::UI::GetSingleton();
                    MenuState(event.opening && ui && ui->IsMenuOpen(event.menuName));
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void RegisterMenuObserver(RE::UI& ui, bool registered)
    {
        static bool observing{};
        if (registered && !observing) {
            ui.RegisterSink(new MenuObserver);
            RegisterAcceptanceEvents();
            observing = true;
        }
    }

    // Called on the harness game queue. Only the movie may consume the step.
    void QueuePreviewStep(const nlohmann::json& args)
    {
        PreviewStep step{ args.at("action").get<std::string>(), args.value("mod", ""), args.value("key", ""),
            args.at("token").get<std::string>(), args.value("index", 0), args.at("deadline").get<std::int64_t>() };
        const auto& action = step.action;
        if (action != "togglebool" && action != "editor" && action != "picker" && action != "tab" && action != "previous" &&
            action != "next" && action != "gridaction" && action != "choice" && action != "back" && action != "rotate" && action != "zoom")
            throw std::runtime_error("unknown-player-preview-step");
        if (step.token.empty() || step.token.size() > 64 || step.index < 0 || step.index >= 12 ||
            ((action == "editor" || action == "togglebool") && (step.mod.empty() || step.key.empty()))) throw std::runtime_error("invalid-preview-step");
        auto* ui = RE::UI::GetSingleton();
        if (!ui || !ui->IsMenuOpen("OSFSettingsMenu")) throw std::runtime_error("settings-menu-closed");
        std::scoped_lock lock(previewLock);
        const auto now = NowMs();
        if (step.deadline <= now || step.deadline > now + 10000) throw std::runtime_error("invalid-preview-deadline");
        if (pending && pending->deadline > now) throw std::runtime_error("preview-step-pending");
        pending = std::move(step);
    }

    void RegisterMenuFunctions(RE::GameMenuBase& menu)
    {
        menu.RegisterNativeFunction("testSnapshot", kSnapshotFunction);
        menu.RegisterNativeFunction("testPlayerPreview", kPreviewFunction);
    }

    bool HandleMenuCall(const RE::Scaleform::GFx::FunctionHandler::Params& params) noexcept
    {
        if (reinterpret_cast<std::uintptr_t>(params.userData) == kPreviewFunction) {
            using Value = RE::Scaleform::GFx::Value;
            std::optional<PreviewStep> step;
            {
                std::scoped_lock lock(previewLock);
                step.swap(pending);
            }
            if (!step || NowMs() >= step->deadline) { *params.ret = Value(false); return true; }
            params.movie->asMovieRoot->CreateObject(params.ret);
            params.ret->SetMember("action", Value(step->action.c_str()));
            params.ret->SetMember("mod", Value(step->mod.c_str()));
            params.ret->SetMember("key", Value(step->key.c_str()));
            params.ret->SetMember("token", Value(step->token.c_str()));
            params.ret->SetMember("index", Value(double(step->index)));
            return true;
        }
        if (reinterpret_cast<std::uintptr_t>(params.userData) != kSnapshotFunction) return false;
        if (params.argCount && (params.args[0].IsNumber() || params.args[0].IsInt() || params.args[0].IsUInt())) {
            const auto frame = params.args[0].IsInt() ? params.args[0].GetInt() :
                params.args[0].IsUInt() ? params.args[0].GetUInt() : params.args[0].GetNumber();
            ObserveUI(static_cast<std::uint64_t>(frame), params.argCount > 1 ? &params.args[1] : nullptr);
        }
        return true;
    }
}
