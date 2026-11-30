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

Each role below accepts a six-digit `#RRGGBB` value. The optional `badges` array replaces all six badge colors in order. Each selection starts from Default, including its gradient and badge slots. The selected accent and error feedback inherit `accent` unless overridden. The loader checks text against the background and normal row, and selected text against the selected row. Each pair must have at least 4.5 to 1 contrast; the stock background uses its dark stage color for this check. Invalid palettes appear under **Mod Issues** with their filename and reason. A missing themes directory is normal.

The selected ID is saved in `<Documents>/My Games/Starfield/OSF/Settings/preferences/appearance.json`. With a pack disabled, Default is displayed and the preferred ID is retained. Re-enable the pack and relaunch to restore it, or use Reset to choose Default permanently. Installed themes are read-only.

The bundled palettes are also complete examples for theme authors. Copy a file, give it a new ID and name, and edit the colors you want to change. [Solar JSON](../examples/themes/OSF%20Solar/SFSE/Plugins/OSF/Settings/themes/osf.solar.json) · [Light JSON](../examples/themes/OSF%20Light/SFSE/Plugins/OSF/Settings/themes/osf.light.json)

### Renderer roles

| Drawing role | Default | Solar | Light | Where to look |
|---|---|---|---|---|
| `background` | Game gradient | `#10180F` | `#F5F4EB` | Full visible stage behind the menu, including the space beyond the reference layout on wide displays. |
| `ink` | `#08151C` | `#12190F` | `#F7F5EB` | Dark ink in the stock menu, reserved-key surface, idle confirmation choice, and lettering on the Nexus action. |
| `text` | `#F1F2EC` | `#F9EECF` | `#182D35` | Main labels, headings, and the originally white stripe segment. |
| `muted` | `#AABCC6` | `#BDCA9E` | `#425F69` | Secondary labels, descriptions, counts, and game-owned key markers. |
| `selectionFill` | `#F1F2EC` | `#FFD258` | `#214F60` | Focused navigation and setting rows, selected launcher cards and keys, confirmation choices, and selected option markers. |
| `selectionText` | `#08151C` | `#211B0A` | `#FFFFF5` | Foreground of inverted rows, cards, keys, and selected native sliders and steppers. |
| `selectionMuted` | `#3D4F58` | `#494020` | `#D2E5EC` | Counts and secondary text on an inverted row or card. |
| `row` | `#24363F` | `#293523` | `#DDE6E4` | Normal setting and key rows, unfocused sidebar selection, selected issue row, and confirmation box. |
| `rowHover` | `#344B56` | `#39472C` | `#C5DAD9` | Hovered setting rows and hover on the current sidebar entry. |
| `sidebar` | `#0A1920` | `#182117` | `#E3EAE4` | Navigation background and idle navigation rows. |
| `sidebarBorder` | `#1F323B` | `#34442C` | `#B4C7C5` | Boundary between navigation and the content area. |
| `panel` | `#0E1B23` | `#1C281B` | `#FCFBF6` | Home cards and unselected issue rows. |
| `panelHover` | `#182A33` | `#2D3C26` | `#D2E1DD` | Hovered cards, issue rows, and sidebar entries. |
| `panelBorder` | `#34424B` | `#566247` | `#9DB3B5` | Home card outlines and internal dividers. |
| `line` | `#52646D` | `#798367` | `#79939A` | Shared rules, outlines, empty key borders, and editor boxes. |
| `sectionRule` | `#33454E` | `#4C5C43` | `#A4B9B8` | Rule after a settings section heading. |
| `keycapBorder` | `#7D8F98` | `#9BA884` | `#657F86` | Home detail keycaps and the empty Home shortcut. |
| `orbitLine` | `#2F424B` | `#505F3F` | `#95ABA9` | Empty Home orbit and shortcut separators. |
| `arrow` | `#A0B0B8` | `#C1D09B` | `#3F606B` | Chevrons on normal rows. |
| `selectionArrow` | `#52636C` | `#50441F` | `#D0E6ED` | Chevrons on inverted rows. |
| `accent` | `#DE9D65` | `#F5A14B` | `#874911` | Changed-value diamonds, mod-owned key markers, notifications, and fix callouts. |
| `selectionAccent` | Accent | `#824414` | `#FFD594` | Changed-value diamond on a selected setting and mod-owned mark on a selected key. Inherits the accent unless overridden. |
| `reserved` | `#52646D` | `#849172` | `#566F75` | Reserved-key labels and marks. |
| `issueError` | `#F07865` | `#FF9774` | `#A12B39` | Mod Issues error count, icon, and missing-version chips. |
| `issueWarning` | `#E7B566` | `#FFD064` | `#805200` | Mod Issues advisory count and icon, and the idle Nexus action. |
| `warningPressed` | `#C49145` | `#E4A63F` | `#6F4700` | Pressed Nexus action fill. |
| `ornamentGold` | `#D6B77D` | `#F4C54E` | `#926434` | Header markings, corners, orbits, and the gold stripe segment. |
| `ornamentBlue` | `#719EB5` | `#A5C875` | `#547D92` | Blue stripe segment and orbit body. |
| `ornamentRed` | `#C65C45` | `#F09340` | `#99585B` | Red stripe segment and orbit body. |
| `moreBadge` | `#9DC4D6` | `#B1D783` | `#316A71` | Overflow badge on the Home detail card. |
| `modalShade` | `#000000` | `#000000` | `#1B3036` | Backdrop behind the OSF confirmation box. Existing opacity is preserved. |
| `feedbackOverride` | Accent | Accent | Accent | OSF status and string-editor error feedback inherit the accent unless explicitly assigned another color. |
| `nativeBacking` | None | None | `#263B44` | Backplate for the native footer hints. It keeps the game's glyph artwork legible on a pale surface. |

