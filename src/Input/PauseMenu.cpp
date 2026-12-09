#include "Input/PauseMenu.h"
#include "Menu/OSFSettingsMenu.h"
#include "Settings/Localization.h"


#include "RE/B/BSFixedString.h"
#include "RE/E/Events.h"
#include "REL/FHookStore.h"
#include "REL/THook.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace OSFSettings
{
	namespace
	{
		constexpr std::ptrdiff_t kQuitCallOffset = 0x48D;
		constexpr std::uint32_t  kActionID = 101;

		using QueueActionHook = REL::THook<void(void*, const RE::BSFixedStringCS*, std::uint32_t, const RE::BSFixedStringCS*, bool)>;
		std::optional<QueueActionHook>& QueueActionHookSlot()
		{
			(void)REL::FHookStore::GetSingleton();
			static std::optional<QueueActionHook> hook;
			return hook;
		}
		std::atomic_bool g_registered{};

		void HookedQueueAction(void* a_model, const RE::BSFixedStringCS* a_label, std::uint32_t a_actionType, const RE::BSFixedStringCS* a_confirmText, bool a_disabled)
		{
			auto& hook = QueueActionHookSlot();
			(*hook)(a_model, a_label, a_actionType, a_confirmText, a_disabled);
			if (!g_registered.load(std::memory_order_acquire)) {return;}

			// leaked: the engine can touch these strings after static teardown
			static const auto* label = new RE::BSFixedStringCS{ tr("menu.title").c_str() };
			static const auto* confirm = new RE::BSFixedStringCS{ "" };
			(*hook)(a_model, label, kActionID, confirm, false);
		}

		class ActionSink final : public RE::BSTEventSink<RE::PauseMenu_StartAction>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::PauseMenu_StartAction& a_event, RE::BSTEventSource<RE::PauseMenu_StartAction>*) override
			{
				if (a_event.GetActionType() != kActionID) {
					return RE::BSEventNotifyControl::kContinue;
				}

				OSFSettingsMenu::Open();
				REX::INFO("PauseMenu: Mod Settings selected");
				return RE::BSEventNotifyControl::kStop;
			}
		};

		ActionSink* Sink()
		{
			static auto* sink = new ActionSink;
			return sink;
		}
	}

	bool PauseMenu::Install()
	{
		auto& hook = QueueActionHookSlot();
		if (hook) {
			return hook->GetEnabled();
		}

		hook.emplace("PauseMenu::QueueAction", RE::ID::PauseMenu::RebuildActionList, kQuitCallOffset, &HookedQueueAction);
		if (!hook->Init() || !hook->Enable()) {
			hook.reset();
			return false;
		}

		REX::INFO("PauseMenu: action-list hook installed");
		return true;
	}

	bool PauseMenu::RegisterSink()
	{
		if (g_registered.load(std::memory_order_acquire)) return true;
		const auto& hook = QueueActionHookSlot();
		if (!hook || !hook->GetEnabled()) return false;

		auto* eventSource = RE::PauseMenu_StartAction::GetEventSource();
		if (!eventSource) {
			REX::ERROR("PauseMenu: PauseMenu_StartAction event source is null; integration disabled");
			return false;
		}

		eventSource->RegisterSink(Sink());
		g_registered.store(true, std::memory_order_release);
		REX::INFO("PauseMenu: native integration armed (action {})", kActionID);
		return true;
	}
}
