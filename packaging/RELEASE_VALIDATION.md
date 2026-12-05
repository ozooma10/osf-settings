# Release validation

Run from the OSF Settings repository with PowerShell 7.2+, XMake and the
dependencies installed by `tools/setup.ps1 -Preview`. The sibling
`OSF Test Harness` checkout owns game orchestration. All game tests run locally.

## Development checks

```powershell
pwsh -NoProfile -File tools/test-smoke.ps1
```

This accepts a dirty working tree, records its source-content identity, and runs
coverage-map checks, the runner contract tests, native suites, full menu previews
and short direct-entry Keybindings previews at both text sizes, and a
production build in private staging. It keeps going after a failed stage so one
run collects all the evidence, and rejects source changes during the run. It does
not package a release. Reports are in `build/smoke/<run>`.

The normal general preview stage also runs the preview exporter regressions.
For individual menu edits, use the [focused preview commands](../tests/README.md#menu-previews).

`smoke-coverage.json` maps each feature area to its native suites, preview
variants and game cases. The coverage stage rejects empty or duplicate entries,
unknown references and unmapped tests in any layer, and reports show each
feature's native, preview and game result separately. It maps features to suites;
it is not a line or branch coverage measure.

## Release candidate

Commit source and documentation first. Packaging and release validation reject
uncommitted or untracked files, including dirty submodules.

```powershell
pwsh -NoProfile -File tools/test-release.ps1 -Plan
pwsh -NoProfile -File tools/test-release.ps1 -Label rc1
```

`test-release.ps1` runs the same bench with `-Release`. Instead of the staging
build it packages a production ZIP, verifies its checksum, exact payload allowlist
and production API markers, and checks simulated reinstall preservation. It stops
at the first failed stage. The final source revision must still match the
candidate manifest. No live MO2 installation is overwritten by packaging. No
command above publishes, tags or pushes a release.

Use `-Manifest <manifest.json>` to verify an existing candidate at the same clean
commit. Use `-ForceVerification` to rerun previews whose inputs and captures are
unchanged since their last pass. Native tests and contract tests run each time.

Reports are in `build/release-validation/<run>/result.json` and `report.md`;
archives, SHA-256 sidecars and source manifests are in `build/packages/<run>`.
Each run retains logs and screenshots. `scope: offline` and `offline-passed`
leave all runtime acceptance outstanding. Exit 0 means requested stages passed,
1 indicates a test failure, and 2 indicates a blocked run/infrastructure problem.
Inspect stage results as well as the exit code.

The contract stage runs `tests/smoke_bench_tests.ps1` and
`tests/release_validation_tests.ps1`. The latter checks malformed-archive
rejection and archive overlay behavior with synthetic fixtures, then runs the
sibling harness's real suite coordinator and single-run entrypoint in a
disposable tree with a fake game runner. No game is launched.

## Interactive game acceptance

The game suite sends keyboard/mouse input and requires explicit interactive-test
authorization and an idle desktop. Do not run alongside another game test or a
user-owned Starfield session. `-RunGame` alone is rejected before any work begins.

```powershell
pwsh -NoProfile -File tools/test-release.ps1 -RunGame -Interactive -Manifest <manifest.json>
# For development sources instead:
pwsh -NoProfile -File tools/test-smoke.ps1 -RunGame -Interactive
```

The harness owns the current case list; `-Plan` reads it from the sibling
`Test-SettingsRelease.ps1 -Plan` rather than keeping a copy here (`-Harness`
points at another checkout). It builds an instrumented candidate in private
staging, uses disposable profiles/values/saves, and writes its summary to the
`-ResultPath` the runner passes. The `runtime` stage requires matching source
content, every advertised case exactly once, and a fresh, hashed result per case;
release mode also requires the candidate's commit. A missing, stale,
contradictory or partial receipt cannot establish a complete suite. Stop and
investigate blocked cases; never relabel them passed. Focused rechecks use the
harness directly (`Test-SettingsRelease.ps1 -Cases ...`); a filtered summary is
never a complete suite.

On Starfield 1.16.244.0, the locked-save failed-load injection also aborts with
OSF Settings absent. The harness blocks that injection before mutating a save;
it cannot establish recovery from a recoverable engine load failure. Retain the
blocked receipt and compare supported case results separately, and leave recovery
from an in-progress engine load failure unverified until a recoverable failure can
be reproduced independently. The packaged README records this unverified boundary.

## Acceptance beyond automated checks

- Review retained normal/large-text screenshots, including Mod Issues, dependency
  cards, contributed settings and launcher buttons.
- Install the unmodified production ZIP with a mod manager. Check opening,
  persistence across restart and upgrading without losing values or bindings.
- Exercise a real consumer and external OSF UI handoff with production binaries.
- Check required/optional shared-page hosts present and absent, dependency version
  warnings, and the source attribution of contributed controls.
- Test physical controller input separately or retain the unverified notice.
- Track focus-loss/editor behavior and new-game, cancelled-load and failed-load
  results separately. A failed fault-injection setup does not prove recovery.

Native tests and previews do not prove game behavior. Instrumented runtime tests
do not prove the production ZIP works in a real installation. Before publishing,
preserve the exact archive, checksum, manifest, matching private DLL/PDB and all
evidence outside disposable `build/`, and record any accepted gaps.
