#requires -Version 7.2
param(
    [Parameter(Mandatory)][string]$StagedSettings,
    [ValidateSet('Keyboard','Mouse','SimulatedGamepad')][string]$Device = 'Keyboard',
    [switch]$Interactive,
    [string]$Harness = (Join-Path $PSScriptRoot '../../../OSF Test Harness')
)
$ErrorActionPreference = 'Stop'
if (-not $Interactive) { throw 'This scenario sends input to Starfield. Use -Interactive.' }
$Harness = (Resolve-Path -LiteralPath $Harness).Path
$StagedSettings = (Resolve-Path -LiteralPath $StagedSettings).Path
$Scenario = 'SettingsSmoke'
. (Join-Path $Harness 'scripts/Common.ps1')
. (Join-Path $Harness 'scripts/Environment.ps1')
. (Join-Path $Harness 'scripts/Reports.ps1')
. (Join-Path $Harness 'scenarios/SettingsAcceptance.ps1')
. (Join-Path $Harness 'scenarios/SettingsSmoke.ps1')
. (Join-Path $PSScriptRoot 'ContextButtonTests.ps1')

function Invoke-ForwardPress([int]$HoldMs) {
    $before = Get-SettingsState
    Send-Key 87 $HoldMs
    $after = Wait-Observed 'W release reached an input handler' { Get-SettingsState } {
        param($s)
        $s.ContainsKey('forwardEdges') -and @($s.forwardEdges | Where-Object {
            $_.observedAtMs -gt $before.sampledAtMs -and $_.value -eq 0
        }).Count -gt 0
    } 5
    $edges = @($after.forwardEdges | Where-Object observedAtMs -gt $before.sampledAtMs)
    $callbacks = @($after.acceptance.records | Where-Object {
        $_.sequence -gt $before.acceptance.sequence -and $_.source -eq 'native' -and $_.event -eq 'hotkey' -and $_.key -in 'primary','secondary'
    })
    return @{edges=$edges; callbacks=$callbacks.Count; menuOpen=$after.menuOpen}
}
function Test-ForwardMapping([string]$label) {
    $press = Invoke-ForwardPress 450
    Assert-Test (@($press.edges | Where-Object { $_.userEvent -ceq 'Forward' -and $_.value -gt 0 }).Count -gt 0 -and
        @($press.edges | Where-Object { $_.userEvent -ceq 'Forward' -and $_.value -eq 0 }).Count -gt 0 -and
        $press.callbacks -eq 0) "W down and up retain Forward with zero callbacks ($label)" $press
}

