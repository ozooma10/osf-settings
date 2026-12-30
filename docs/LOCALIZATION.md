# Localization

Translate any mod's settings page by dropping in a JSON catalog. The original schema and plugin need no changes, so translators can ship catalogs as a separate mod.

A mod can also show [its own text](#your-mods-own-text), such as notifications and prompts, in the player's language.

OSF uses Starfield's language (`sLanguage` in `[General]`), read at startup. Restart the game after changing the language or editing catalogs.

## Catalogs

Put UTF-8 JSON files at:

```text
Data/SFSE/Plugins/OSF/Settings/translations/<language>/<modId>.json
```

`<modId>` is the schema filename without `.json`. A mod without a settings page picks its own ID in the same form. `<language>` is Starfield's language code: `en`, `de`, `es`, `fr`, `it`, `ja`, `pl`, `ptbr` or `zhhans`. Codes from language mods also work.

```json
{
  "version": 1,
  "title": "Mein Mod",
  "description": "Beschreibung des Mods.",
  "groups": { "General": { "label": "Allgemein" } },
  "settings": {
    "enabled": { "label": "Aktivieren", "hint": "Diese Funktion einschalten." },
    "mode": { "disabledHint": "Zuerst die Funktion aktivieren.", "optionLabels": { "quiet": "Leise", "normal": "Normal" } }
  },
  "hotkeys": { "open": { "label": "Einstellungen öffnen" } },
  "actions": {
    "reset": { "label": "Zustand zurücksetzen", "hint": "Den Zustand zurücksetzen.", "confirmation": "Wirklich zurücksetzen?", "button": "Zurücksetzen" }
  }
}
```

- Entries are keyed by the schema's IDs: group names, setting keys, hotkey and action IDs, and enum option values. They are exact and case-sensitive. A group OSF creates automatically is `General`.
- Actions go in `actions` no matter which group they appear in.
- Settings and actions with [`enabledWhen`](SETTINGS.md#conditional-controls) accept a translated `disabledHint`. Use a nonempty explanation of how to enable the control. Keep condition keys, mod IDs and expected values in the original schema.
- Labels must be nonempty and single-line. Hints, descriptions and confirmations may contain `\n`. A confirmation or button can only be translated if the schema has one, and it can't be empty. Without one, the button uses OSF's own translated Run.

An invalid entry falls back on its own. Invalid JSON or duplicate keys reject the whole file. Errors are logged to `OSF Settings.log` with the file and field.

Translated text also appears in the registry API and vanilla Controls. IDs and stored values never change.

## Your mod's own text

Call `Translate` where your mod shows a text. Give the text an ID and write the English next to it:

```cpp
settings.Translate("mymod", "jumpThrough", "Jump through");
settings.Translate("mymod", "robbed", "Your attacker took {0} credits.", taken);
```

```papyrus
Debug.Notification(OSFSettings.Translate("mymod", "robbed", "Your attacker took {0} credits.", taken))
```

Translators add the same IDs to a `text` section of the catalog:

```json
{
  "text": {
    "jumpThrough": "Hindurchspringen",
    "robbed": "Der Angreifer hat dir {0} Credits abgenommen."
  }
}
```

There is nothing to declare and nothing to check. You always get a text to show: the translation, or your English one if there is none. A mod without a settings page can use it too.

- `{0}`, `{1}` and so on are replaced by the values you pass. C++ takes any number of strings and numbers. Papyrus takes up to four, and converts an `Int` for you.
- A translation may move or repeat placeholders, but needs the same ones as the English text. Otherwise the English text is shown.
- IDs are not case-sensitive, because Papyrus does not keep the case of a string.
- Call it when you show the text. While plugins load, the game's language is not known yet and you get English.
- If a catalog exists for the player's language but lacks a text, `OSF Settings.log` names the file, the ID and the English text, once each. Translators can play the mod to find what is left.
- An `en` catalog can reword the English text without a new build of the mod.

`Translate` needs an OSF Settings release after 1.4.1. In C++ an older or missing OSF Settings gives you the English text, values included. In Papyrus the function does not exist there and the message stays empty. Papyrus mods should ask for that release in their settings schema, so Mod Issues tells the player to update:

```json
"dependencies": { "osfsettings": "1.4.2" }
```

See the complete example: a [schema](../examples/localization/schemas/localization-example.json) and its [German catalog](../examples/localization/translations/de/localization-example.json).
