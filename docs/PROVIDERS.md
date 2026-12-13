# Runtime settings providers

## Experimental player preview

The Steam 1.16.244 build exposes `OSFSettings_RegisterPlayerPreview5` via [PlayerPreviewAPI.h](../src/Menu/PlayerPreviewAPI.h). Resolve it at PostLoad and keep the ordinary schema usable if registration fails. An inline provider receives the current float draft. A provider with a title combines the supplied keys into one action with an inline preview and an expanded panel.

The menu hosts a private player model, camera and optional draggable marker. Return the camera focus and width in metres. Supply up to eight controls with positive command IDs. An action uses the primary ID, a stepper uses both. Drag deltas are fractions of the preview width. The provider owns edits, persistence and any attached models. Drop drafts when leaving the expanded view and detach models on the final null-root call. The callback runs on the menu tick.

Registering a preview against a schema action ID with no confirmation opens the panel only when the action is activated. A grid opened directly by an action displays `panel.status` in the footer, with Cancel during `pickerBusy` and Done when complete. Closing the panel ends the preview.

To add a thumbnail picker, set `panel.picker.present` and make the first control an action with the current choice in its value. Return that choice in slot zero, or up to twelve choices and zero to two tabs while open. Leave tabs empty for a single list. Keep command IDs stable across pages. Attach only visible models and position them in `view.placeThumbnail` using the supplied world centre, diameter and camera right vector. For a cached thumbnail set `panel.images[slot]` to a Data-relative DDS path and mark the choice ready. If loading fails, `input.failedImage` identifies the choice by command ID so its provider can fall back to a model. Set `panel.pickerAction` to offer an optional action above the grid. Its value shows progress. Set `panel.pickerBusy` during longer tasks to restrict input to that action and Back. The v2 through v4 exports remain available.

## Settings and hotkeys

Include [OSFSettings_Providers.h](../sdk/OSFSettings_Providers.h) and initialize an `OSFSettings::API::Providers::Client` (providers ABI 1.0) at SFSE `kPostLoad` or later. This optional service registers runtime definitions with caller-owned persistence while keeping editing, validation, notifications, and typed reads in OSF Settings.

`Register(mod, schemaJson, valuesJson, save, context, &registration)` accepts the normal schema and a flat initial value object. Missing values use defaults. Key setting values are VK integers. Only value settings belong in a provider; use the existing APIs for actions, launchers, and ControlMap hotkeys.

Start with a zero registration token. Successful registration copies the schema and values, retains the save callback/context, publishes the provider in the menu, and notifies subscribers. Reuse the returned token to replace a definition for the same mod; still-valid current values survive. A different owner or a static schema returns `AlreadyRegistered`. Failed registration leaves ownership unchanged. `Unregister` removes only the provider with that token, waits for any save under the transaction lock, and makes its callback context safe to release.

The save callback receives a complete normalized flat value object. Return true only after persistence succeeds. SDK save callbacks run synchronously, one callback at a time across registrations. Readers continue to see the last committed values while persistence runs. Do not call any Settings API from the save callback. A false return produces `SaveFailed`, leaving the current value and notifications unchanged. Registration/replacement itself does not call save or create a value file. The provider owns schema migration and recovery of its initial persistence input.

`SubscribeKey` observes a key setting's gameplay press without consuming it or installing a ControlMap action. It can be registered before the setting exists. Changes to the binding take effect on the next press; shared hotkey blocks and gameplay/menu gates apply. Callbacks run inline on input dispatch and should return promptly. Unsubscribe waits for an in-flight callback; self-unsubscribe is supported. A provider may use ordinary value subscriptions independently.

Key schemas may opt into `allowMouse: true` to accept the five physical mouse buttons. Defaults may use `MOUSE1` through `MOUSE5`, or VK integers `1, 2, 4, 5, 6`. The default remains keyboard-only. Mouse capture releases input back to the menu after the candidate button is released so the confirmation controls still work.
