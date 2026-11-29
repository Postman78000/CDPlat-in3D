<#
.SYNOPSIS
Lance le lecteur CD sous Windows (paquet installé ou arbre de build).
.EXAMPLE
.\lanceur.ps1 -Fullscreen -Device E:
#>
param(
    [string]$Device,
    [switch]$Fullscreen,
    [switch]$VerboseLog
)

$ErrorActionPreference = 'Stop'

$candidates = @(
    (Join-Path $PSScriptRoot 'cdplayer.exe'),
    (Join-Path $PSScriptRoot 'build\windows-msvc-release\cdplayer.exe'),
    (Join-Path $PSScriptRoot 'build\windows-msvc-debug\cdplayer.exe')
)
$executable = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $executable) {
    throw "cdplayer.exe introuvable. Construisez le projet (docs\README_BUILD.md)."
}

$arguments = @()
if ($Device) { $arguments += @('--device', $Device) }
if ($Fullscreen) { $arguments += '--fullscreen' }
if ($VerboseLog) { $arguments += '--verbose' }

$start = @{ FilePath = $executable; WorkingDirectory = (Split-Path $executable) }
if ($arguments) { $start.ArgumentList = $arguments }
Start-Process @start
