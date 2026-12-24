$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

if ($IsWindows) {
    $roots = @(
        $env:OPENSSL_ROOT_DIR,
        (Join-Path $env:ProgramFiles "OpenSSL-Win64"),
        (Join-Path $env:ProgramFiles "OpenSSL")
    ) | Where-Object { $_ -and (Test-Path (Join-Path $_ "include/openssl/ssl.h")) }
    $root = $roots | Select-Object -First 1
    if (-not $root) { throw "OpenSSL development installation not found." }
    $bin = Join-Path $root "bin"
    $openssl = Join-Path $bin "openssl.exe"
    if (-not (Test-Path $openssl)) { throw "OpenSSL executable not found." }
    $version = & $openssl version
    if ($version -notmatch '^OpenSSL 3[.]') { throw "OpenSSL 3.x required: $version" }
    "OPENSSL_ROOT_DIR=$root" >> $env:GITHUB_ENV
    $bin >> $env:GITHUB_PATH
    Write-Output $version
    foreach ($pattern in @("libcrypto-3*.dll", "libssl-3*.dll")) {
        foreach ($file in (Get-ChildItem -LiteralPath $bin -File -Filter $pattern)) {
            $digest = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
            Write-Output "OpenSSL runtime candidate $($file.Name) SHA256=$digest"
        }
    }
} elseif ($IsLinux) {
    if ($env:GITHUB_ACTIONS -eq "true" -and $env:RUNNER_ENVIRONMENT -eq "github-hosted") {
        bash (Join-Path $PSScriptRoot "install_ubuntu_packages.sh") openssl
    }
    pkg-config --atleast-version=3.0 openssl
    pkg-config --modversion openssl
} else {
    throw "Unsupported remote qualification platform."
}
