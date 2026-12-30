OSF Settings 1.5.0 - Native MCM and Keybindings

Requirements: Starfield 1.16.244.0 (Steam), matching SFSE, and Address Library
for SFSE Plugins with the 1.16.244.0 database (v21). OSF UI and WebView2 are
not required by OSF Settings. Other game versions are not verified.

Install this ZIP with MO2 or Vortex and enable it. Its root is the game's Data
directory: SFSE, Interface and Scripts belong directly under Data.
Launch through SFSE, load a save, then choose MOD SETTINGS in Pause.
The opening key defaults to F10. Rebind it in the KEYBINDINGS tab; saved custom
bindings take precedence over the default.
Regular mod hotkeys now work when a scene locks movement. Paused menus,
text entry and explicit hotkey blocks still suppress them. Mods must opt in
to receiving hotkeys during dialogue.
Mod Settings opens on Home by default. Enable Remember last page under
OSF Settings > General to return to your last page and section.
On the KEYBINDINGS page, choose All Mods in the source filter to see bindings
from every mod together.
When binding a controller button, any button you press (including B) is
assigned. Press Escape on the keyboard to cancel instead.
No ESM/ESP activation is required for the framework itself.

OSF follows the game's language at startup. English and Japanese are included.
Separate translation mods can provide UTF-8 JSON catalogs in
SFSE/Plugins/OSF/Settings/translations/<language>/<modId>.json without changing a mod's
schema. Restart after changing language or installing translations. The same files
can translate notifications and prompts of mods that support it. The source
repository's docs/LOCALIZATION.md describes the format and fallback rules.

The menu includes Default (the original OSF Settings colors), Light (cream and teal),
and Solar (dark green, gold, and orange). Open MOD SETTINGS > OSF Settings >
Appearance > Theme to switch. Additional theme packs place loose JSON files
under SFSE/Plugins/OSF/Settings/themes. Restart Starfield after installing a pack.
Choosing a palette repaints the menu immediately. Reset
restores Default. The selected ID is saved in preferences/appearance.json under
the Settings folder in Documents. A missing pack uses Default until it returns.

HOME lists supporting mods. Settings save automatically; individual reset
restores the mod author's default. Text drafts save with Enter/SAVE and can be
cancelled. A setting marked as requiring a restart takes effect when its owning
mod applies it after restarting Starfield.
To type an exact number, select a slider and press the Enter Value button
(R on keyboard) or click its value. Enter saves; Escape cancels.
Some settings show preview images; press the Enlarge Preview button or click
the image to compare choices full size. Split View (Y on controller, V on
keyboard) shows two choices side by side; drag the divider or use Left/Right.

PROFILES saves the current mod settings and base-game Gameplay Options under a
name. Loading a profile applies its saved values; values it does not contain stay
unchanged. Profiles are stored in the profiles folder next to your settings.

Add-ons can contribute controls to another mod's page; the details identify
their source. Optional integrations can hide their controls while their host
is absent, keeping saved values. Mods can also hide or disable controls based
on other settings; disabled rows stay selectable and explain what is needed to
enable them. A mod's interface launchers also appear on its settings page above
the settings groups.

The Starfield entry contains Gameplay Options from the base game and official
content, using the game's own values and saves. Third-party Gameplay Options
appear under their respective mods.

KEYBINDINGS searches native MainGameplay keyboard/mouse actions and registered
mod hotkeys, with primary/alternate slots.
It cannot discover every mod's privately implemented hotkeys. MOD ISSUES shows
settings files that failed to load, declared missing/outdated dependencies,
and reports supplied by supporting mods. Dependency details show the required
version and can open a Nexus page when the provider supplies its ID. Loaded OSF UI
and OSF Animation releases are checked directly; other checks rely on
participating mods' metadata. An empty page is not a health check of every
installed mod. Physical controller
operation remains unverified, and text entry requires a keyboard.
Recovery after a save fails partway through loading has not been verified.

Settings persist in Documents/My Games/Starfield/OSF/Settings, shared
across saves, mod-manager profiles and game installations using that Documents
folder. Launcher history is stored in the same folder in internal.json.
Documents follows the Windows location, including OneDrive redirection.
Native hotkeys use Starfield's Controls storage separately. Keep both when
upgrading. Schemas and translations remain in Data.
Do not delete the shared OSF directory; other mods may own files there.

OSF Settings owns configuration, keybindings and shared issue reporting.
OSF UI is a separate framework for custom web interfaces. Existing OSF UI or
historical Settings integrations are not automatically compatible with this
SDK; follow the requirements of each consumer mod. Do not install two providers
of OSFSettings.dll together.

If the menu is missing, confirm SFSE loaded OSFSettings.dll and the matching
Address Library is installed. Check for conflicting older copies of the DLL
or menu SWFs. Mod pages require schemas and an integration supplied by the mod.
For a report, include the game/SFSE/mod versions, reproduction steps and the
OSF Settings/SFSE logs under Documents/My Games/Starfield/SFSE/Logs.
If another program has OSF Settings.log open, check OSF Settings (2).log
or OSF Settings (3).log for the latest session.

Source and mod author guide:
https://github.com/ozooma10/osf-settings

This archive contains a production build. Acceptance fixtures, sample mods,
debug symbols and personal settings are excluded. The ZIP archive comment
contains the license and exception texts for OSF Settings and its libraries.
