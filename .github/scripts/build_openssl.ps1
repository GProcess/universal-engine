$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

if (-not $IsWindows -or $env:RUNNER_ARCH -ne "X64" -or
    $env:GITHUB_ACTIONS -ne "true" -or $env:RUNNER_ENVIRONMENT -ne "github-hosted") {
    throw "Expected a hosted x64 Windows producer."
}
. (Join-Path $PSScriptRoot "setup_msvc.ps1")
$work = Join-Path $env:RUNNER_TEMP "ue-ossl-$([guid]::NewGuid().ToString('N').Substring(0,8))"
New-Item -ItemType Directory -Path $work | Out-Null
$tarball = Join-Path $work "openssl-3.5.10.tar.gz"
$signature = "$tarball.asc"
$keys = Join-Path $work "pubkeys.asc"
$sourceUrl = "https://github.com/openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz"
Invoke-WebRequest -Uri $sourceUrl -OutFile $tarball -TimeoutSec 120 -MaximumRetryCount 1
Invoke-WebRequest -Uri "$sourceUrl.asc" -OutFile $signature -TimeoutSec 30 -MaximumRetryCount 1
Invoke-WebRequest -Uri "https://www.openssl-library.org/source/pubkeys.asc" -OutFile $keys -TimeoutSec 30 -MaximumRetryCount 1
python -B (Join-Path $PSScriptRoot "openssl_artifact.py") source $tarball $signature

# Fresh private keyring. Trust the independently documented primary
# fingerprint, not arbitrary user IDs, imported keys or keyserver lookups.
$gpg = (Get-Command gpg.exe -ErrorAction SilentlyContinue).Source
if (-not $gpg) {
    $gpg = Join-Path $env:ProgramFiles "Git/usr/bin/gpg.exe"
}
if (-not (Test-Path -LiteralPath $gpg -PathType Leaf)) { throw "GnuPG unavailable." }
$keyring = Join-Path $work "gnupg"
New-Item -ItemType Directory -Path $keyring | Out-Null
# Git for Windows may provide an MSYS GnuPG which interprets Windows
# absolute paths differently. Use only relative inputs inside the fresh
# work directory, including the explicitly selected isolated keyring.
Push-Location $work
try {
    & $gpg --no-options --homedir ./gnupg --batch --no-auto-key-retrieve --import pubkeys.asc
    $status = @(& $gpg --no-options --homedir ./gnupg --batch --no-auto-key-retrieve --status-fd 1 --verify openssl-3.5.10.tar.gz.asc openssl-3.5.10.tar.gz)
} finally {
    Pop-Location
}
$status | Write-Output
$statusFile = Join-Path $work "signature-status.txt"
$status | Set-Content -LiteralPath $statusFile -Encoding utf8
python -B (Join-Path $PSScriptRoot "openssl_artifact.py") signature $statusFile

# The exact archive is authenticated before unpacking or executing source.
tar -xf $tarball -C $work
$source = Join-Path $work "openssl-3.5.10"
$prefix = Join-Path $work "installed"
$perl = (Get-Command perl.exe).Source
$perlOs = (& $perl -V:osname) -join " "
if ($perlOs -notmatch "MSWin32") {
    throw "Native Windows Perl is required."
}
& $perl -v
nasm -v
$compiler = (Get-Item -LiteralPath (Get-Command cl.exe).Source).VersionInfo.FileVersion
if (-not $compiler) { throw "Missing MSVC compiler identity." }
Write-Output "OpenSSL producer MSVC=$compiler"
Push-Location $source
try {
    & $perl Configure VC-WIN64A shared no-tests --release "--prefix=$prefix" "--openssldir=$prefix/ssl" --libdir=lib
    nmake /NOLOGO build_sw
    nmake /NOLOGO install_sw install_ssldirs
    Copy-Item -LiteralPath "LICENSE.txt" -Destination (Join-Path $prefix "LICENSE.txt")
} finally {
    Pop-Location
}
$env:OPENSSL_CONF = Join-Path $prefix "ssl/openssl.cnf"
$env:OPENSSL_MODULES = Join-Path $prefix "lib/ossl-modules"
$env:OPENSSL_ENGINES = Join-Path $prefix "lib/engines-3"
$exe = Join-Path $prefix "bin/openssl.exe"
$version = & $exe version
if ($version -notmatch '^OpenSSL 3[.]5[.]10(?:\s|$)') { throw "Wrong built OpenSSL version: $version" }
& $exe version -a
& $exe list -providers
$stage = Join-Path $env:RUNNER_TEMP "ue-openssl-stage"
python -B (Join-Path $PSScriptRoot "openssl_artifact.py") prepare $prefix $stage $compiler $statusFile
"stage=$stage" >> $env:GITHUB_OUTPUT
