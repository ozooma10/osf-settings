#include "Core/Log.h"
#include "Core/Plugin.h"

SFSE_PLUGIN_PRELOAD(const SFSE::PreLoadInterface* a_sfse)
{
	SFSE::Init(a_sfse, { .log = false, .hook = false });
	OSFSettings::Log::Initialize();
	return true;
}

SFSE_PLUGIN_LOAD(const SFSE::LoadInterface* a_sfse)
{
	SFSE::Init(a_sfse, { .log = false, .trampoline = true, .trampolineSize = 512, .hook = false });
	OSFSettings::Log::Initialize();
	return OSFSettings::Plugin::OnLoad();
}
