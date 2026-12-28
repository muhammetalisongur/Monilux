# Packs a finished release build: build\programs holds what is signed first, build\package what
# people download.
#   programs   Monilux.exe and its uninstaller
#   packages   the installer and the zip, from build\programs
#   sums       SHA256SUMS.txt
#   store      the package for the Microsoft Store, in build\store; the Store signs it itself
param(
    [Parameter(Mandatory)][string]$Version,
    [string]$MakeNsis = 'makensis',
    # Of the product in Partner Center (Product identity).
    [string]$Identity = 'MuhammetAliSongur.Monilux',
    [string]$Publisher = 'CN=C2A266AD-20AA-4CFC-80CF-030CB49E35C5',
    [string]$PublisherName = 'Muhammet Ali Songur',
    [string[]]$Step = ('programs', 'packages', 'sums')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$build = Join-Path $root 'build'
$programs = Join-Path $build 'programs'
$package = Join-Path $build 'package'
$script = Join-Path $root 'installer\monilux.nsi'

if ($Step -contains 'programs' -or $Step -contains 'packages') { & (Join-Path $PSScriptRoot 'make-icon.ps1') -SetupOut (Join-Path $build 'setup-side.bmp') }

function Invoke-Nsis([string[]]$Options) {
    & $MakeNsis /V2 /WX "/DVERSION=$Version" @Options $script
    if ($LASTEXITCODE) { throw "makensis failed: $LASTEXITCODE" }
}

if ($Step -contains 'programs') {
    Remove-Item $programs -Recurse -Force -ErrorAction Ignore
    New-Item -ItemType Directory $programs | Out-Null
    Invoke-Nsis "/DUNINSTALLER_OUT=$programs\uninstall.exe"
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
if ($Step -contains 'store') {
    $kit = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\makeappx.exe" | Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
    if (-not $kit) { throw 'makeappx.exe comes with the Windows SDK' }
    $store = Join-Path $build 'store'
    $files = Join-Path $store 'files'
    Remove-Item $store -Recurse -Force -ErrorAction Ignore
    New-Item -ItemType Directory $files | Out-Null
    Copy-Item (Join-Path $build 'Release\MoniluxStore.exe') (Join-Path $files 'Monilux.exe')
    Copy-Item (Join-Path $root 'LICENSE') $files
    & (Join-Path $PSScriptRoot 'make-icon.ps1') -StoreOut (Join-Path $files 'images')
    $manifest = Get-Content (Join-Path $root 'installer\AppxManifest.xml') -Raw
    $manifest = $manifest.Replace('@IDENTITY@', $Identity).Replace('@PUBLISHER@', $Publisher).Replace('@PUBLISHER_NAME@', $PublisherName).Replace('@VERSION@', $Version)
    Set-Content (Join-Path $files 'AppxManifest.xml') $manifest -Encoding utf8
    # The index that finds the picture of the right size.
    $makepri = Join-Path $kit.DirectoryName 'makepri.exe'
    & $makepri createconfig /cf "$store\priconfig.xml" /dq en /pv 10.0.0 /o | Out-Null
    # One index for the one package, not one more for each scale.
    $config = [xml](Get-Content "$store\priconfig.xml" -Raw)
    $split = $config.resources.SelectSingleNode('packaging')
    if ($split) { [void]$config.resources.RemoveChild($split) }
    $config.Save("$store\priconfig.xml")
    & $makepri new /pr $files /cf "$store\priconfig.xml" /mn "$files\AppxManifest.xml" /of "$files\resources.pri" /o | Out-Null
    if ($LASTEXITCODE) { throw "makepri failed: $LASTEXITCODE" }
    & $kit.FullName pack /o /d $files /p "$store\Monilux-$Version.msix" | Select-Object -Last 1
    if ($LASTEXITCODE) { throw "makeappx failed: $LASTEXITCODE" }
}
Get-ChildItem $programs, $package, (Join-Path $build 'store') -File -ErrorAction Ignore | ForEach-Object { '{0,10:N0}  {1}' -f $_.Length, $_.Name }
