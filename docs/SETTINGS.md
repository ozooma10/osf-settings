# Settings

Define settings and [action buttons](#action-buttons) in one JSON schema, then connect them to your mod through [C++](#c-integration) or [Papyrus](#papyrus-integration).

OSF Settings provides a centralized interface for users to view and edit those settings.

## Define your settings

Ship `Data/SFSE/Plugins/OSF/Settings/schemas/mymod.json` with your mod:

```json
{
  "$schema": "https://raw.githubusercontent.com/ozooma10/osf-settings/refs/heads/main/sdk/osf-settings.schema.json",
  "title": "My mod",
  "groups": {
    "General": [
      {
        "key": "enabled",
        "type": "bool",
        "label": "Enable feature",
        "default": true
      }
    ]
  }
}
```

The filename without `.json` is your mod ID: `mymod.json` gives `mymod`.
OSF builds your mod's configuration menu from this file. Schemas load at startup; restart Starfield after editing them.

Player values are saved separately for each mod in `<Documents>/My Games/Starfield/OSF/Settings/<modId>.json`. Documents is resolved through Windows, including redirected locations such as OneDrive. Values are shared across save games, mod-manager profiles, and game installations using that Documents folder. Launcher history and the optional last menu page are stored in the same folder in `internal.json`, so the mod id `internal` is reserved.

Ship just the schema file; OSF Settings manages your mod's values file.

A schema that fails to load is shown as an error in the menu's **Mod Issues** tab, and the details are written to `OSF Settings.log` under `Documents/My Games/Starfield/SFSE/Logs`. If another process holds that file open, the log goes to `OSF Settings (2).log` or `OSF Settings (3).log` instead.

Display text can be translated with separate [localization catalogs](LOCALIZATION.md) without modifying the schema. IDs and stored values remain unchanged.

### Schema fields and types

- The required root field is `groups`. `title` defaults to the mod ID; `description` is optional. `schemaVersion` is optional and must be `1` when present. `extends` puts the controls on [another mod's page](#extend-another-mods-page).
- The mod ID comes from the schema filename without `.json`.
- Mod IDs use 1–128 lowercase ASCII letters, digits, `.`, `_`, or `-`; `.` and `..` are invalid. Windows device names such as `con`, `nul`, `com1`, and `lpt1` are rejected, including names followed by an extension such as `nul.extra`.
- Group names become headings. Groups and their controls appear in authored order.
- Every setting needs `key`, `type`, and `default`. Keys must be nonempty and unique across the mod, ignoring ASCII case. API lookups use exact, case-sensitive keys.
- Optional `label` defaults to the key. `hint` adds help text.

| Type | Default example | Additional fields |
| --- | --- | --- |
| `bool` | `true` | None |
| `int` | `3` | Optional inclusive `min` / `max` |
| `float` | `0.75` | Optional inclusive `min` / `max`; positive `step` defaults to `0.1` |
| `enum` | `"normal"` | Required `options`: value-to-label object or string array |
| `string` | `"auto"` | `maxLength`: 1–4096 UTF-8 bytes; defaults to 256 |
| `key` | `"F4"` | `allowUnbound` defaults to true; C++ reads/writes keyboard VK codes |

Defaults must satisfy the setting's type and limits.

Float `step` controls the editor increment; writes need not be multiples of it. Bounded `int` and `float` settings offer both a slider and direct numeric entry (`X` or clicking the value); unbounded or wide-range numeric settings edit through direct numeric entry.

Enum option values are strings, unique ignoring ASCII case; the default and API values must match a value exactly. An empty string is allowed when explicitly declared as an option. Options appear in authored order. Use an object to give each value a display label:

```json
{
  "key": "mode",
  "type": "enum",
  "default": "normal",
  "options": {
    "quiet": "Quiet",
    "normal": "Normal",
    "verbose": "Verbose"
  }
}
```

When the labels are also the values, use a string array:

```json
"options": ["quiet", "normal", "verbose"]
```

Object labels must be strings; an empty label falls back to its value. Labels may repeat. Only values are saved, so changing labels or order preserves existing selections.

Strings are single-line UTF-8. Empty text is allowed; NUL, control characters, and line/paragraph separators are rejected. Limits count bytes, not characters. Values are preserved without trimming or truncation.

A `key` setting stores a value for your own input handler. Use [hotkeys](KEYBINDINGS.md) for OSF-dispatched actions. Key defaults accept recognized names or bindable VK integers. Unbinding and `"UNBOUND"` / `255` defaults are allowed unless `allowUnbound` is explicitly `false`. `allowMouse: true` also permits the five physical mouse buttons (`MOUSE1` through `MOUSE5`, VK `1, 2, 4, 5, 6`). [Runtime providers](PROVIDERS.md) can observe key settings without consuming input.

Add `"requires": "restart"` to show a restart notice. This is only a notice: values still save immediately, and your mod decides when to apply them.

### Conditional controls

Use `visibleWhen` to hide settings or action buttons that do not apply. Use `enabledWhen` to keep a control discoverable while preventing edits, resets or activation. A disabled row stays selectable. Its details show the optional `disabledHint` above the usual hint, with a localized unavailable message as the fallback. A control can use both rules.

For example, show the slider for a custom profile and explain how to unlock it if 360 movement is off.

```json
{
  "key": "customWalkSpeed",
  "type": "float",
  "label": "Walk speed",
  "default": 1.69,
  "min": 1.09,
  "max": 1.69,
  "step": 0.01,
  "visibleWhen": { "speedProfile": "custom" },
  "enabledWhen": { "directional": true },
  "disabledHint": "Turn on 360 movement to adjust walk speed."
}
```

`disabledHint` requires `enabledWhen` and accepts nonempty single-line UTF-8 up to 4096 bytes. It can be [translated](LOCALIZATION.md). A passing condition still respects read-only settings and unavailable or running actions.

#### Matching values

The same rules work in `visibleWhen`, `enabledWhen` and `groupVisibleWhen`. Use exact setting keys and stored values, including the original spelling of enum choices. Forward references work.

| Rule | When it matches |
| --- | --- |
| `{ "enabled": true, "mode": "advanced" }` | Both settings match. |
| `{ "mode": ["custom", "advanced"] }` | Either value matches the same setting. |
| `{ "mode": { "not": "vanilla" } }` | The value differs from `vanilla`. |
| `{ "mode": { "not": ["off", "vanilla"] } }` | Neither excluded value matches. |
| `{ "intensity": { "gt": 0 } }` | The number is greater than zero. |
| `{ "level": { "gte": 2, "lt": 5 } }` | The number is at least 2 and less than 5. |
| `{ "level": { "lte": 5 } }` | The number is at most 5. |

Use `gt`, `gte`, `lt` and `lte` with `int` or `float` settings. A matcher accepts at most one lower and one upper bound. Each value or threshold must satisfy the referenced setting's type and limits. Write integer thresholds without a decimal point or exponent. Comparisons preserve the full signed 64-bit integer range. Float equality is exact, so prefer bounds for thresholds.

For OR across different settings, put alternatives in `anyOf`. In this example, the feature must be enabled and either grass or plant reactions must be on.

```json
{
  "visibleWhen": {
    "enabled": true,
    "anyOf": [
      { "grass": true },
      { "plants": true }
    ]
  }
}
```

Each alternative is a conjunction and may include several keys. Use one nonempty `anyOf` per rule. Nested alternatives are unsupported. A scalar or list of scalars under the literal key `anyOf` still addresses a setting with that name.

#### Other mods and optional integrations

Use an array of explicit predicates to reference another schema. The following action requires a local toggle and OSF Locomotion's motion matching setting.

```json
{
  "type": "action",
  "id": "calibrate",
  "label": "Calibrate movement",
  "visibleWhen": [
    { "key": "integration", "equals": true },
    { "mod": "osf.locomotion", "key": "locomotion.motionMatching", "equals": true }
  ]
}
```

All predicates in an array must match. Each needs a `key` and exactly one of `equals`, `not`, `gt`, `gte`, `lt` or `lte`. Both `equals` and `not` accept a scalar or a nonempty list. An array can also be one branch of `anyOf`. Omit `mod` to reference your own schema. Dots in keys are literal. [Sharing a page](#extend-another-mods-page) leaves ownership unchanged.

OSF resolves references after loading schemas and again when a [runtime provider](PROVIDERS.md) registers, replaces its definitions or unregisters. The open menu reacts to value changes on other pages. If the other mod is missing or hidden, its key is missing or incompatible, or a cross-mod cycle occurs, the affected external predicate fails even for `not`. Other branches can still match. The schema stays loaded and `OSF Settings.log` records the problem. A reference adds no installation or minimum version requirement. Declare those separately in `dependencies`.

#### Whole groups

Add `groupVisibleWhen` beside `groups` at the schema root. Use the exact authored group name, including any `Tab - Section` suffix.

```json
{
  "groupVisibleWhen": {
    "Speeds": { "speedProfile": "custom" }
  },
  "groups": {
    "General": [
      { "key": "speedProfile", "type": "enum", "default": "matched", "options": ["matched", "custom"] },
      { "key": "allowReset", "type": "bool", "default": true }
    ],
    "Speeds": [
      { "key": "walk", "type": "float", "default": 1.69 },
      { "type": "action", "id": "reset", "label": "Reset speeds", "visibleWhen": { "allowReset": true } }
    ]
  }
}
```

The group rule and each control's own visibility rule must both pass. On a shared page the group rule applies only to the declaring mod's contribution. Empty headings and sidebar sections disappear. A group rule can hide hotkey rows or links on the mod page. Keybindings and gameplay bindings remain available independently.

#### Validation and saved values

- A referenced setting must itself be visible for the predicate to match, even under `not`. Hiding a parent therefore hides dependent descendants unless another OR branch matches. A visible, disabled setting still supplies its stored value.
- Only ordinary settings can supply values. Actions can use rules. Contextual hotkey slots cannot declare rules or serve as targets.
- Invalid local references, self-references, cycles across rules, unknown groups, duplicate fields and invalid operands reject the schema. Keep the switch for a group outside that group.
- Conditions affect the menu only. Hidden and disabled settings keep their values, participate in Profiles and remain readable and writable through the C++ and Papyrus APIs. Check gameplay and action eligibility in your mod.
- Schemas still use `schemaVersion` 1. Older releases may ignore new fields or reject unfamiliar `visibleWhen` forms. Declare a suitable OSF Settings dependency when relying on these features.

### Preview images

Any setting can declare optional `preview` images shown in the **Selected Setting** panel. Players can enlarge them (using the **Enlarge Preview** button or clicking the image) to inspect fine visual differences such as lighting or post-processing. When a setting has previews for two or more choices, the enlarged view also offers a **Split View** with a draggable slider to compare two choices directly side-by-side.

For `bool` and `enum` settings, `preview` can map each value to a single image path or an ordered list of up to 32 images (for showing multiple locations or scenes):

```json
{
  "key": "rtReflections",
  "type": "bool",
  "label": "Ray-traced reflections",
  "default": false,
  "preview": {
    "false": [
      { "path": "textures/mymod/na_reflections_off.dds", "label": "New Atlantis" },
      { "path": "textures/mymod/neon_reflections_off.dds", "label": "Neon" }
    ],
    "true": [
      { "path": "textures/mymod/na_reflections_on.dds", "label": "New Atlantis" },
      { "path": "textures/mymod/neon_reflections_on.dds", "label": "Neon" }
    ]
  }
},
{
  "key": "giQuality",
  "type": "enum",
  "label": "Global illumination quality",
  "default": "medium",
  "options": {
    "less": "Less",
    "medium": "Medium",
    "maximum": "Maximum"
  },
  "preview": {
    "less": "textures/mymod/gi_low.dds",
    "medium": "textures/mymod/gi_medium.dds",
    "maximum": "textures/mymod/gi_maximum.dds"
  }
}
```

Any setting type (`bool`, `int`, `float`, `enum`, `string`, `key`) also accepts a single path string or an array of paths / `{ "path", "label" }` objects for static preview images:

```json
"preview": "textures/mymod/exposure_guide.dds"
```

```json
"preview": [
  { "path": "textures/mymod/exposure_day.dds", "label": "Daytime" },
  "textures/mymod/exposure_night.dds"
]
```

- **Paths & packaging**: Relative to `Data/`, starting with `textures/` or `interface/` and ending in `.dds` (case-insensitive, max 256 bytes, forward slashes or backslashes). Ship preview `.dds` files as loose files under `Data/` or inside a **General (`GNRL`)** `.ba2` archive (such as `MyMod - Main.ba2`); `DX10` texture archives (`- Textures.ba2`) are not readable by Scaleform's file loader.
- **Per-value maps & multiple scenes**: On `bool`, keys must be `"false"` and/or `"true"`. On `enum`, keys must match declared option values exactly (case-sensitive). Each value accepts a single path string, a `{ "path", "label" }` object, or a non-empty array of up to 32 strings / `{ "path", "label" }` objects. Keep the same scene order across options so switching options or using Split View compares matching places. `label` is optional single-line UTF-8 within 256 bytes. Omitted values show no preview thumbnail. `type: "action"` does not support `preview`.
- **Comparison controls**: In the enlarged view, players can click choices (or use `Left` / `Right`), switch places with the scene bar (or `Up` / `Down`), and toggle **Split View** (`Y` / `V` or the **Split View** button) to drag the divider across two choices (or slide with `Left` / `Right` and change the left/right side with `[` / `]` or `LB` / `RB`).
- **DDS formats**: Starfield's Scaleform image reader supports legacy DDS (`DXT1`/BC1, `DXT3`/BC2, `DXT5`/BC3, uncompressed 32-bit RGBA / 24-bit RGB) and DX10-header **BC7**. Note that Starfield's UI DDS reader treats any `DX10` FourCC header unconditionally as BC7—if you export BC1/BC3/RGBA, use the legacy DDS header, or export BC7 (`BC7_UNORM` / `BC7_UNORM_SRGB`) with a DX10 header.
- **Sizing**: Images scale to fit cleanly with letterboxing. A 16:9 aspect ratio (for example `1280×720` or `1920×1080`) fills both the details thumbnail and the enlarged view cleanly, and matching aspect ratios align pixel-for-pixel in Split View.

## C++ integration

Add [OSFSettings.h](../sdk/OSFSettings.h) to your plugin's includes. Initialize the client at SFSE `kPostLoad` or later and check `IsReady()`. OSF Settings loads schemas and values and starts its services during its own plugin load callback. `kPostLoad` is the earliest point independent of plugin load order; `kPostPostLoad` is also valid but is not required. Game language has separate readiness: `GetLanguage()` can return `NotReady` until translation resources load.

```cpp
#include "OSFSettings.h"

OSFSettings::API::Client settings;

// In your kPostLoad handler:
if (settings.Init() && settings.IsReady()) {
    bool enabled = true;
    if (settings.GetBool("mymod", "enabled", &enabled) == OSFSettings::API::Status::Ok) {
        // Apply enabled to your mod.
    }
}
```

`Init()` returns false if a compatible OSF Settings API is unavailable.
Initialize before sharing the client across threads. This example reads once; subscribe as described below if your mod needs live changes.

| Read / write | C++ value |
| --- | --- |
| `GetBool` / `SetBool` | `bool` |
| `GetInt` / `SetInt` | `std::int64_t` |
| `GetFloat` / `SetFloat` | `double` |
| `GetEnum` / `SetEnum` | Option ID string |
| `GetString` / `SetString` | Free-form UTF-8 string |
| `GetKey` / `SetKey` | `std::uint32_t` keyboard VK code; `kUnboundKey` is 255 |

Scalar getters take an output pointer. Enum/string getters also accept an owning `std::string&`; setters accept strings directly. Getter/setter types must match exactly.

```cpp
auto status = settings.SetBool("mymod", "enabled", false);
status = settings.Reset("mymod", "enabled");
status = settings.ResetMod("mymod");
```

Check each returned `Status`. `Ok` means success, including an unchanged value; writes and resets are already saved. Failed writes preserve the previous value.
Common errors are `NotReady`, `UnknownMod`, `UnknownSetting`, `TypeMismatch`, `InvalidValue`, and `SaveFailed`. All statuses and raw buffer signatures are in [the header](../sdk/OSFSettings.h).

### Translate your own text

```cpp
std::string text = settings.Translate("mymod", "robbed", "Your attacker took {0} credits.", taken);
```

Returns your mod's text in the game's language, or the English text you pass. See [Localization](LOCALIZATION.md#your-mods-own-text).

### Watch for changes

Subscribe before your first read if the mod needs live updates:

```cpp
void OnChanged(const char* mod, const char* key, void* context) noexcept;
OSFSettings::API::Subscription token{};

auto status = settings.Subscribe("mymod", OnChanged, nullptr, &token);
// On success, read your initial values. Keep token for Unsubscribe(token).
```

- Implement `OnChanged` to reread current values. `key == nullptr` means refresh the whole mod (usually a settings reset).
- Callbacks run serially on an SFSE task, without a main-thread guarantee. Schedule engine/UI work in its required context.

The registry example's [RegistryConsumer.h](../examples/registry/RegistryConsumer.h) demonstrates complete subscription, refresh, and cleanup ownership.

## Papyrus integration

Compile against [OSFSettings.psc](../data/Scripts/Source/OSFSettings.psc), supplied
in `Scripts/Source`. Use a Global script for the settings handler:

```papyrus
ScriptName MyModSettings Hidden

Function InitializeSettings() Global
    If OSFSettings.IsReady()
        If OSFSettings.RegisterForChangesStatic("MyModSettings", "mymod")
            ReadSettings()
        EndIf
    EndIf
EndFunction

Function ReadSettings() Global
    Bool enabled = OSFSettings.GetBool("mymod", "enabled", true)
    ; Apply enabled to your mod here.
EndFunction

Function OnOSFSettingChanged(String modId, String key) Global
    ReadSettings()
EndFunction
```

Call `MyModSettings.InitializeSettings()` from your mod's existing initialization and post-load path. An owning quest or alias must call it after each load. Registrations are cleared on load. Repeating a registration succeeds without adding duplicates.

Subscribe before reading. Implement `OnOSFSettingChanged` as a Global function with exactly two String parameters. Bound quest/reference scripts can use `RegisterForChanges` instead.

### Read, write, and reset

```papyrus
Bool enabled = OSFSettings.GetBool("mymod", "enabled", true)
Bool saved = OSFSettings.SetBool("mymod", "enabled", !enabled)
```

- Reads: `GetBool`, `GetInt`, `GetFloat`, `GetEnum`, `GetString`. Each takes `(modId, key, fallback)` and returns the fallback on failure.
- Writes: matching `Set*` functions take `(modId, key, value)`. `Reset(modId, key)` and `ResetMod(modId)` restore defaults.
- Writes/resets return `true` when saved; failure leaves the old value unchanged. Check the result; failures are logged in `OSF Settings.log`.
- IDs, keys, and enum options use the schema's exact spelling. Enums and strings are distinct types. There are no Papyrus `GetKey` / `SetKey` functions.
- Papyrus integers are 32-bit and floats are single precision. Reads that overflow return the fallback; float precision may be reduced.

### Show translated text

```papyrus
Debug.Notification(OSFSettings.Translate("mymod", "robbed", "Your attacker took {0} credits.", taken))
```

Shows your mod's text in the game's language, or the English text you pass. See [Localization](LOCALIZATION.md#your-mods-own-text).

See the [instance](../examples/papyrus/OSFSettingsExample.psc) and [Global](../examples/papyrus/OSFSettingsExampleGlobal.psc) examples, with their [schema](../examples/papyrus/papyrusexample.json), for all value types, hotkeys, and action callbacks.

## Extend another mod's page

A mod that builds on another mod can put its settings on that mod's page instead of a page of its own. Add a root `extends` naming the host's mod ID:

```json
{
  "title": "Base Mod - Combat Extras",
  "extends": "basemod",
  "groups": {
    "Combat": [
      { "key": "recoil", "type": "float", "default": 0.5, "label": "Extra recoil" }
    ]
  }
}
```

Save this as `Data/SFSE/Plugins/OSF/Settings/schemas/basemod_combatextras.json`. 
Only the page changes: your mod ID is still your filename, your values still live in `<modId>.json`, and API calls use your own ID: `GetFloat("basemod_combatextras", "recoil")`. 
Actions and hotkeys also retain their original owner. Contributed settings identify their source in the details pane.

`extends` makes the host a dependency: if it is not installed, your settings appear on their own page and Mod Issues reports the host as missing.
Add an explicit `dependencies` entry when you need a minimum version instead. A mod cannot extend itself. The host must show its own page: extending a mod that itself extends another installed mod leaves your settings on their own page, and Mod Issues reports it.

### Optional integrations

For settings that only matter when the host is installed, make the host optional:

```json
"extends": { "mod": "basemod", "optional": true }
```

With the host installed this behaves exactly like `"extends": "basemod"`. Without it, no missing-host warning is reported and your controls, hotkeys and launchers are hidden. 

## Action buttons

Declare a `type: "action"` control inside a group in your `schemas/mymod.json` settings schema:

```json
{
  "title": "My mod",
  "groups": {
    "Maintenance": [
      {
        "type": "action",
        "id": "rescan",
        "label": "Rescan animation files",
        "button": "Rescan",
        "hint": "Reload the available animation list.",
        "confirmation": "Rescan animation files now?"
      }
    ]
  }
}
```

`type: "action"`, `id` and `label` are required. API calls use exact spelling. `hint`, `confirmation` and `button` are optional. Actions support the same [conditional controls](#conditional-controls) as settings.

The row shows a button. `button` is the short verb on it, such as `Play` or `Rescan`, at most 64 bytes; without it the button says Run in the player's language. While the action runs, the button shows progress, and a check or cross beside it marks the last result.

### C++ action handlers

```cpp
OSFSettings::API::Client actions; // Process lifetime.

void OnRescan(std::uint64_t invocation, const char* mod, const char* id, void* context) noexcept
{
    auto& api = *static_cast<OSFSettings::API::Client*>(context);
    // Perform a short operation, or hand invocation to your existing work queue.
    // Call CompleteAction when the operation finishes, from any thread.
    api.CompleteAction(invocation, true, "Animation index reloaded.");
}

// In the kPostLoad listener:
if (actions.Init()) {
    auto result = actions.RegisterAction("mymod", "rescan", OnRescan, &actions);
}
```

Exactly one native **or** Papyrus handler owns each declaration. Native registration is process lifetime; another registration returns `AlreadyRegistered`.

Action callbacks run inline when the menu invokes them, outside the service lock. Return promptly and schedule engine/UI work in its required context. The menu pauses the game; your handler may queue work that will run after it closes.
OSF does not close menus, wait for gameplay, create worker threads, or cancel the mod's work.

Complete immediately inside the callback or retain the token and complete later.

See the [native example](../examples/actions/main.cpp) and its [schema](../examples/actions/osfsettings-actions-example.json).

### Papyrus action handlers

Register a bound quest/reference/alias from initialization and after each load:

```papyrus
Bool registered = OSFSettings.RegisterAction(Self, "mymod", "rescan")

Function OnOSFAction(String modId, String actionId, String invocation)
    ; Perform or queue the operation. Keep invocation as an opaque String.
    Bool completed = OSFSettings.CompleteAction(invocation, true, "Rescan finished.")
EndFunction
```

Global scripts use `RegisterActionStatic("MyScript", "mymod", "rescan")` and the same callback marked `Global`.
Repeating the same receiver registration succeeds without adding another handler; a different owner is rejected.

The [instance example](../examples/papyrus/OSFSettingsExample.psc) includes an immediate reset, and the [Global example](../examples/papyrus/OSFSettingsExampleGlobal.psc) has an action that completes after `Utility.WaitMenuPause`.
Gameplay-dependent script work may remain pending until gameplay resumes.

## Related features

- [Hotkeys](KEYBINDINGS.md): declare rebindable actions and handle them in C++ or Papyrus, or open a registered native menu.
- [Menu launchers](LAUNCHERS.md): add a top-level `menus` object keyed by ID for native menus on the Home tab, or use the separate C++ launcher service for custom interfaces. Each schema entry has a `title` and a registered `menu` name; `description` is optional. Menu-only mods can use `"groups": {}`. Menus do not create stored values.
- [Issue reporting](DIAGNOSTICS.md): report and clear problems in Mod Issues from C++ or Papyrus.
