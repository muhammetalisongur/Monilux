$ErrorActionPreference = 'Stop'

$packageArgs = @{
  packageName    = $env:ChocolateyPackageName
  fileType       = 'exe'
  url64bit       = 'https://github.com/muhammetalisongur/Monilux/releases/download/v1.0.1/Monilux-1.0.1-setup.exe'
  checksum64     = 'b416ef0a3ab39a790c1e9046a97ecc8d76a1366044b792ca7cdccdb5fa2fac3d'
  checksumType64 = 'sha256'
  softwareName   = 'Monilux'
  silentArgs     = '/S'
  validExitCodes = @(0)
}
Install-ChocolateyPackage @packageArgs
