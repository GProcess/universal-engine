$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

function Get-HostedOpenSsl {
    if ($env:RUNNER_ARCH -ne "X64" -or -not [Environment]::Is64BitOperatingSystem -or
        -not $env:RUNNER_TEMP -or -not $env:GITHUB_ENV -or -not $env:GITHUB_PATH) {
        throw "Expected a hosted x64 Windows qualification runner."
    }

    # Full x64 development kit, not the Light edition. The publisher's hash
    # inventory is recorded in the RC-0895-02 decision. No mutable latest URL.
    $expectedHash = "de2ed29c29fc2ad9ebfc2dc8cc76f1e4a4c413a265e49bec2532b49f21719042"
    $work = Join-Path $env:RUNNER_TEMP "ue-openssl-$([guid]::NewGuid().ToString('N'))"
    $image = Join-Path $work "image"
    New-Item -ItemType Directory -Path $image | Out-Null
    $msi = Join-Path $work "Win64OpenSSL-3_5_10.msi"
    Invoke-WebRequest -Uri "https://slproweb.com/download/Win64OpenSSL-3_5_10.msi" -OutFile $msi -TimeoutSec 120 -MaximumRetryCount 1
    $digest = (Get-FileHash -LiteralPath $msi -Algorithm SHA256).Hash
    if ((Get-Item -LiteralPath $msi).Length -ne 297844736 -or $digest -ne $expectedHash) {
        throw "OpenSSL development kit size or SHA-256 mismatch."
    }
    $signature = Get-AuthenticodeSignature -LiteralPath $msi
    # Report the public certificate identity and verification outcome even on
    # refusal. A matching digest does not replace publisher authentication.
    Write-Host "OpenSSL development kit verified size and SHA256=$digest"
    Write-Host "Authenticode status=$($signature.Status); message=$($signature.StatusMessage)"
    if ($signature.SignerCertificate) {
        Write-Host "Authenticode subject=$($signature.SignerCertificate.Subject)"
        Write-Host "Authenticode issuer=$($signature.SignerCertificate.Issuer)"
        Write-Host "Authenticode thumbprint=$($signature.SignerCertificate.Thumbprint)"
    }
    if ($signature.TimeStamperCertificate) {
        Write-Host "Authenticode timestamp issuer=$($signature.TimeStamperCertificate.Issuer)"
    }
    if ($signature.Status -ne "Valid" -or -not $signature.SignerCertificate -or
        $signature.SignerCertificate.Subject -notmatch 'Shining Light Productions') {
        throw "OpenSSL development kit publisher signature not verified."
    }
    Write-Host "OpenSSL development kit SHA256=$digest; signer=$($signature.SignerCertificate.Subject)"

    # An administrative image is extracted into the disposable job directory.
    # Do not install, uninstall, or alter machine-wide OpenSSL configuration.
    $log = Join-Path $work "extract.log"
    $arguments = @("/a", ('"{0}"' -f $msi), "/qn", "/norestart",
        ('TARGETDIR="{0}"' -f $image), "/l*v", ('"{0}"' -f $log))
    $process = Start-Process -FilePath (Join-Path $env:SystemRoot "System32/msiexec.exe") -ArgumentList $arguments -Wait -PassThru
    if ($process.ExitCode -ne 0) {
        throw "OpenSSL administrative extraction failed: $($process.ExitCode)"
    }

    $roots = @(Get-ChildItem -LiteralPath $image -File -Recurse -Filter "ssl.h" |
        Where-Object { $_.Directory.Name -eq "openssl" -and $_.Directory.Parent.Name -eq "include" } |
        ForEach-Object { $_.Directory.Parent.Parent.FullName } |
        Where-Object { Test-Path -LiteralPath (Join-Path $_ "bin/openssl.exe") -PathType Leaf } |
        Sort-Object -Unique)
    if ($roots.Count -ne 1) { throw "Expected one extracted OpenSSL development root." }
    return $roots[0]
}

function Test-HostedOpenSsl($root) {
    $bin = Join-Path $root "bin"
    $env:OPENSSL_ROOT_DIR = $root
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
    if ($env:GITHUB_ACTIONS -eq "true" -and $env:RUNNER_ENVIRONMENT -eq "github-hosted") {
        bash (Join-Path $PSScriptRoot "install_ubuntu_packages.sh") openssl
    }
    pkg-config --atleast-version=3.0 openssl
    pkg-config --modversion openssl
} else {
    throw "Unsupported remote qualification platform."
}
