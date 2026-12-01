function Read-ContextButtonPress([int]$holdMs) {
    $before = Get-SettingsState
    if ($Device -eq 'Mouse') {
        $null = Invoke-Input 'click' @('--button','right','--at-cursor','--hold-ms',[string]$holdMs)
    } else { Send-Key 87 $holdMs } # The armed fixture translates W to a right-stick click.
    $after = Wait-Observed "$Device button release reached Starfield" { Get-SettingsState } {
        param($s)
        $s.ContainsKey($edgeField) -and @($s[$edgeField] | Where-Object {
            $_.observedAtMs -gt $before.sampledAtMs -and $_.value -eq 0
        }).Count -gt 0
    } 6
    $edges = @($after[$edgeField] | Where-Object observedAtMs -gt $before.sampledAtMs)
    $callbacks = @($after.acceptance.records | Where-Object {
        $_.sequence -gt $before.acceptance.sequence -and $_.source -eq 'native' -and $_.event -eq 'hotkey'
    } | ForEach-Object key)
    Assert-Test (@($edges | Where-Object value -gt 0).Count -gt 0) "$Device button down reached Starfield" $edges
    return @{edges=$edges; callbacks=$callbacks; menuOpen=$after.menuOpen}
}

function Test-ContextButtons {
    $gamepad = $Device -eq 'SimulatedGamepad'
    $edgeField = if ($gamepad) { 'gamepadQueueEdges' } else { 'rightMouseEdges' }
    $key = if ($gamepad) { 128 } else { 2 }
    $modes = @(
        @{name='baseline'; primary=$false; secondary=$false},
        @{name='one-listener conflict'; primary=$true; secondary=$true},
        @{name='secondary alone'; primary=$false; secondary=$true; listenToSecondary=$true},
        @{name='two-listener conflict'; primary=$true; secondary=$true},
        @{name='primary opens menu'; primary=$true; secondary=$false}
    )
    foreach ($mode in $modes) {
        $opening = $mode.name -eq 'primary opens menu'
        Invoke-SettingsProbe 'contextHotkeys' @{key=$key; gamepad=$gamepad; simulateRightStick=$gamepad; primary=$mode.primary; secondary=$mode.secondary;
            listenToSecondary=[bool]$mode['listenToSecondary']; openMenu=$opening}
        $press = Read-ContextButtonPress $(if ($opening) { 950 } else { 250 })
        $down = @($press.edges | Where-Object value -gt 0)
        $up = @($press.edges | Where-Object value -eq 0)
        if ($gamepad) {
            Assert-Test (@($press.edges | Where-Object disabled -eq $true).Count -eq 0) 'Controller edges remain enabled in the Starfield queue' $press
        }
        if ($mode.name -eq 'baseline') {
            $vanillaDown = $down[0].userEvent
            $vanillaUp = $up[0].userEvent
            Assert-Test ($vanillaDown -and $vanillaUp -and $vanillaDown -notlike 'osfcontexttest/*' -and
                $vanillaUp -notlike 'osfcontexttest/*' -and $press.callbacks.Count -eq 0) "$Device has an observed vanilla binding" $press
        } elseif ($mode.primary -and $mode.secondary) {
            Assert-Test ($press.callbacks.Count -eq 0 -and @($down | Where-Object userEvent -cne $vanillaDown).Count -eq 0 -and
                @($up | Where-Object userEvent -cne $vanillaUp).Count -eq 0) "$Device $($mode.name) preserves the vanilla press and release" $press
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
