#requires -Version 7.2
# Run the real profiler entry point using a harness that only records simulated launches.
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$scratch = Join-Path $repo ('build/tests/profile-runtime/' + [guid]::NewGuid().ToString('N'))
foreach ($dir in 'scripts','scenarios','state') { [IO.Directory]::CreateDirectory((Join-Path $scratch $dir)) | Out-Null }
foreach ($file in 'scripts/Environment.ps1','scripts/Reports.ps1','scenarios/SettingsAcceptance.ps1') {
    [IO.File]::WriteAllText((Join-Path $scratch $file), '')
}
@'
Set-StrictMode -Version Latest
$script:Session = $null
$script:Run = $null
$script:Config = @{MO2=$casePath}
$script:FixtureRoot = $script:SaveRoot = $script:StateRoot = $script:ProfileRoot = $casePath
function Get-GameProcess { if ($caseName -eq 'existing') { 'prior game' } }
function Start-RunArtifacts { $script:Run = @{path=$casePath;id='fixture'} }
function Initialize-Harness {}
function Prepare-SettingsFixtures {}
function New-TemporaryMO2Directory {}
function Copy-Tree {}
function Write-JsonFile($path, $data) { $data | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $path }
function Read-JsonFile($path) { if (Test-Path -LiteralPath $path) { Get-Content -LiteralPath $path -Raw | ConvertFrom-Json -AsHashtable } }
function Start-TestGame {
    if ($caseName -eq 'unclaimed') { throw '[failed] Startup timed out before handshake' }
    $script:Session = @{pid=123;processStartFileTime='456';launchToken='this-run'}
    Write-JsonFile (Join-Path $casePath 'owner.json') $script:Session
    if ($caseName -eq 'startup') { throw '[failed] Startup timed out after handshake' }
}
function Stop-TestGame {
    Add-Content -LiteralPath (Join-Path $casePath 'stops.txt') -Value 'stop'
    if ($caseName -in 'cleanup','failed-cleanup') { throw 'simulated stop failure' }
}
function Finish-RunArtifacts($outcome, $message) { Write-JsonFile (Join-Path $casePath 'result.json') @{outcome=$outcome;message=$message} }
function Wait-Observed {
    if ($caseName -eq 'timeout') { throw '[failed] Timed out waiting for loaded idle progression' }
    return @{ui=@{}}
}
function Get-SettingsState {
    if ($caseName -eq 'disconnected') { throw '[blocked] Owned game has exited.' }
    $dropped = [int]($caseName -in 'failed','failed-cleanup')
    return @{acceptance=@{records=@(@{sequence=1})};performance=@{dropped=$dropped}}
}
function Invoke-SettingsProbe {}
function Add-Evidence {}
function Save-Capture {}
function Invoke-ConsoleCommand {}
function Start-Sleep {}
function Assert-Test([bool]$condition, [string]$message, $data) {
    if (-not $condition) { throw "[failed] $message" }
    if ($caseName -eq 'changed') { Write-JsonFile (Join-Path $casePath 'owner.json') @{pid=123;processStartFileTime='456';launchToken='other-run'} }
}
'@ | Set-Content -LiteralPath (Join-Path $scratch 'scripts/Common.ps1')

function Test-ProfileCase([string]$caseName, [string]$expected, [bool]$stop, [string]$detail) {
    $casePath = Join-Path $scratch $caseName
    [IO.Directory]::CreateDirectory($casePath) | Out-Null
    $caught = ''
    try { & (Join-Path $repo 'tools/profile-runtime.ps1') -Harness $scratch -Label test -Cycles 1 }
    catch { $caught = $_.Exception.Message }
    if (($expected -eq 'passed') -ne ($caught -eq '')) { throw "$caseName returned an unexpected result: $caught" }
    $stops = Join-Path $casePath 'stops.txt'
    $stopCount = if (Test-Path -LiteralPath $stops) { @(Get-Content -LiteralPath $stops).Count } else { 0 }
    if ($stopCount -ne [int]$stop) { throw "$caseName attempted to stop a session $stopCount times" }
    $receipt = Join-Path $casePath 'result.json'
    if ($caseName -eq 'existing') {
        if ((Test-Path -LiteralPath $receipt) -or $caught -notlike "*$detail*") { throw "Unexpected preflight result: $caught" }
    } else {
        $result = Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json
        if ($result.outcome -ne $expected -or $result.message -notlike "*$detail*") {
            throw "Incorrect $caseName receipt: $($result | ConvertTo-Json -Compress)"
        }
    }
}
Test-ProfileCase 'existing' 'blocked' $false 'already running'
Test-ProfileCase 'unclaimed' 'blocked' $false 'before handshake'
Test-ProfileCase 'startup' 'blocked' $true 'after handshake'
Test-ProfileCase 'success' 'passed' $true 'completed'
Test-ProfileCase 'failed' 'failed' $true 'Profiler aggregation lost no scope records'
Test-ProfileCase 'timeout' 'failed' $true 'Timed out waiting for loaded idle progression'
Test-ProfileCase 'disconnected' 'blocked' $true 'Owned game has exited'
Test-ProfileCase 'cleanup' 'blocked' $true 'simulated stop failure'
Test-ProfileCase 'failed-cleanup' 'failed' $true 'Profiler aggregation lost no scope records*Cleanup also failed*simulated stop failure'
Test-ProfileCase 'changed' 'blocked' $false 'ownership changed'
Write-Host 'PASS runtime profiler ownership, startup, scenario and cleanup result checks.'