$lock = [IO.File]::Open((Join-Path $script:StateRoot 'runner.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
$outcome = 'blocked'
$message = 'Setup incomplete'
try {
    if (@(Get-GameProcess).Count) { throw 'Starfield is already running.' }
    $null = Start-RunArtifacts 'ContextHotkeys'
    Copy-Item -LiteralPath $PSCommandPath -Destination $script:Run.path
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ContextButtonTests.ps1') -Destination $script:Run.path
    $profileName = 'OSF Context ' + $script:Run.id
    $privateProfile = Join-Path $script:Config.MO2 ('profiles/' + $profileName)
    New-TemporaryMO2Directory profiles $privateProfile
    Get-ChildItem -LiteralPath $script:ProfileRoot -File | Copy-Item -Destination $privateProfile
    $script:ProfileRoot = $privateProfile
    $script:Config.TestProfile = $profileName
    $script:StateRoot = Join-Path $script:Run.path 'state'
    $script:SaveRoot = Join-Path $script:GameDocuments ($script:SavePrefix + '/' + $script:Run.id)
    if (Test-Path -LiteralPath $script:SaveRoot) { throw 'Expected a fresh save directory.' }
    Write-JsonFile (Join-Path $script:SaveRoot '.osf-test-harness.json') @{harnessRoot=$script:HarnessRoot}
    foreach ($ini in 'StarfieldCustom.ini','Starfield.ini') {
        Set-IniValue (Join-Path $privateProfile $ini) 'General' 'sLocalSavePath' ($script:SavePrefix + '\' + $script:Run.id + '\')
    }
    Set-IniValue (Join-Path $privateProfile 'settings.ini') 'General' 'LocalSaves' 'false'
    $script:HarnessModName = $profileName
    $privateMod = Join-Path $script:ModRoot $profileName
    New-TemporaryMO2Directory mods $privateMod
    Copy-Tree $StagedSettings $privateMod
    $plugins = Join-Path $privateMod 'SFSE/Plugins'
    Copy-Item -LiteralPath (Join-Path $Harness 'build/bin/OSFTestHarness.dll') -Destination $plugins
    Write-JsonFile (Join-Path $plugins 'OSFSettingsTestHarness.json') @{valuesDir=(Join-Path $script:StateRoot 'settings-values')}
    Write-JsonFile (Join-Path $plugins 'OSF/Settings/schemas/osfcontexttest.json') @{
        schemaVersion=1; title='Context test'; contextualHotkeys=@{primary='first'; secondary='second'}
        groups=@{Controls=@(@{key='first';type='key';default=87;allowMouse=$true},@{key='second';type='key';default=87;allowMouse=$true})}
    }
    $list = Join-Path $privateProfile 'modlist.txt'
    $old = @(Get-SettingsHarnessModList ([IO.File]::ReadAllLines($list)) $false)
    $lines = @('+' + $profileName) + @($old | ForEach-Object {
        if ($_ -in '+OSF Test Harness','+OSF Testing - Settings') { '-' + $_.Substring(1) } else { $_ }
    })
    [IO.File]::WriteAllLines($list, $lines)
    $dll = 'SFSE/Plugins/OSFSettings.dll'
    $hash = (Get-FileHash -LiteralPath (Join-Path $StagedSettings $dll)).Hash
    Assert-Test ($hash -eq (Get-FileHash -LiteralPath (Join-Path $privateMod $dll)).Hash) 'Staged and deployed Settings DLL match' $hash
    $null = Start-TestGame -RequiredTestMods @($profileName,$script:AutoLoadModName) -RefocusAfterLoad
    $state = Get-SettingsState
    Assert-Test ($state.ready -and $state.inputAttached -and [IO.Path]::GetFullPath($state.valuesDirectory) -eq
        (Join-Path $script:StateRoot 'settings-values')) 'Instrumented Settings loaded with the private values store' $state.valuesDirectory
    # Startup and Alt-Tab can grant foreground briefly during a window transition.
    $quiet = [Diagnostics.Stopwatch]::StartNew()
    try {
        $null = Wait-Observed 'Game has continuous foreground with Alt released' {
            $window = Invoke-Input 'status' @('--vk','18')
            if (-not $window.foreground -or $window.keyDown) { $quiet.Restart() }
            $window
        } { param($s) $s.foreground -and -not $s.keyDown -and $quiet.Elapsed.TotalSeconds -ge 3 } 120
    } catch {
        if ($_.Exception.Message -like '*Timed out waiting for Game has continuous foreground*') {
            throw '[blocked] Desktop input unavailable before the first test press.'
        }
        throw
    }
    if ($Device -ne 'Keyboard') {
        Add-Evidence 'devices' 'XInput controller slots at scenario start' $state.acceptance.controllers
        Test-ContextButtons
        $outcome='passed'
        $message="$Device conflicts and release across Settings open passed."
        return
    }
    Invoke-SettingsProbe 'contextHotkeys' @{key=87; primary=$false; secondary=$false; openMenu=$false}
    Test-ForwardMapping 'Inactive baseline'
    Invoke-SettingsProbe 'contextHotkeys' @{key=87; primary=$true; secondary=$true; openMenu=$false}
    Test-ForwardMapping 'Two enabled owners with one listener'
    Invoke-SettingsProbe 'contextHotkeys' @{key=87; primary=$true; secondary=$false; openMenu=$true}
    $press = Invoke-ForwardPress 950
    Assert-Test ($press.callbacks -eq 1 -and $press.menuOpen -and
        @($press.edges | Where-Object { $_.value -gt 0 -and -not $_.menuOpen -and $_.userEvent -ceq 'osfcontexttest/primary' }).Count -gt 0 -and
        @($press.edges | Where-Object { $_.value -eq 0 -and $_.menuOpen -and $_.userEvent -ceq 'osfcontexttest/primary' }).Count -gt 0 -and
        @($press.edges | Where-Object { $_.userEvent -cne 'osfcontexttest/primary' }).Count -eq 0) 'Single callback opened Settings during the hold and retained W through release' $press
    $null = Wait-SettingsReady
    $press = Invoke-ForwardPress 180
    Assert-Test ($press.callbacks -eq 0 -and $press.menuOpen -and
        @($press.edges | Where-Object { $_.handler -eq 'menu' -and $_.value -gt 0 }).Count -gt 0 -and
        @($press.edges | Where-Object { $_.handler -eq 'menu' -and $_.value -eq 0 }).Count -gt 0 -and
        @($press.edges | Where-Object { -not $_.menuOpen -or $_.userEvent -cne 'Up' }).Count -eq 0) 'The next W gesture reaches the open menu as Up' $press
    $null = Save-Capture 'context-menu-after-release'
    Invoke-SettingsProbe 'performanceMenu' @{open=$false}
    $null = Wait-Observed 'Gameplay resumed after closing Settings' { Get-GameState } {
        param($s) -not $s.snapshotStale -and $s.pauseRequestCount -eq 0 -and $s.menus.Count -eq 0
    } 10
    Invoke-SettingsProbe 'contextHotkeys' @{key=9; primary=$true; secondary=$true; openMenu=$false}
    $sequence = (Get-SettingsState).acceptance.sequence
    Send-Key 9
    $null = Wait-Observed 'Conflicted Tab opens the native Data Menu' { Get-GameState } {
        param($s) -not $s.snapshotStale -and 'DataMenu' -in $s.menus -and $s.pauseRequestCount -gt 0
    } 8
    $records=(Get-SettingsState).acceptance.records
    Assert-Test (@($records | Where-Object { $_.sequence -gt $sequence -and $_.event -eq 'hotkey' }).Count -eq 0) 'Opening the Data Menu under conflict fired zero callbacks'
    $null = Save-Capture 'conflicted-tab-data-menu'
    Send-Key 9
    $null = Wait-Observed 'Vanilla Data Menu closed' { Get-GameState } {
        param($s) -not $s.snapshotStale -and $s.pauseRequestCount -eq 0 -and $s.menus.Count -eq 0
    } 8
    Invoke-SettingsProbe 'contextHotkeys' @{key=87; primary=$false; secondary=$true; listenToSecondary=$true; openMenu=$false}
    $press = Invoke-ForwardPress 180
    Assert-Test ($press.callbacks -eq 1 -and @($press.edges | Where-Object userEvent -cne 'osfcontexttest/secondary').Count -eq 0) 'Secondary listener fires alone' $press
    Invoke-SettingsProbe 'contextHotkeys' @{key=87; primary=$true; secondary=$true; openMenu=$false}
    Test-ForwardMapping 'Two enabled owners with two listeners'
    $outcome='passed'
    $message='Live conflict passthrough, native Data Menu activation, callback dispatch and release across Settings open passed.'
} catch {
    $message=$_.Exception.Message
    if ($message.StartsWith('[failed]')) { $outcome='failed' }
    throw
} finally {
    try { if ($script:Session) { Stop-TestGame } }
    catch { $outcome='blocked'; $message="Owned session cleanup failed: $_"; throw }
    finally {
        try { if ($script:Run) { Finish-RunArtifacts $outcome $message } }
        finally { $lock.Dispose() }
    }
}
