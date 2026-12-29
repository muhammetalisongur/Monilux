$ErrorActionPreference = 'Stop'

$key = Get-UninstallRegistryKey -SoftwareName 'Monilux' | Select-Object -First 1
if (-not $key) {
  Write-Warning 'Monilux has already been uninstalled.'
  return
}
$packageArgs = @{
  packageName    = $env:ChocolateyPackageName
  fileType       = 'exe'
  file           = $key.UninstallString.Trim('"')
  silentArgs     = '/S'
  validExitCodes = @(0)
}
Uninstall-ChocolateyPackage @packageArgs

# The uninstaller goes on in a copy of itself after the first process has ended.
for ($i = 0; $i -lt 60 -and (Test-Path $key.PSPath); $i++) { Start-Sleep -Milliseconds 500 }
if (Test-Path $key.PSPath) { throw 'Monilux could not be uninstalled.' }
