# Test workflow

Run from the repository root with the existing XMake configuration. XMake builds
selected tests before running them, so a separate build command is unnecessary.

```powershell
# Every native suite, including SDK, service, security and key coverage.
xmake test -j4

# One area, or several related suites in one invocation.
xmake test -j4 -g tests/settings
xmake test -j4 'osfsettings-schema-tests/*' 'osfsettings-store-tests/*' 'osfsettings-registry-tests/*'
xmake test -j4 'osfsettings-launcher-tests/*'
```

| Group | Coverage |
| --- | --- |
| `tests/settings` | Localization, schema, store, service, SDK, runtime providers, strings, registry, filename validation and file-link regression checks |
| `tests/input` | Keys, registration, saved binding migration, input routing, lifecycle, binding editor/menu/snapshots, blocks, callbacks |
| `tests/launcher` | Launcher registry and recency |
| `tests/actions` | Action registration, dispatch and completion |
| `tests/diagnostics` | Issues, diagnostics service and API, and log files held open by another process |
| `tests/papyrus` | Papyrus values, actions and subscriptions |

Keep build outputs warm and use `-j4`: unlimited parallel test builds run the
compiler out of heap space. Avoid forced rebuilds or serial builds unless investigating a concrete issue.
Shared build/API changes warrant the whole suite; ordinary local changes should
select their relevant coverage once. A passing unchanged rerun adds little evidence.

## Shared compilation and coverage

`osfsettings-test-core` compiles settings, persistence and diagnostics objects once.
`osfsettings-test-services` compiles compatible engine-facing services once, using
one foundation PCH.
Each fixture remains a separate executable with its own stubs and process state.
Sources included directly in fixtures, the lifecycle harness definition, and the
engine-independent callback suite retain their separate compilation contexts.

The `osfsettings.localization` rule runs `tools/generate-localization.py` before
building the test core library. Plugin builds generate the same files through
`tools/build-scaleform.ps1`, so they need no second generator invocation. The generator
validates referenced keys and writes `build/generated/English.{h,as}`, rewriting
only outputs whose content changed.

Binding-snapshot checks exercise both queued and inline `TaskQueue::AddTask`
execution, missing maps/contexts, invalidation and lifetime handling. They follow
CommonLib's current task contract; they do not establish in-game threading safety.
Preview fixtures explicitly mark required keys with `allowUnbound: false`.
Checks use throwing functions or explicit failure counters and remain active with
`NDEBUG` in `releasedbg`; passing tests are not disabled C assertions.

## Coverage ownership

Keep shared behavior in its owning fixture rather than repeating it:

- `default_inheritance_tests.cpp` covers unchanged writes and actual `Reset` /
  `ResetMod` behavior across every setting type and schema updates. Repeating
  `Set(default)` in each type fixture adds no reset coverage.
- `native/settings_tests.cpp` keeps type-specific validation and serialization,
  plus a shared store save-failure/retry case. Service and API tests retain their
  distinct error mapping, notification and snapshot checks.
- `security_tests.cpp` checks real temporary-file cleanup by enumerating the
  directory. The writer uses unique `.tmp.*` names; checking that a fixed `.tmp`
  path is absent does not prove cleanup. Stale-file preservation stays covered.
- Schema/store tests own general parsing rules, including version syntax, enum
  collisions and NUL rejection. Preview-exporter tests focus on row output, key
  resolution and propagation of representative parser failures.

## Menu previews

Install the optional preview dependency once with
`pwsh -NoProfile -File tools/setup.ps1 -Preview`.

Preview schemas pass through the production C++ parser and setting-row builder.
`preview-menu.ps1` builds `osfsettings-preview-rows` and reads the keyboard-name
table from the local `Starfield.exe` without running it. The executable defaults
to the installation containing `-InterfaceArchive`; use `-GameExecutable` to
override it. Neither the keyboard table nor game assets are shipped.

To check schema/row regressions without opening Ruffle or Starfield:

```powershell
xmake build osfsettings-preview-rows
python -B tests/preview_rows_tests.py
pwsh -NoProfile -File tools/preview-menu.ps1 -BuildOnly
```

Exporter regressions include declared empty enum choices/defaults, their labels,
and single-choice editability. Native store tests cover rejection of undeclared
or duplicate empty values.
The Papyrus suite also checks empty choices through getters, setters, invalid-write
preservation and reload with a non-empty schema default.

The store suite and general Ruffle checks share `tests/menu/vis-fixture.json`.
The general checks also load `tests/menu/vis-rules.json` before its referenced
schema. Native tests cover type checking, duplicate declarations, graph cycles,
localization and provider replacement or removal. Exporter checks cover load order,
shared groups, invalid targets and missing optional hosts.

