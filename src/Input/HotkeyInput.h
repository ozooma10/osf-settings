#pragma once

namespace OSFSettings::HotkeyInput
{
    bool GameplayInputAllowed();
    bool DialogueMenuOpen();
    bool InstallContextTranslation();
    bool Install(); // Called once from Plugin::OnLoad, before MenuControls exists.
}
