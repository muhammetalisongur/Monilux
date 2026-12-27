# Packs a finished release build: build\programs holds what is signed first, build\package what
# people download.
#   programs   Monilux.exe and its uninstaller
#   packages   the installer and the zip, from build\programs
#   sums       SHA256SUMS.txt
param(
    [Parameter(Mandatory)][string]$Version,
    [string]$MakeNsis = 'makensis',
    [string[]]$Step = ('programs', 'packages', 'sums')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$build = Join-Path $root 'build'
$programs = Join-Path $build 'programs'
$package = Join-Path $build 'package'
$script = Join-Path $root 'installer\monilux.nsi'

function Invoke-Nsis([string[]]$Options) {
    & $MakeNsis /V2 /WX "/DVERSION=$Version" @Options $script
    if ($LASTEXITCODE) { throw "makensis failed: $LASTEXITCODE" }
}

if ($Step -contains 'programs') {
    Remove-Item $programs -Recurse -Force -ErrorAction Ignore
    New-Item -ItemType Directory $programs | Out-Null
    Invoke-Nsis '/DUNINSTALLER_ONLY'
    Start-Process (Join-Path $build 'write-uninstaller.exe') -Wait
    Move-Item (Join-Path $build 'uninstall.exe') $programs
    Copy-Item (Join-Path $build 'Release\Monilux.exe') $programs
}
if ($Step -contains 'packages') {
    Remove-Item $package -Recurse -Force -ErrorAction Ignore
    New-Item -ItemType Directory $package | Out-Null
    Invoke-Nsis "/DPROGRAM=$programs\Monilux.exe", "/DUNINSTALLER=$programs\uninstall.exe"
    Move-Item (Join-Path $build "Monilux-$Version-setup.exe") $package
    Compress-Archive (Join-Path $programs 'Monilux.exe'), (Join-Path $root 'LICENSE') (Join-Path $package "Monilux-$Version-portable.zip")
}
if ($Step -contains 'sums') {
    $lines = Get-ChildItem $package -File | Where-Object Name -ne 'SHA256SUMS.txt' |
        ForEach-Object { (Get-FileHash $_.FullName).Hash.ToLower() + '  ' + $_.Name }
    Set-Content (Join-Path $package 'SHA256SUMS.txt') $lines
}
Get-ChildItem $programs, $package -File -ErrorAction Ignore | ForEach-Object { '{0,10:N0}  {1}' -f $_.Length, $_.Name }
