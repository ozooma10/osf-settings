#requires -Version 7.2
# Release validation is the smoke bench in -Release mode; see packaging/RELEASE_VALIDATION.md.
[CmdletBinding()]
param(
    [switch]$RunGame,
    [switch]$Interactive,
    [switch]$Plan,
    [switch]$ForceVerification,
    [string]$Harness,
    [string]$Manifest,
    [string]$Label,
    [string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'test-smoke.ps1') -Release @PSBoundParameters
exit $LASTEXITCODE
