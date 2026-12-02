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
$gamepad = $Device -eq 'SimulatedGamepad'
# The fixture records queue edges per device; the armed controller fixture translates W to a right-stick click.
$edgeField = switch ($Device) { 'Keyboard' { 'forwardEdges' } 'Mouse' { 'rightMouseEdges' } default { 'gamepadQueueEdges' } }
$key = switch ($Device) { 'Keyboard' { 87 } 'Mouse' { 2 } default { 128 } }

# Sends one press of the device under test; returns its queue edges and the fixture callbacks it fired.
function Read-Press([int]$HoldMs) {
    $before = Get-SettingsState
    if ($Device -eq 'Mouse') { $null = Invoke-Input 'click' @('--button','right','--at-cursor','--hold-ms',[string]$HoldMs) }
    else { Send-Key 87 $HoldMs }
    $after = Wait-Observed "$Device release reached Starfield" { Get-SettingsState } {
        param($s)
        $s.ContainsKey($edgeField) -and @($s[$edgeField] | Where-Object {
            $_.observedAtMs -gt $before.sampledAtMs -and $_.value -eq 0
        }).Count -gt 0
    } 6
    $edges = @($after[$edgeField] | Where-Object observedAtMs -gt $before.sampledAtMs)
    # Mouse and controller count every hotkey callback; W can also reach unrelated keyboard hotkeys, so keyboard counts the fixture's.
    $callbacks = @($after.acceptance.records | Where-Object {
        $_.sequence -gt $before.acceptance.sequence -and $_.source -eq 'native' -and $_.event -eq 'hotkey' -and
            ($Device -ne 'Keyboard' -or $_.key -in 'primary','secondary')
    } | ForEach-Object key)
    Assert-Test (@($edges | Where-Object value -gt 0).Count -gt 0) "$Device press reached Starfield" $edges
    return @{edges=$edges; callbacks=$callbacks; menuOpen=$after.menuOpen}
}

# The same conflict table runs on every device and ends with Settings open from a held press.
# -Names reruns selected modes later; the baseline's vanilla binding is kept for them.
function Test-ContextModes([string[]]$Names) {
    $modes = @(
        @{name='baseline'; primary=$false; secondary=$false},
        @{name='one-listener conflict'; primary=$true; secondary=$true},
        @{name='secondary alone'; primary=$false; secondary=$true; listenToSecondary=$true},
        @{name='two-listener conflict'; primary=$true; secondary=$true},
        @{name='primary opens menu'; primary=$true; secondary=$false}
    )
    foreach ($mode in $modes) {
        if ($Names -and $mode.name -notin $Names) { continue }
        $opening = $mode.name -eq 'primary opens menu'
        Invoke-SettingsProbe 'contextHotkeys' @{key=$key; gamepad=$gamepad; simulateRightStick=$gamepad; primary=$mode.primary; secondary=$mode.secondary;
            listenToSecondary=[bool]$mode['listenToSecondary']; openMenu=$opening}
        $press = Read-Press $(if ($opening) { 950 } elseif ($Device -eq 'Keyboard') { 450 } else { 250 })
        $down = @($press.edges | Where-Object value -gt 0)
        $up = @($press.edges | Where-Object value -eq 0)
        if ($gamepad) {
            Assert-Test (@($press.edges | Where-Object disabled -eq $true).Count -eq 0) 'Controller edges remain enabled in the Starfield queue' $press
        }
        if ($mode.name -eq 'baseline') {
            $script:vanillaDown = $down[0].userEvent
            $script:vanillaUp = $up[0].userEvent
            Assert-Test ($script:vanillaDown -and $script:vanillaUp -and $script:vanillaDown -notlike 'osfcontexttest/*' -and
                $script:vanillaUp -notlike 'osfcontexttest/*' -and $press.callbacks.Count -eq 0) "$Device has an observed vanilla binding" $press
            if ($Device -eq 'Keyboard') { Assert-Test ($script:vanillaDown -ceq 'Forward' -and $script:vanillaUp -ceq 'Forward') 'W is bound to Forward' $press }
        } elseif ($mode.primary -and $mode.secondary) {
            Assert-Test ($press.callbacks.Count -eq 0 -and @($down | Where-Object userEvent -cne $script:vanillaDown).Count -eq 0 -and
                @($up | Where-Object userEvent -cne $script:vanillaUp).Count -eq 0) "$Device $($mode.name) preserves the vanilla press and release" $press
        } else {
            $id = if ($opening) { 'primary' } else { 'secondary' }
            Assert-Test ($press.callbacks.Count -eq 1 -and $press.callbacks[0] -ceq $id -and
                @($press.edges | Where-Object userEvent -cne "osfcontexttest/$id").Count -eq 0) "$Device $id owns the gesture and fires once" $press
            if ($opening) {
                Assert-Test ($press.menuOpen -and @($down | Where-Object menuOpen -eq $false).Count -gt 0 -and
                    @($up | Where-Object menuOpen -eq $true).Count -gt 0) "$Device release remains claimed after Settings opens" $press
                $null = Wait-SettingsReady
                $null = Save-Capture "$Device-context-menu"
            }
        }
    }
}

$lock = [IO.File]::Open((Join-Path $script:StateRoot 'runner.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
$outcome = 'blocked'
$message = 'Setup incomplete'
try {
    if (@(Get-GameProcess).Count) { throw 'Starfield is already running.' }
    $null = Start-RunArtifacts 'ContextHotkeys'
    Copy-Item -LiteralPath $PSCommandPath -Destination $script:Run.path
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
        schemaVersion=1; title='Context test'
        hotkeys=@{primary=@{label='first'; context='Context test'; key='first'}; secondary=@{label='second'; context='Context test'; key='second'}}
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
    if ($Device -ne 'Keyboard') { Add-Evidence 'devices' 'XInput controller slots at scenario start' $state.acceptance.controllers }
    Test-ContextModes
    if ($Device -ne 'Keyboard') {
        $outcome='passed'
        $message="$Device conflicts and release across Settings open passed."
        return
    }
    # Keyboard only: Settings is open from the held W, and the next W gesture belongs to the menu.
    $press = Read-Press 180
    Assert-Test ($press.callbacks.Count -eq 0 -and $press.menuOpen -and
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
    # After Settings has opened and closed, W must not stay claimed: rerun two modes in gameplay.
    Test-ContextModes 'secondary alone','two-listener conflict'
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
