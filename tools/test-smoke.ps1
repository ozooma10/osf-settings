#requires -Version 7.2
# Offline smoke bench. -Release validates a committed candidate: it packages the production ZIP
# instead of a staging build and stops at the first failed stage. tools/test-release.ps1 forwards here.
[CmdletBinding()]
param(
    [switch]$Release,
    [switch]$RunGame,
    [switch]$Interactive,
    [switch]$Plan,
    [switch]$ForceVerification,
    [string]$Harness = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'OSF Test Harness'),
    [string]$Manifest = '',
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9.-]*$')][string]$Label = 'final-smoke',
    [string]$OutputDirectory = ''
)
$ErrorActionPreference = 'Stop'
if ($RunGame -and -not $Interactive -and -not $Plan) {
    throw '[blocked] Game acceptance requires -RunGame -Interactive and an idle desktop.'
}
if (-not $Release -and ($PSBoundParameters.ContainsKey('Manifest') -or $PSBoundParameters.ContainsKey('Label'))) {
    throw '-Manifest and -Label apply to release validation; use tools/test-release.ps1.'
}
Set-StrictMode -Version Latest
$repo = Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'SmokeBench.ps1')
. (Join-Path $repo 'packaging/ReleaseValidation.ps1')
$coverage = @(Get-Content -LiteralPath (Join-Path $repo 'tests/smoke-coverage.json') -Raw | ConvertFrom-Json)
$suite = Join-Path $Harness 'Test-SettingsRelease.ps1'
$runtimeCases = @()
if (Test-Path -LiteralPath $suite) {
    # The harness owns the case list; ask it rather than advertising a copy here.
    $runtimePlan = & pwsh -NoProfile -File $suite -Plan | ConvertFrom-Json
    # An unreadable harness is infrastructure, not a test failure.
    if ($LASTEXITCODE) { Write-Warning '[blocked] Cannot read the game suite plan.'; exit 2 }
    $runtimeCases = @($runtimePlan.cases)
}
$build = if ($Release) { @('package', 'package-integrity', 'reinstall-preservation') } else { @('production-build') }
$names = @('coverage', 'release-contracts', 'native', 'preview-normal', 'preview-large', 'preview-bindings-normal', 'preview-bindings-large') +
    $build + @('runtime', 'source-unchanged')
