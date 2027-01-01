$ErrorActionPreference = 'Stop'

$packageArgs = @{
  packageName    = $env:ChocolateyPackageName
  fileType       = 'exe'
  url64bit       = 'https://github.com/muhammetalisongur/Monilux/releases/download/v1.0.2/Monilux-1.0.2-setup.exe'
  checksum64     = 'c1e17c3e70d998ece4677efd948d2d8f577cfd68e34142c632cd932020616131'
  checksumType64 = 'sha256'
  softwareName   = 'Monilux'
  silentArgs     = '/S'
  validExitCodes = @(0)
}
Install-ChocolateyPackage @packageArgs