Ruffle exercises the production menu with incremental edits across both mods,
group and control visibility, saved sections, disabled hints and input blocking,
action availability changes, `anyOf`, float boundaries and adjacent int64 values.
A separate 24-setting case checks that the menu reads each of the 276 matching
conditions exactly once on load.

During editing, run the check that exercises the change. Add `-LargeText` to any
command to select the accessibility layout.

```powershell
# Menu interaction, including editing, search and device switching.
./tools/test-menu-preview.ps1

# Enter Keybindings directly from the sidebar and check its initial state.
./tools/test-menu-preview.ps1 -Bindings

# Render a single screen, then stop.
./tools/test-menu-preview.ps1 -Screen mixed-controls
./tools/test-menu-preview.ps1 -LargeText -Bindings -Screen keybindings
```

Use `-Screen` with a capture name such as `default`, `keybindings-scroll`,
`issues-long` or `mod-page-interfaces`. Names match the PNG filenames from
a full pass, without the size prefix or file extension. A focused run checks
the steps leading to the requested screen and writes one PNG. The general route
covers the full Keybindings sequence. The direct-entry probe accepts
`-Screen keybindings`, `keybindings-keyboard` or `keybindings-legend`.

For final visual review, `./tools/test-smoke.ps1` collects both text sizes and
their direct-entry views. To refresh just the full general screenshots, use
`./tools/test-menu-preview.ps1 -Capture` for normal text and add `-LargeText`
for large text.

Checks, full captures and individual screens have independent receipts. For
example, `build/preview/normal/general/screen-mixed-controls` holds the focused
PNG and log. A matching pass is reused when its inputs and recorded outputs
still match. `-Force` reruns the requested case. Run previews one at a time
because they share prepared assets.
The previews exercise settings-panel edit sessions and an isolated instance of
the production `NativeGameplayOptions` bridge with synthetic native data. This
does not establish registration or interaction with installed Gameplay Options mods.

Only the requested movie variant is compiled. Movie/host builds and prepared
assets reuse content fingerprints of authored inputs and output hashes. External
toolchains and the large game archive use path/size/time metadata. Use `-Force`
after replacing those external files while preserving their metadata, or to
diagnose a cache. Missing or changed outputs rebuild automatically.

Preview movies live in `build/scaleform/preview`, separate from the production
movies in `build/scaleform`. `tools/build-scaleform.ps1` defaults to both production
variants and also accepts `-Variant Normal`, `-Variant Large`, and `-Force`.
Preview, large-text and harness flags participate in movie fingerprints.

## Game acceptance

`tools/test-smoke.ps1` runs every offline layer, and `-RunGame -Interactive` adds
the harness's game suite. `tools/test-release.ps1` validates a committed release
candidate. The [release validation guide](../packaging/RELEASE_VALIDATION.md) owns both
runners: stages, the coverage map, reports, exit codes, the game-suite receipt
contract, the runner contract tests and the remaining acceptance gaps.

What the coverage map does not show: Gameplay Options currently has preview
coverage only.
The normal preview stage tests the native row exporter. Both text sizes then
exercise shared headings, contributor attribution and launcher ownership in the rendered menu.
Dependency versions and shared pages have no dedicated game cases in this inventory.

The normal/large Features cases exercise value editors, action consumers,
launcher handoff and runtime providers through real game input. They include a
provider enum with a declared empty option: actual rendered
labels, accepted/rejected writes, reset, notifications and unregister/register
reload of the caller's saved value. The mixed mouse/keyboard regression leaves the
pointer on an enum arrow while navigating to the next setting.
Windows focus-cycle checks verify preserved data and explicit input recovery;
automatic cancellation on focus loss is not established. Preview deactivation
checks cover cleanup only when Flash receives `Event.DEACTIVATE`.

Focused development
runs use the sibling `Test-Starfield.ps1 -Scenario SettingsSmoke -Interactive -Acceptance
-AcceptancePhase Features` (add `-LargeText` for accessibility text).
When the opening hotkey is unbound, game scenarios enter through Pause and assign
a temporary unused key with native capture. They stop the owned session and
restore the original Controls bytes afterward, including on failure.

Production localization acceptance must use the engine's observed language,
not just an edited INI. Starfield represents overridden string settings with an
uppercase `S` prefix (`SLanguage:General`); the language lookup regression covers
both the default and overridden forms.

Native assertions and Ruffle previews do not replace input, controller, lifecycle
or menu-handoff acceptance in Starfield. Game orchestration and its results are
owned by the sibling `OSF Test Harness` project.