### Badge colors

The same mod or launcher hashes to the same slot in each palette. The main row highlight uses the selection foreground when a card is focused.

| Slot | Default | Solar | Light |
|---|---|---|---|
| 1 | `#B39BCF` | `#FFD767` | `#654B7E` |
| 2 | `#8DB8CD` | `#AECE79` | `#285B79` |
| 3 | `#A1BD7D` | `#F8A15D` | `#44632D` |
| 4 | `#CE99B2` | `#E5B675` | `#82445C` |
| 5 | `#D4AB72` | `#C9DC88` | `#85501E` |
| 6 | `#A3A8DC` | `#E79979` | `#474F81` |

### Native artwork

The SWF header sets the initial stage color to `#08151C` at compile time. The original `FullBackground` clip supplies Default's gradient once the menu opens. An explicit background paints an opaque surface across the visible stage.

Monochrome slider and stepper artwork uses the normal text or selected-text tint, preserving alpha. The Default scrollbar uses its authored art. The review themes map its dark and light endpoints to row and text. Native binding cells and the remap dialog keep the game's own artwork and text on their own surfaces. Transparent hit areas carry no visible color.

### Selection contrast in the review themes

Ratios below use the sRGB colors at full opacity. The selected accent lets the small changed-setting diamond keep a warm hue on both the yellow Solar highlight and the dark teal Light highlight.

| Pair | Solar | Light |
|---|---:|---:|
| Primary text on the full-stage background | 15.66 to 1 | 12.98 to 1 |
| Selected text on the selected row | 11.92 to 1 | 8.88 to 1 |
| Changed-setting diamond on the selected row | 5.24 to 1 | 6.46 to 1 |

### Reproduce the review

Run from the repository root with the local preview toolchain and Starfield interface archive installed.

```powershell
./tools/test-menu-preview.ps1 -Palette Solar -Capture
./tools/test-menu-preview.ps1 -Palette Light -Capture -LargeText
./tools/test-menu-preview.ps1 -SolarThemeDirectory "examples/themes/OSF Solar/SFSE/Plugins/OSF/Settings/themes" -Capture
```

`-Palette` accepts Default, Solar, or Light. Add `-Bindings` for the dedicated binding sequence. The same compiled menu movie serves all three palettes at each text size. Production starts with the saved theme when available.

`-SolarThemeDirectory` runs the focused selector check with the production loose-file reader. Pass the installed OSF Settings themes directory to check Light and Solar together, or the standalone Solar example to check Solar alone. The check cycles through the stepper, captures each palette, and resets to Default. The preview keeps its selection in memory.

[Runtime palette](../scaleform/src/MenuPalette.as) · [Preview colors](../scaleform/preview/PreviewPalettes.as)
