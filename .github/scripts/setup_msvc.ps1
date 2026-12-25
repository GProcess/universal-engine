$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

$vswhere = Join-Path ${env:ProgramFiles(x86)} `
  "Microsoft Visual Studio/Installer/vswhere.exe"

$installationPath = & $vswhere `
  -latest `
  -products "*" `
  -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
  -property installationPath

if (-not $installationPath) {
    throw "Visual Studio installation not found."
}

$devShell = Join-Path $installationPath `
  "Common7/Tools/Launch-VsDevShell.ps1"

& $devShell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
