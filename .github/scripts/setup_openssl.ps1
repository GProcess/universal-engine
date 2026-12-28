$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

function Get-HostedOpenSsl {
    if ($env:RUNNER_ARCH -ne "X64" -or -not [Environment]::Is64BitOperatingSystem -or
        -not $env:RUNNER_TEMP -or -not $env:GITHUB_ENV -or -not $env:GITHUB_PATH -or
        -not $env:UE_OPENSSL_ARTIFACT_ID -or -not $env:UE_OPENSSL_ARTIFACT_DIGEST -or
        -not $env:UE_OPENSSL_PROVIDER_RUN -or -not $env:UE_OPENSSL_PROVIDER_ATTEMPT) {
        throw "Expected exact hosted Windows OpenSSL provider artifact."
    }
    $root = Join-Path $env:RUNNER_TEMP "ue-ossl-$([guid]::NewGuid().ToString('N').Substring(0,8))"
    python -B (Join-Path $PSScriptRoot "openssl_artifact.py") consume $env:UE_OPENSSL_ARTIFACT_ID $env:UE_OPENSSL_ARTIFACT_DIGEST $root | Write-Host
    Remove-Item Env:GH_TOKEN -ErrorAction SilentlyContinue
    return $root
}

function Test-HostedOpenSsl($root) {
    $bin = Join-Path $root "bin"
    $env:OPENSSL_ROOT_DIR = $root
    $env:OPENSSL_CONF = Join-Path $root "ssl/openssl.cnf"
    $env:OPENSSL_MODULES = Join-Path $root "lib/ossl-modules"
    $env:OPENSSL_ENGINES = Join-Path $root "lib/engines-3"
    $env:PATH = "$bin;$env:PATH"

    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio/Installer/vswhere.exe"
    $installation = & $vswhere -latest -products "*" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $installation) { throw "Visual Studio not found." }
    & (Join-Path $installation "Common7/Tools/Launch-VsDevShell.ps1") -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
    $env:OPENSSL_ROOT_DIR = $root
    $env:PATH = "$bin;$env:PATH"

    $source = Join-Path $PSScriptRoot "openssl-probe"
    $build = Join-Path (Split-Path -Parent $root) "ue-probe-$([guid]::NewGuid().ToString('N'))"
    cmake -S $source -B $build -G "Ninja Multi-Config" -DCMAKE_CXX_COMPILER=cl "-DOPENSSL_ROOT_DIR=$root" -DOPENSSL_USE_STATIC_LIBS=OFF
    cmake "-DUE_OPENSSL_CACHE=$build/CMakeCache.txt" "-DUE_OPENSSL_ROOT=$root" -P (Join-Path $PSScriptRoot "../../cmake/QualificationOpenSSL.cmake")
    foreach ($config in @("Debug", "Release")) {
        cmake --build $build --config $config
        $executable = Join-Path $build "$config/ue-openssl-probe.exe"
        & $executable $root
        "UE_QUALIFICATION_OPENSSL_PROBE_$($config.ToUpperInvariant())=$executable" >> $env:GITHUB_ENV
    }
    "UE_QUALIFICATION_OPENSSL_ROOT=$root" >> $env:GITHUB_ENV
    "OPENSSL_CONF=$env:OPENSSL_CONF" >> $env:GITHUB_ENV
    "OPENSSL_MODULES=$env:OPENSSL_MODULES" >> $env:GITHUB_ENV
    "OPENSSL_ENGINES=$env:OPENSSL_ENGINES" >> $env:GITHUB_ENV
}

if ($IsWindows) {
    $hosted = $env:GITHUB_ACTIONS -eq "true" -and $env:RUNNER_ENVIRONMENT -eq "github-hosted"
    if ($hosted) {
        $root = Get-HostedOpenSsl
    } else {
        $roots = @(
            $env:OPENSSL_ROOT_DIR,
            (Join-Path $env:ProgramFiles "OpenSSL-Win64"),
            (Join-Path $env:ProgramFiles "OpenSSL")
        ) | Where-Object { $_ -and (Test-Path (Join-Path $_ "include/openssl/ssl.h")) }
        $root = $roots | Select-Object -First 1
    }
    if (-not $root) { throw "OpenSSL development installation not found." }
    $bin = Join-Path $root "bin"
    $openssl = Join-Path $bin "openssl.exe"
    if (-not (Test-Path $openssl)) { throw "OpenSSL executable not found." }
    if ($hosted) {
        Test-HostedOpenSsl $root
    }
    $version = & $openssl version
    if ($version -notmatch '^OpenSSL 3[.]') { throw "OpenSSL 3.x required: $version" }
    if ($hosted -and $version -notmatch '^OpenSSL 3[.]5[.]10(?:\s|$)') {
        throw "The exact qualified LTS version is required: $version"
    }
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
    Remove-Item Env:GH_TOKEN -ErrorAction SilentlyContinue
    if ($env:GITHUB_ACTIONS -eq "true" -and $env:RUNNER_ENVIRONMENT -eq "github-hosted") {
        bash (Join-Path $PSScriptRoot "install_ubuntu_packages.sh") openssl
    }
    pkg-config --atleast-version=3.0 openssl
    pkg-config --modversion openssl
} else {
    throw "Unsupported remote qualification platform."
}
