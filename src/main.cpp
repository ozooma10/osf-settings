#include "Core/Plugin.h"
#include "Menu/PlayerPreview.h"

SFSE_PLUGIN_PRELOAD(const SFSE::PreLoadInterface* a_sfse)
{
	SFSE::Init(a_sfse, { .logLevel = REX::ELogLevel::Debug, .logRotate = 1, .hook = false });
	return true;
}

SFSE_PLUGIN_LOAD(const SFSE::LoadInterface* a_sfse)
{
	SFSE::Init(a_sfse, { .trampoline = true, .trampolineSize = 512, .hook = false });
	OSFSettings::PlayerPreview::EnableForRuntime(a_sfse->RuntimeVersion());
	return OSFSettings::Plugin::OnLoad();
}
