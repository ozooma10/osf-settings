#Requires -Version 7.0
[CmdletBinding()]
param(
    [switch]$LargeText,
    [string]$ThemeDirectory,
    [switch]$Bindings,
    [switch]$Capture,
    [switch]$Force,
    [string]$ResultPath,
    [string]$InterfaceArchive = 'C:/Program Files (x86)/Steam/steamapps/common/Starfield/Data/Starfield - Interface.ba2'
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'BuildCache.ps1')
$output = Join-Path $repo $(if ($LargeText) { 'build/preview/large' } else { 'build/preview/normal' })
$ruffle = Join-Path $repo 'external/ruffle/ruffle.exe'
if (-not (Test-Path -LiteralPath $ruffle)) { throw 'Run pwsh tools/setup.ps1 -Preview first.' }
$themeArgs = @{}
if ($ThemeDirectory) { $themeArgs.ThemeDirectory = $ThemeDirectory }
& "$PSScriptRoot/preview-menu.ps1" -BuildOnly -Design -Issues -LargeText:$LargeText -InterfaceArchive $InterfaceArchive -Force:$Force @themeArgs
$name = if ($LargeText) { 'large' } else { 'normal' }
$case = if ($Bindings) { 'bindings' } else { 'general' }
$caseName = if ($ThemeDirectory) { 'appearance' } else { $case }
$captureOutput = Join-Path $output $caseName
[IO.Directory]::CreateDirectory($captureOutput) | Out-Null
$stamp = Join-Path $output "$caseName.stamp"
# The receipt lists this case's outputs; the stamp covers it and them, so an edited capture reruns the checks.
$receiptPath = Join-Path $captureOutput 'receipt.json'
[xml]$config = Get-Content -LiteralPath (Join-Path $output 'preview.xml') -Raw
$inputs = @($PSCommandPath, "$PSScriptRoot/BuildCache.ps1", "$output/PreviewHost.swf", "$output/menu.swf", "$output/preview.xml")
$inputs += @($config.preview.libraries.library | ForEach-Object { Join-Path $output $_.url })
$fingerprint = Get-BuildFingerprint -Files $inputs -MetadataFiles @($ruffle) -Values @([string]$LargeText, [string]$Bindings, [string]$Capture)
$receipt = $null
if (-not $Force -and (Test-Path -LiteralPath $receiptPath)) {
    try {
        $receipt = Get-Content -LiteralPath $receiptPath -Raw | ConvertFrom-Json
        if (-not (Test-BuildCache $stamp $fingerprint (@($receiptPath) + @($receipt.outputs)))) { $receipt = $null }
    } catch { $receipt = $null } # A corrupt receipt reruns the checks.
}
if ($receipt) { Write-Host "Reusing preview checks from $($receipt.completedUtc)" }
else {
    # A failed run must not leave an older pass looking current.
    if (Test-Path -LiteralPath $stamp) { Remove-Item -LiteralPath $stamp -Force }
    Get-ChildItem -LiteralPath $captureOutput -File | Remove-Item -Force
    $log = Join-Path $captureOutput "test-$name.log"
    $env:RUST_LOG = 'warn,avm_trace=info'
    $player = Start-Process -FilePath $ruffle -WorkingDirectory $output -WindowStyle Hidden -ArgumentList @(
        '-Pverify=true', "-PverifyBindings=$($Bindings.IsPresent.ToString().ToLowerInvariant())",
        "-PverifyCaptures=$($Capture.IsPresent.ToString().ToLowerInvariant())", '--width', '1280', '--height', '720', '--storage', 'memory',
        '--config', ('"' + (Join-Path $captureOutput 'config') + '"'), '--cache-directory', 'ruffle-cache',
        '--filesystem-access-mode', 'allow', '--dummy-external-interface',
        '--open-url-mode', 'deny', '--tcp-connections', 'deny', 'PreviewHost.swf'
    ) -RedirectStandardOutput $log -RedirectStandardError "$captureOutput/test-$name-errors.log" -PassThru
    try {
        # Captures settle each scene for twelve frames and encode PNGs. The expanded
        # regression sequence needs more total time; each stalled step still fails
        # after two seconds inside PreviewChecks.
        $deadline = (Get-Date).AddSeconds($(if ($Capture) { 60 } else { 30 }))
        $content = [Text.StringBuilder]::new()
        $reader = $null
        do {
            Start-Sleep -Milliseconds 50
            if (-not $reader) {
                $stream = [IO.File]::Open($log, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
                $reader = [IO.StreamReader]::new($stream)
            }
            $chunk = $reader.ReadToEnd()
            $null = $content.Append($chunk)
            # Keep only a short rolling suffix for markers split across writes.
            $tail = $content.ToString([Math]::Max(0, $content.Length - 512), [Math]::Min(512, $content.Length))
        } while ((Get-Date) -lt $deadline -and -not $player.HasExited -and $tail -notmatch '\[verify\] (PASS|FAIL)')
        $content = $content.ToString()
        foreach ($match in [regex]::Matches($content, '\[preview-png:([a-z-]+)\] ([A-Za-z0-9+/=]+)')) {
            $image = Join-Path $captureOutput "$name-$($match.Groups[1].Value).png"
            [IO.File]::WriteAllBytes($image, [Convert]::FromBase64String($match.Groups[2].Value))
        }
        foreach ($match in [regex]::Matches($content, '\[verify\][^\r\n]*')) { Write-Host $match.Value }
        if ($content -notmatch '\[verify\] PASS') { throw "Preview checks failed or timed out. See $log" }
        if ($Capture) { Write-Host "Rendered captures: $captureOutput/$name-*.png" }
    } finally {
        if ($reader) { $reader.Dispose() }
        if (-not $player.HasExited) { $player.Kill() }
        $player.WaitForExit()
        $player.Dispose()
    }

    if ($Capture -and -not @(Get-ChildItem -LiteralPath $captureOutput -Filter '*.png' -File).Count) { throw 'Preview passed without captures.' }
    $receipt = [ordered]@{ completedUtc = [DateTime]::UtcNow.ToString('o')
        outputs = @(Get-ChildItem -LiteralPath $captureOutput -File | Select-Object -ExpandProperty FullName) }
    $receipt | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $receiptPath -Encoding utf8NoBOM
    Save-BuildCache $stamp $fingerprint (@($receiptPath) + $receipt.outputs)
}
if ($ResultPath) { $receipt | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ResultPath -Encoding utf8NoBOM }
