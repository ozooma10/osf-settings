# OSF Settings menu color map

### Install and select a theme

OSF Settings includes **Default** (the original menu), **Light** (cream panels and a teal selection), and **Solar** (green panels, gold selection, and orange accents). All three are available on first launch. Default is selected initially.

A theme mod ships one UTF-8 JSON file per palette at `SFSE/Plugins/OSF/Settings/themes/<id>.json` inside its archive. Install and enable the mod in MO2, then launch Starfield. In **Pause → Mod Settings → OSF Settings → Appearance → Theme**, enter the setting and use the stepper to select a theme. The menu repaints immediately. Reset selects Default.

The filename supplies a stable ID using the settings mod-ID grammar. The IDs `default` and `custom` are reserved. Use an author prefix to avoid conflicts. Files at the same path follow the mod manager's usual priority. The menu lists Default first, then valid themes by display name. Theme names appear as authored in every language.

### Author a palette

The required fields are `schemaVersion` (the integer 1), `name` (single-line text), and `colors` (an object). A pack can change just the selection:

```json
{
  "schemaVersion": 1,
  "name": "Gold focus",
  "colors": {
    "selectionFill": "#FFD258",
    "selectionText": "#211B0A"
  }
}
```

Each role below accepts a six-digit `#RRGGBB` value. The optional `badges` array replaces all six badge colors in order. Roles not listed here are ignored, so a theme written for another version still loads; check spelling against the table. Each selection starts from Default, including its gradient and badge slots. The selected accent inherits `accent` unless `selectionAccent` is set, and error feedback always uses `accent`. The loader checks text against the background and normal row, and selected text against the selected row. Each pair must have at least 4.5 to 1 contrast; the stock background uses its dark stage color for this check. Invalid palettes appear under **Mod Issues** with their filename and reason. A missing themes directory is normal.

The selected ID is saved in `<Documents>/My Games/Starfield/OSF/Settings/preferences/appearance.json`. With a pack disabled, Default is displayed and the preferred ID is retained. Re-enable the pack and relaunch to restore it, or use Reset to choose Default permanently. Installed themes are read-only.

The bundled palettes are also complete examples for theme authors. Copy a file, give it a new ID and name, and edit the colors you want to change. [Solar JSON](../examples/themes/OSF%20Solar/SFSE/Plugins/OSF/Settings/themes/osf.solar.json) · [Light JSON](../examples/themes/OSF%20Light/SFSE/Plugins/OSF/Settings/themes/osf.light.json)

### Renderer roles

| Drawing role | Default | Where to look |
|---|---|---|
| `background` | Game gradient | Full visible stage behind the menu, including the space beyond the reference layout on wide displays. |
| `ink` | `#08151C` | Dark ink in the stock menu, reserved-key surface, idle confirmation choice, and lettering on the Nexus action. |
| `text` | `#F1F2EC` | Main labels, headings, and the originally white stripe segment. |
| `muted` | `#AABCC6` | Secondary labels, descriptions, counts, and game-owned key markers. Also row chevrons. |
| `selectionFill` | `#F1F2EC` | Focused navigation and setting rows, selected launcher cards and keys, confirmation choices, and selected option markers. |
| `selectionText` | `#08151C` | Foreground of inverted rows, cards, keys, and selected native sliders and steppers. |
| `selectionMuted` | `#3D4F58` | Counts and secondary text on an inverted row or card. Also chevrons on inverted rows. |
| `row` | `#24363F` | Normal setting and key rows, unfocused sidebar selection, selected issue row, and confirmation box. |
| `rowHover` | `#344B56` | Hovered setting rows and hover on the current sidebar entry. |
| `sidebar` | `#0A1920` | Navigation background and idle navigation rows. |
| `panel` | `#0E1B23` | Home cards and unselected issue rows. |
| `panelHover` | `#182A33` | Hovered cards, issue rows, and sidebar entries. |
| `panelBorder` | `#34424B` | Home card outlines and internal dividers. Also the navigation boundary, section-heading rules, and the empty Home orbit and shortcut separators. |
| `line` | `#52646D` | Shared rules, outlines, empty key borders, and editor boxes. Also Home keycap outlines. |
| `accent` | `#DE9D65` | Changed-value diamonds, mod-owned key markers, notifications, fix callouts, and the More launchers badge. |
| `selectionAccent` | Accent | Changed-value diamond on a selected setting and mod-owned mark on a selected key. Inherits the accent unless overridden. |
| `reserved` | `#52646D` | Reserved-key labels and marks. |
| `issueError` | `#F07865` | Mod Issues error count, icon, and missing-version chips. |
| `issueWarning` | `#E7B566` | Mod Issues advisory count and icon, and the idle Nexus action. |
| `warningPressed` | `#C49145` | Pressed Nexus action fill. |
| `ornamentGold` | `#D6B77D` | Header markings, corners, orbits, and the gold stripe segment. |
| `ornamentBlue` | `#719EB5` | Blue stripe segment and orbit body. |
| `ornamentRed` | `#C65C45` | Red stripe segment and orbit body. |
| `modalShade` | `#000000` | Backdrop behind the OSF confirmation box. Existing opacity is preserved. |
| `nativeBacking` | None | Backplate for the native footer hints. It keeps the game's glyph artwork legible on a pale surface. |

### Badge colors

The same mod or launcher hashes to the same slot in each palette. The bundled theme files list their own values. The main row highlight uses the selection foreground when a card is focused.

| Slot | Default |
|---|---|
| 1 | `#B39BCF` |
| 2 | `#8DB8CD` |
| 3 | `#A1BD7D` |
| 4 | `#CE99B2` |
| 5 | `#D4AB72` |
| 6 | `#A3A8DC` |

### Native artwork

The SWF header sets the initial stage color to `#08151C` at compile time. The original `FullBackground` clip supplies Default's gradient once the menu opens. An explicit background paints an opaque surface across the visible stage.

Monochrome slider and stepper artwork uses the normal text or selected-text tint, preserving alpha. The Default scrollbar uses its authored art. Other themes map its dark and light endpoints to row and text. Native binding cells and the remap dialog keep the game's own artwork and text on their own surfaces. Transparent hit areas carry no visible color.

### Preview a theme

Run from the repository root with the local preview toolchain and Starfield interface archive installed.

```powershell
./tools/test-menu-preview.ps1 -ThemeDirectory "examples/themes/OSF Solar/SFSE/Plugins/OSF/Settings/themes" -Capture
./tools/preview-menu.ps1 -Design -ThemeDirectory "examples/themes/OSF Light/SFSE/Plugins/OSF/Settings/themes" -LargeText
```

`-ThemeDirectory` reads theme files with the production loose-file reader. With `test-menu-preview.ps1` it runs the focused selector check: it cycles through the stepper, captures each palette, and resets to Default. Pass the installed OSF Settings themes directory to check Light and Solar together. With `preview-menu.ps1`, choose the theme from the Appearance row. The preview keeps its selection in memory.

[Runtime palette](../scaleform/src/MenuPalette.as)
