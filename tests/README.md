# Test workflow

Run from the repository root with the existing XMake configuration. XMake builds
selected tests before running them, so a separate build command is unnecessary.

```powershell
# All 25 native suites, including SDK, service, security and key coverage.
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
| `tests/diagnostics` | Issues, diagnostics service and API |
| `tests/papyrus` | Papyrus values, actions and subscriptions |

Keep build outputs warm. Four compilation jobs worked on the profiling host;
avoid forced rebuilds or serial builds unless investigating a concrete issue.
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

The historical `osfsettings-tests` aggregate used the removed `HotkeyService` API.
Its still-supported SDK, service and key checks now have standalone targets.
The store suite runs its previously excluded store section; generic schema
validation lives in the schema suite. The old
hotkey fixture described removed subscription/unregister/suppression semantics;
current registration, callback, block, lifecycle and Papyrus suites cover the
supported contract. No compatibility implementation was added for the removed API.

Binding-snapshot checks exercise both queued and inline `TaskQueue::AddTask`
execution, missing maps/contexts, invalidation and lifetime handling. They follow
CommonLib's current task contract; they do not establish in-game threading safety.
Preview fixtures explicitly mark required keys with `allowUnbound: false`.
Checks use throwing functions or explicit failure counters and remain active with
`NDEBUG` in `releasedbg`; passing tests are not disabled C assertions.

## Coverage ownership

The October 2026 audit retained all 24 native suites and removed repeated cases
within them. Keep shared behavior in its owning fixture:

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

```powershell
pwsh -NoProfile -File tools/test-menu-preview.ps1
pwsh -NoProfile -File tools/test-menu-preview.ps1 -LargeText
pwsh -NoProfile -File tools/test-menu-preview.ps1 -Bindings
pwsh -NoProfile -File tools/test-menu-preview.ps1 -LargeText -Bindings

# Same checks, with rendered PNGs and the original visual settling interval.
pwsh -NoProfile -File tools/test-menu-preview.ps1 -Capture
pwsh -NoProfile -File tools/test-menu-preview.ps1 -LargeText -Capture
```

Routine checks skip screenshot encoding, advance on rendered frames and expected
asynchronous results, and fail a stalled step after two seconds. All behavioral
assertions remain enabled. The runner reads appended log data every 50 ms.
The overall timeout is 30 seconds, or 60 seconds when capturing the full sequence.
`-Capture` writes `build/preview/normal-*.png` or `large-*.png`; ordinary runs do not
refresh old captures. Do not run previews concurrently: they share prepared assets.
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

For a single automated development entrypoint, including uncommitted changes,
use `pwsh -NoProfile -File tools/test-smoke.ps1 -RunGame -Interactive`. The
[release validation guide](../docs/RELEASE_VALIDATION.md) describes coverage, isolation, report
formats and remaining acceptance gaps. Omit `-RunGame` for an offline run.

`smoke-coverage.json` inventories 22 feature areas across all 25 native suites,
four preview variants and 13 game cases. The coverage stage rejects empty or
duplicate feature entries, unknown references and unmapped tests in any layer.
JSON and Markdown reports show each feature's native, preview and game result
separately; an offline pass leaves its game checks `not-run`.

This inventory maps features to suites; it is not a measured line/branch coverage
percentage or a claim that every behavior in a feature has been tested. In
particular, Gameplay Options currently has preview coverage only.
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

On Starfield 1.16.244, the locked-save failed-load injection is blocked: the
same fatal stack was reproduced with OSFSettings.dll absent. It is not a passing
recovery case. Keep its crash comparison with the release evidence, and leave
recovery from an in-progress engine load failure unverified until a recoverable
failure can be reproduced independently.

Production localization acceptance must use the engine's observed language,
not just an edited INI. Starfield represents overridden string settings with an
uppercase `S` prefix (`SLanguage:General`); the language lookup regression covers
both the default and overridden forms.

The [release runner](../tools/test-release.ps1) combines native and preview
checks, production archive verification, disposable reinstall checks, and a
clean-commit check. Commit first: uncommitted or untracked files block packaging
and validation. Run `pwsh -NoProfile -File tools/test-release.ps1` for the
offline pass. Reports and screenshots go under `build/release-validation`; exit
code 0 means every requested stage passed, and the report's `scope` says whether
the in-game suite was part of it. `-Plan` lists the stages and the in-game cases;
that case list is read from the sibling harness's `Test-SettingsRelease.ps1 -Plan`,
so this repo never carries its own copy.

The smoke and release runners include the native preview-exporter regression
checks in their normal-preview stage after executing the Ruffle preview.

Native assertions and Ruffle previews do not replace input, controller, lifecycle
or menu-handoff acceptance in Starfield. With an idle desktop and explicit interactive-testing authorization, add
`-RunGame -Interactive` to run the harness suite
as the `runtime` stage (`-Harness` points at a checkout other than the sibling
`OSF Test Harness`). The suite receives `-ResultPath` and writes its JSON summary
there; the stage requires a fresh build of the packaged commit and matching source
content, every advertised case exactly once, and a fresh, hashed result per case.
Missing, stale, changed or contradictory evidence blocks acceptance.
Focused rechecks use the harness directly, `Test-SettingsRelease.ps1 -Cases ...`;
a filtered summary is never a complete suite. Game orchestration and its results
are owned by that project.

`pwsh -NoProfile -File tests/release_validation_tests.ps1` checks malformed-archive
rejection and archive overlay behavior with synthetic fixtures. It requires the
sibling harness (or `-Harness`) and runs its real suite coordinator in a disposable
tree with a fake game runner. A second fixture checks the real single-run
entrypoint's result publication with simulated environment/game helpers.
No game is launched. These checks and `tests/smoke_bench_tests.ps1` also run as the
release runner's first validation stage. See the guide for the audit and limits.
