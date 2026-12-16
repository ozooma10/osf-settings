#pragma once

namespace OSFSettings::HotkeyInput
{
    bool GameplayInputAllowed();
    bool DialogueInputAllowed();
    bool InstallContextTranslation();
    bool Install(); // Called once from Plugin::OnLoad, before MenuControls exists.
}