$defined = @([regex]::Matches((Get-Content (Join-Path $repo 'tests/xmake.lua') -Raw), '"osfsettings-([a-z-]+)-tests"') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$previewVariants = @('normal','large','bindings-normal','bindings-large')
$unverified = @('Physical controller input and visual review of retained screenshots.',
    'External OSF UI handoff and integration with third-party consumer mods.',
    'Automatic editor/capture cancellation on Windows focus loss and Main Menu/Continue remain documented acceptance gaps.',
    'Production ZIP install, upgrade, and restart in game requires separate acceptance; the game suite tests an instrumented build of the same source.')
if (-not $RunGame) { $unverified = @('All in-game cases were skipped; rerun with -RunGame -Interactive.') + $unverified }
if ($Plan) {
    Test-SmokeCoverage $coverage $defined $previewVariants $runtimeCases
    [ordered]@{ stages=$names; release=[bool]$Release; runGame=[bool]$RunGame; runtimeRunner=$suite; runtimeCases=$runtimeCases
        coverage=$coverage; unverified=$unverified } | ConvertTo-Json -Depth 10
    exit 0
}
$kind = if ($Release) { 'release-validation' } else { 'smoke' }
$directory = if ($OutputDirectory) { [IO.Path]::GetFullPath($OutputDirectory) } else {
    Join-Path $repo ("build/$kind/" + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff') + '-' + [guid]::NewGuid().ToString('N').Substring(0,8))
}
if (Test-Path -LiteralPath $directory) { throw 'Use a new output directory; previous evidence is never overwritten.' }
[IO.Directory]::CreateDirectory($directory) | Out-Null
$report = [ordered]@{
    startedUtc=[DateTime]::UtcNow.ToString('o'); finishedUtc=$null; outcome='running'; release=[bool]$Release
    scope=$(if ($RunGame) { 'offline+runtime' } else { 'offline' }); completeAutomatedSuite=$false; automatedPassed=$false
    source=$null; package=$null; runtime=$null; coverage=$coverage; unverified=$unverified
    stages=@($names | ForEach-Object { [ordered]@{ name=$_; status='not-run'; seconds=0; message=''; log=$null } })
}
$exitCode = 2
$lock = $null
function Test-SmokeHalted { @($report.stages | Where-Object status -in @('failed','blocked')).Count -gt 0 }
function Invoke-SmokeStage([string]$Name, [scriptblock]$Body) {
    $script:stage = @($report.stages | Where-Object name -eq $Name)[0]
    # A release candidate stops at its first failure; the bench keeps collecting evidence.
    if ($Release -and (Test-SmokeHalted)) { $script:stage.message = 'Skipped after an earlier failure.'; return }
    $script:stage.status = 'running'
    $watch = [Diagnostics.Stopwatch]::StartNew()
    Write-Host "$(if ($Release) { 'Release validation' } else { 'Smoke bench' }): $Name"
    Save-SmokeReport $report $directory
    try { & $Body; $script:stage.status = 'passed' }
    catch {
        $script:stage.status = if ($_.Exception.Message.StartsWith('[failed]')) { 'failed' } else { 'blocked' }
        $script:stage.message = $_.Exception.Message
        Write-Warning "$Name`: $($_.Exception.Message)"
    } finally {
        $script:stage.seconds = [Math]::Round($watch.Elapsed.TotalSeconds, 3)
        Save-SmokeReport $report $directory
    }
}
function Invoke-SmokeCommand([string]$Program, [string[]]$Arguments) {
    $script:stage.log = Join-Path $directory ($script:stage.name + '.log')
    & $Program @Arguments 2>&1 | Tee-Object -FilePath $script:stage.log -Append | Out-Host
    if ($LASTEXITCODE) {
        $kind = if ($Program -eq 'xmake' -or $LASTEXITCODE -eq 1) { 'failed' } else { 'blocked' }
        throw "[$kind] $Program returned $LASTEXITCODE; see $($script:stage.log)"
    }
}
Push-Location $repo
try {
    # Previews and XMake share output/configuration. Serialize bench invocations.
    [IO.Directory]::CreateDirectory((Join-Path $repo 'build')) | Out-Null
    $lock = [IO.File]::Open((Join-Path $repo 'build/smoke.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    # A release candidate is a commit; this throws on local changes before any work starts.
    $revision = if ($Release) { Get-ReleaseRevision $repo }
    $identity = Get-SmokeSourceIdentity $repo
    $identity | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $directory 'source.json')
    $report.source = [ordered]@{ revision=$identity.revision; sha256=$identity.sha256; dirty=$identity.dirty }
    Invoke-SmokeStage 'coverage' {
        Test-SmokeCoverage $coverage $defined $previewVariants $runtimeCases
        if ($RunGame -and -not $runtimeCases.Count) { throw '[blocked] Game suite is missing; pass -Harness.' }
        $script:stage.message = "$($defined.Count) native suites; $($previewVariants.Count) preview variants; $($runtimeCases.Count) game cases; $($coverage.Count) feature areas"
    }
    Invoke-SmokeStage 'release-contracts' {
        Invoke-SmokeCommand 'pwsh' @('-NoProfile','-File',(Join-Path $repo 'tests/smoke_bench_tests.ps1'))
        Invoke-SmokeCommand 'pwsh' @('-NoProfile','-File',(Join-Path $repo 'tests/release_validation_tests.ps1'),'-Harness',$Harness)
    }
    Invoke-SmokeStage 'native' {
        Invoke-SmokeCommand 'xmake' @('test','-j4','-v')
        Test-SmokeNativeSummary (Get-Content -LiteralPath $script:stage.log -Raw) $defined.Count
    }
    foreach ($variant in @(@{name='normal';args=@()}, @{name='bindings-normal';args=@('-Bindings')},
        @{name='large';args=@('-LargeText')}, @{name='bindings-large';args=@('-Bindings','-LargeText')})) {
        Invoke-SmokeStage ('preview-' + $variant.name) {
            $previewReceipt = Join-Path $directory ("preview-" + $variant.name + ".json")
            $arguments = @('-NoProfile','-File',(Join-Path $PSScriptRoot 'test-menu-preview.ps1'),'-Capture','-ResultPath',$previewReceipt) + $variant.args
            if ($ForceVerification) { $arguments += '-Force' }
            Invoke-SmokeCommand 'pwsh' $arguments
            if ($variant.name -eq 'normal') { Invoke-SmokeCommand 'python' @('-B', (Join-Path $repo 'tests/preview_rows_tests.py')) }
            $verification = Get-Content -LiteralPath $previewReceipt -Raw | ConvertFrom-Json
            $captures = @($verification.outputs | Where-Object { $_ -like '*.png' } | Get-Item)
            if (-not $captures.Count) { throw 'Preview returned without verified captures.' }
            $destination = Join-Path $directory $script:stage.name
            [IO.Directory]::CreateDirectory($destination) | Out-Null
            $captures | Copy-Item -Destination $destination
            $verification.outputs | Where-Object { $_ -like '*-errors.log' } | ForEach-Object { Copy-Item -LiteralPath $_ -Destination $destination }
            $script:stage.message = "$($captures.Count) verified screenshots; tested $($verification.completedUtc)"
        }
    }
    if ($Release) {
        Invoke-SmokeStage 'package' {
            if ($Manifest) { $script:Manifest = [IO.Path]::GetFullPath($Manifest); $script:stage.message = 'Explicit existing candidate; its commit is checked next'; return }
            $receipt = Join-Path $directory 'package-path.txt'
            Invoke-SmokeCommand 'pwsh' @('-NoProfile','-File',(Join-Path $repo 'packaging/build-archive.ps1'),'-Label',$Label,'-ResultPath',$receipt)
            $script:Manifest = (Get-Content -LiteralPath $receipt -Raw).Trim()
            $script:stage.message = $script:Manifest
        }
        Invoke-SmokeStage 'package-integrity' {
            $report.package = Test-ReleaseArchive $Manifest $repo
            Copy-Item -LiteralPath $Manifest -Destination (Join-Path $directory 'candidate.manifest.json')
            $script:stage.message = "$($report.package.files) allowlisted files; SHA-256 $($report.package.sha256); $($report.package.archive)"
        }
        Invoke-SmokeStage 'reinstall-preservation' {
            $sentinels = Test-ReleaseReinstall $report.package.archive (Join-Path $directory 'disposable-install')
            $sentinels | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $directory 'preserved-state.json')
            $script:stage.message = 'Archive overlay preserved simulated Documents state and another mod schema; game migration unverified'
        }
    } else {
        Invoke-SmokeStage 'production-build' {
            $oldMods = $env:XSE_SF_MODS_PATH; $oldGame = $env:XSE_SF_GAME_PATH
            try {
                $env:XSE_SF_MODS_PATH = Join-Path $directory 'staging'; $env:XSE_SF_GAME_PATH = $null
                Invoke-SmokeCommand 'xmake' @('f','-y','-m','releasedbg','--test_harness=n')
                Invoke-SmokeCommand 'xmake' @('build','-j4','OSF Settings')
                $install = Join-Path $directory 'staging/OSF Settings'
                Invoke-SmokeCommand 'xmake' @('install','-o',$install,'OSF Settings')
                $hashes = @(Get-ChildItem -LiteralPath $install -File -Recurse | Get-FileHash)
                $hashes | Select-Object Path,Hash | ConvertTo-Json | Set-Content (Join-Path $directory 'production-hashes.json')
                $script:stage.message = 'Production DLL, Papyrus and both movies built and installed to private staging'
            } finally { $env:XSE_SF_MODS_PATH=$oldMods; $env:XSE_SF_GAME_PATH=$oldGame }
        }
    }
    $runtimeStage = @($report.stages | Where-Object name -eq 'runtime')[0]
    if (-not $RunGame) { $runtimeStage.message = 'Use -RunGame -Interactive for automated real-input game scenarios.' }
    elseif (Test-SmokeHalted) { $runtimeStage.message = 'Offline prerequisites failed; game was not launched.' }
    else {
        Invoke-SmokeStage 'runtime' {
            # Contract with the harness suite: it writes its JSON summary to -ResultPath
            # with completeSuite, automatedPassed and the revision it built from.
            $report.runtime = Join-Path $directory 'runtime-result.json'
            $arguments = @('-NoProfile','-File',$suite,'-Interactive','-ExpectedSettingsProject',$repo,'-ResultPath',$report.runtime)
            if (-not $Release) { $arguments += '-WorkingTree' }
            Invoke-SmokeCommand 'pwsh' $arguments
            $receipt = Get-Content -LiteralPath $report.runtime -Raw | ConvertFrom-Json
            Test-SmokeRuntimeReceipt $receipt $runtimeCases $identity.sha256
            if ($Release -and $receipt.revision -cne $revision) { throw 'Runtime suite tested a different commit than this candidate.' }
            $script:stage.message = "$($receipt.runs.Count) fresh game cases passed; $($report.runtime)"
        }
    }
    Invoke-SmokeStage 'source-unchanged' {
        if ((Get-SmokeSourceIdentity $repo).sha256 -cne $identity.sha256) { throw '[blocked] Source changed during this run; rerun against fixed content.' }
        if ($Release) { $null = Test-ReleaseArchive $Manifest }
    }
    $exitCode = if (@($report.stages | Where-Object status -eq 'blocked').Count) { 2 }
        elseif (@($report.stages | Where-Object status -eq 'failed').Count) { 1 } else { 0 }
    $report.automatedPassed = $exitCode -eq 0
    $report.completeAutomatedSuite = $report.automatedPassed -and [bool]$RunGame
    $report.outcome = if ($exitCode -eq 2) { 'blocked' } elseif ($exitCode -eq 1) { 'failed' }
        elseif ($RunGame) { 'automated-passed-acceptance-gaps-open' } else { 'offline-passed' }
} catch {
    $report.outcome = 'blocked'; $report.unverified += $_.Exception.Message
    Write-Warning $_.Exception.Message
} finally {
    $report.finishedUtc = [DateTime]::UtcNow.ToString('o')
    Save-SmokeReport $report $directory
    if ($lock) { $lock.Dispose() }
    Pop-Location
    Write-Host "Report: $(Join-Path $directory 'report.md')"
}
exit $exitCode
