# Hotkeys

Add a top-level `hotkeys` object keyed by hotkey ID to your [schema](SETTINGS.md), `schemas/mymod.json`:

```json
{
  "title": "My mod",
  "groups": {},
  "hotkeys": {
    "toggle": { "label": "Toggle feature", "default": "F6" }
  }
}
```

Players rebind these actions in OSF Settings or vanilla Controls. Starfield saves bindings in `ControlMap_Custom.txt`; they are separate from ordinary settings values. Schema changes require restarting the game.

- Each object key is a nonempty hotkey ID; `label` is required. IDs use ASCII letters, digits, `_`, or `-` and must be unique within the mod, ignoring case. API calls use exact casing. Do not include an `id` field inside the declaration.
- Hotkeys appear in authored order within their group. Omit `hotkeys` or use `{}` when there are none.
- Omit `default` to start unbound. Defaults are keyboard key names, matched without case sensitivity.
- Optional `group` names an existing schema group. Otherwise the hotkey follows the first group's settings, or appears in General when `groups` is empty.

To migrate an existing array, move each declaration's `id` to its object key and remove the inner `id` field. The array form is no longer accepted.

## C++ callbacks

For a C++ callback, register once after [client initialization](SETTINGS.md#c-integration) at SFSE `kPostLoad`:

```cpp
void OnHotkey(const char* mod, const char* id, void* context) noexcept;
auto status = settings.RegisterHotkey("mymod", "toggle", OnHotkey, nullptr);
```

See the [C++ example](../examples/hotkeys/main.cpp) and its [schema](../examples/hotkeys/osfsettings-hotkeys-example.json).

## Papyrus callbacks

Register a bound quest/reference/alias from initialization and after each load, following the [Papyrus settings lifecycle](SETTINGS.md#papyrus-integration):

```papyrus
Bool registered = OSFSettings.RegisterHotkey(Self, "mymod", "toggle")

Function OnOSFHotkey(String modId, String hotkeyId)
    ; Run your action once per accepted key-down.
EndFunction
```

Global scripts use `RegisterHotkeyStatic("MyScript", "mymod", "toggle")` with the same callback marked `Global`.

See the [instance](../examples/papyrus/OSFSettingsExample.psc) and [Global](../examples/papyrus/OSFSettingsExampleGlobal.psc) examples.

## Open a native menu

To open a native menu instead, add `"menu": "MyModMenu"` to the declaration. Your plugin must register that name with `RE::UI::RegisterMenu`. Menu hotkeys cannot also register callbacks.

The menu must support a plain `kShow` message without additional initialization data. Use a callback with the destination owner's opening API otherwise; do not assume a registered built-in menu such as Inventory supports a generic open.

## Contextual actions

Use a contextual action when a key should keep its ordinary gameplay behavior until your mod needs it. For example, Space can advance a scene while the player has permission to advance. Once the scene ends, Space can jump again.

```json
{
  "schemaVersion": 1,
  "contextualHotkeys": { "advance": { "key": "keys.advance", "context": "Scene playback" } },
  "groups": {
    "Playback": [
      { "key": "keys.advance", "type": "key", "label": "Advance", "default": 32, "allowUnbound": true }
    ]
  }
}
```

Players see one **Advance** row in **Keybindings**, with **Primary** and **Alternate** slots for the current device. Selecting a slot lets the player rebind, clear an optional assignment, or reset that slot to its default. Both slots invoke the same action ID, `advance`. While a controller slot waits for input, every controller button (B included) is bound when pressed. Only Escape on the keyboard cancels.

Use a short player-facing context name such as **Scene playback**. It appears beside the mod name and can be searched. The details show whether the owner currently enables the action. Translate the name with `settings["keys.advance"].context` in the mod's catalog. The shorthand `"advance": "keys.advance"` still works and displays **Contextual**.

Keyboard/mouse assignments use `keys.advance` and `keys.advance.alternate`. Each has its own controller setting with the suffix `.gamepad`. Generated slots start unbound. A schema that already uses the generated alternate name for another setting fails to load: rename that setting, or declare the slot yourself with `alternateOf`.

To supply an alternate default or retain players' existing assignments, declare a separate key setting with the desired default and point its declaration at the primary action, for example `"oldAdvanceAlt": {"key":"keys.oldAdvanceAlt","alternateOf":"advance"}`. This uses `keys.oldAdvanceAlt` and `keys.oldAdvanceAlt.gamepad` for the alternate slots. Register and enable the primary action once.

To give an action a controller default, use an object such as `"freecam": {"key":"keys.freecam","gamepadDefault":128}`. The number is the native controller button mask (128 is right-stick click). Omitting it starts the controller assignment unbound. On a key setting with `"allowMouse":true`, the keyboard/mouse slot also accepts the five mouse buttons. Their stored codes are 1 (left), 2 (right), 4 (middle), 5 (X1), and 6 (X2).

Register a callback with `RegisterHotkey`, or use `RegisterHotkeyStatic` from Papyrus. Then call `OSFSettings.SetContextHotkeyEnabled("yourMod", "advance", true)` when the player can act, and pass `false` when permission ends. Native clients can resolve the optional `OSFSettings_SetContextHotkeyEnabledV1` export using the signature in `sdk/OSFSettings_ContextHotkeys.h`. Activation starts off and clears on world replacement. Re-establish the applicable context after loading.

A fresh press with a single active action and a registered listener fires once. Settings claims its repeats and release through deactivation. Multiple active contextual actions on the same button leave the press to gameplay. Input capture and paused gameplay take precedence over new presses.

## Block hotkeys while capturing input

For a custom view that captures input, acquire a block before granting focus:

```cpp
OSFSettings::API::HotkeyBlock block{};
auto status = settings.AcquireHotkeyBlock(&block);
// Grant focus only on Ok. After revoking focus, including cancellation/cleanup:
// settings.ReleaseHotkeyBlock(block);
```

Call `ReleaseHotkeyBlock(block)` for every acquired token. All blocks must be released before new presses can activate.
