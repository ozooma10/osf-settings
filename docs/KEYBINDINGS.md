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

## Contextual actions

Use a contextual action when a key should keep its ordinary gameplay behavior until your mod needs it. For example, Space can advance a scene while the player has permission to advance. Once the scene ends, Space can jump again.

Declare it like any other hotkey and add a `context`:

```json
{
  "schemaVersion": 1,
  "groups": {},
  "hotkeys": {
    "advance": { "label": "Advance", "default": "Space", "gamepadDefault": "A", "context": "Scene playback" }
  }
}
```

- `context` is a short player-facing name for when the action applies, such as **Scene playback**. It appears beside the mod name and can be searched, and the details show whether your mod currently enables the action. Translate it with `hotkeys.advance.context` in the mod's catalog, next to `hotkeys.advance.label`.
- `default` is a keyboard key name, as for other hotkeys. Add `"allowMouse": true` to let the keyboard slots also take `Mouse1` (left), `Mouse2` (right), `Mouse3` (middle), `Mouse4` or `Mouse5`.
- `gamepadDefault` is a controller button: `A`, `B`, `X`, `Y`, `L1`, `R1`, `L2`, `R2`, `L3`, `R3`, `Start`, `Select`, `DPad_Up`, `DPad_Down`, `DPad_Left` or `DPad_Right`. Omit it, or `default`, to start that device unbound.
- A contextual hotkey cannot also have a `menu`.

OSF Settings stores the assignments as your mod's settings `hotkey.advance` and `hotkey.advance.alternate`, each with a `.gamepad` counterpart for the controller. A schema whose own settings already use one of these names fails to load; rename that setting.

To keep assignments players already saved in an existing key setting, name it with `key`, for example `"key": "keys.advance"`. That setting then holds the primary keyboard/mouse slot and supplies the default, `allowMouse` and group, so leave those off the hotkey. `alternateKey` does the same for the alternate slot. The controller slots add `.gamepad` to these names.

Register a callback with `RegisterHotkey`, or use `RegisterHotkeyStatic` from Papyrus. Then turn the action on when the player can act, and off when permission ends:

```cpp
settings.SetContextHotkeyEnabled("yourMod", "advance", true);  // C++ client
```

```papyrus
OSFSettings.SetContextHotkeyEnabled("yourMod", "advance", true)
```

Activation starts off and clears on world replacement. Re-establish the applicable context after loading. The C++ call needs OSF Settings 1.2.0 (API 1.1); with an older OSF Settings, or if the input hook doesn't support the game version, it returns `Unavailable`.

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
