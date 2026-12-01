#pragma once

namespace RE { class UI; }

namespace OSFSettings::HotkeyInput
{
    bool BlockingMenuOpen(const RE::UI& ui);
    bool InstallContextTranslation();
    bool Install(); // Called once from Plugin::OnLoad, before MenuControls exists.
}
