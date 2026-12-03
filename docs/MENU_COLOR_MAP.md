# Menu themes

A theme is one JSON file. Start with the colors you want to change. OSF Settings uses the Default palette for the rest.

## Make your first theme

1. Create `SFSE/Plugins/OSF/Settings/themes/myauthor.gold.json` inside your mod. The filename is the theme ID. Choose a unique ID with your author prefix and keep it across releases. OSF reserves `default` and `custom`.
2. Save the following as UTF-8. It gives the selected row a gold background and dark text. Players see the single-line `name` in the theme picker.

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

3. Install and enable the mod in MO2, then launch Starfield. Open **Pause → Mod Settings → OSF Settings → Appearance → Theme** and select **Gold focus**. The menu updates immediately. **Reset** restores Default.

For a full palette, copy a bundled theme and change its filename and display name. [Light JSON](../examples/themes/OSF%20Light/SFSE/Plugins/OSF/Settings/themes/osf.light.json) · [Solar JSON](../examples/themes/OSF%20Solar/SFSE/Plugins/OSF/Settings/themes/osf.solar.json)

## Check your colors

Use six-digit hex values such as `#FFD258`. OSF requires **4.5:1 contrast** for `text` against both `background` and `row`, and for `selectionText` against `selectionFill`. With the default gradient, OSF checks against `#08151C`.

If your theme is missing from the picker, open **Mod Issues** for the filename and validation error. If the theme loads but one color has no effect, check its spelling against the tables below. OSF ignores unknown names inside `colors`.

## Color reference

### Rows, panels, and text

| Color | Default | What it changes |
|---|---|---|
| `background` | Game gradient | Full menu background. Setting a color replaces the gradient. |
| `text` | `#F1F2EC` | Main labels, headings, and slider and stepper symbols |
| `muted` | `#AABCC6` | Descriptions, counts, row arrows, and game-owned key markers |
| `ink` | `#08151C` | Reserved-key surfaces, idle confirmation choice, and Nexus button text |
| `row` | `#24363F` | Setting and key rows, selected issue row, and confirmation box |
| `rowHover` | `#344B56` | Hovered setting row or current sidebar entry |
| `sidebar` | `#0A1920` | Navigation background and idle entries |
| `panel` | `#0E1B23` | Home cards and unselected issue rows |
| `panelHover` | `#182A33` | Hovered cards, issue rows, and sidebar entries |
| `panelBorder` | `#34424B` | Card borders, dividers, and section rules |
| `line` | `#52646D` | Outlines around keys and editors, and divider lines |

### Selection and status

| Color | Default | What it changes |
|---|---|---|
| `selectionFill` | `#F1F2EC` | Highlight behind selected rows, cards, keys, and choices |
| `selectionText` | `#08151C` | Main text and symbols on a highlight |
| `selectionMuted` | `#3D4F58` | Counts, secondary text, and arrows on a highlight |
| `accent` | `#DE9D65` | Changed-value diamonds, mod-owned key markers, notifications, and fix callouts |
| `selectionAccent` | Inherits `accent` | Changed-value diamonds and mod-owned key markers on a highlight |
| `reserved` | `#52646D` | Reserved-key labels and marks |
| `issueError` | `#F07865` | Mod Issues error count, error icon, and missing-version labels |
| `issueWarning` | `#E7B566` | Mod Issues advisory count and icon, and idle Nexus button |
| `warningPressed` | `#C49145` | Pressed Nexus button |

### Artwork and badges

| Color | Default | What it changes |
|---|---|---|
| `ornamentGold` | `#D6B77D` | Header markings, corners, orbits, and gold stripe |
| `ornamentBlue` | `#719EB5` | Blue stripe and orbit body |
| `ornamentRed` | `#C65C45` | Red stripe and orbit body |
| `modalShade` | `#000000` | Shade behind the confirmation box |
| `nativeBacking` | None | Background behind footer button hints, useful on pale themes |

To recolor mod and launcher badges, add `badges` inside `colors` with all six colors in order. Each mod or launcher keeps the same slot across themes. The default slots are `["#B39BCF", "#8DB8CD", "#A1BD7D", "#CE99B2", "#D4AB72", "#A3A8DC"]`.

## Preview from the repository

With the local preview tools and Starfield interface archive installed, run these commands from the repository root. For interactive previews and single screenshots, point `-ThemeDirectory` at your own theme files.

```powershell
# Choose a theme under Appearance and inspect it with large text.
./tools/preview-menu.ps1 -Design -ThemeDirectory "examples/themes/OSF Light/SFSE/Plugins/OSF/Settings/themes" -LargeText

# Inspect the selected settings row under Solar with a single screenshot.
./tools/test-menu-preview.ps1 -ThemeDirectory "examples/themes/OSF Solar/SFSE/Plugins/OSF/Settings/themes" -Screen default

# Check the bundled Solar selector and its reset to Default.
./tools/test-menu-preview.ps1 -ThemeDirectory "examples/themes/OSF Solar/SFSE/Plugins/OSF/Settings/themes" -Capture
```

When the directory contains several themes, add `-ThemeId` with the theme's
JSON filename stem, such as `-ThemeId osf.solar`, to select a palette for
a focused menu screenshot.
