# Downloads NSIS and checks it; for build machines that do not have it.
param([Parameter(Mandatory)][string]$Folder)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$version = '3.13'
$sha256 = 'ba63dffc4410ee89193e1cb5a41989991bd77c61068da17e3156d136b7b0b3d8'

$zip = Join-Path ([IO.Path]::GetTempPath()) "nsis-$version.zip"
Invoke-WebRequest "https://downloads.sourceforge.net/project/nsis/NSIS%203/$version/nsis-$version.zip" -OutFile $zip -MaximumRetryCount 5 -RetryIntervalSec 10 -UserAgent 'curl/8'
if ((Get-FileHash $zip).Hash -ne $sha256) { throw 'The NSIS download is not the expected file' }
$unpacked = "$Folder.tmp"
Expand-Archive $zip $unpacked -Force
Move-Item (Join-Path $unpacked "nsis-$version") $Folder
Remove-Item $unpacked, $zip -Recurse
