$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
if ($env:GITHUB_ACTIONS -ne "true" -or $env:RUNNER_ENVIRONMENT -ne "github-hosted" -or
    $env:RUNNER_ARCH -ne "X64" -or -not $env:RUNNER_TEMP) {
    throw "Expected a disposable hosted x64 qualification environment."
}
if ($env:UE_COMPILER -notin @("cl", "g++-14", "clang++-19")) { throw "Unexpected compiler." }
if ($IsWindows) {
    if ($env:UE_COMPILER -ne "cl") { throw "Expected MSVC." }
    . (Join-Path $PSScriptRoot "setup_msvc.ps1")
} elseif (-not $IsLinux) {
    throw "Unsupported platform."
}
$work = Join-Path $env:RUNNER_TEMP ("ue-products-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work | Out-Null
$json = Join-Path $work "json.hpp"
cmake "-DUE_HOST_JSON_HEADER:FILEPATH=$json" -P cmake/ProvisionHostJson.cmake

$crypto = @()
if ($IsLinux) {
    $root = Join-Path $work "openssl"
    bash .github/scripts/provision_toolkit_openssl.sh $root
    $prefix = Join-Path $root "installed"
    $env:LD_LIBRARY_PATH = Join-Path $prefix "lib"
    $env:OPENSSL_CONF = Join-Path $prefix "ssl/openssl.cnf"
    $env:OPENSSL_MODULES = Join-Path $prefix "lib/ossl-modules"
    $crypto = @("-DOPENSSL_ROOT_DIR=$prefix", "-DOPENSSL_USE_STATIC_LIBS=OFF")
}
function Invoke-ExactTests($build, [string[]]$names) {
    $expression = "^(" + (($names | ForEach-Object { [regex]::Escape($_) }) -join "|") + ")$"
    $inventory = ctest --test-dir $build -R $expression --show-only=json-v1 | ConvertFrom-Json
    $actual = @($inventory.tests | ForEach-Object { $_.name })
    if ($actual.Count -ne $names.Count -or (Compare-Object $actual $names)) {
        throw "Unexpected optional-product CTest inventory."
    }
    ctest --test-dir $build -R $expression --verbose --no-tests=error
}

$common = @("-DCMAKE_CXX_COMPILER=$env:UE_COMPILER", "-DUE_BUILD_APP=OFF",
    "-DUE_BUILD_HOST=OFF", "-DUE_BUILD_REMOTE_INTERACTION=OFF", "-DUE_BUILD_BENCHMARKS=OFF",
    "-DUE_WARNINGS_AS_ERRORS=ON", "-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF")
$toolkitTargets = @("ue_toolkit_tests", "ue_toolkit_failure_tests")
$toolkitNames = @("ue.toolkit.foundation", "ue.toolkit.provider_failure")
$developmentTargets = @("ue_development_tests", "ue_workspace_tests", "ue_tool_output_tests",
    "ue_tool_request_tests", "ue_tool_admission_tests", "ue_tool_recovery_tests", "ue_tool_completion_tests", "ue_tool_collection_tests", "ue_tool_api_tests", "ue_workspace_tool_tests",
    "ue_native_tool_tests", "ue_tool_evidence_tests")
$developmentNames = @("ue.development.project", "ue.development.workspace",
    "ue.development.tool_output", "ue.development.tool_request", "ue.development.tool_admission",
    "ue.development.tool_recovery", "ue.development.tool_completion", "ue.development.tool_collection", "ue.development.tool_api",
    "ue.development.workspace_tool", "ue.development.native_tool", "ue.development.tool_evidence")
if ($IsWindows) {
    $developmentTargets += @("ue_windows_tool_job_tests", "ue_windows_tool_operation_tests")
    $developmentNames += @("ue.development.windows_tool_job", "ue.development.windows_tool_operation")
} else {
    $developmentTargets += @("ue_linux_tool_cgroup_tests", "ue_linux_tool_launch_tests", "ue_linux_tool_collection_tests")
    $developmentNames += @("ue.development.linux_tool_cgroup", "ue.development.linux_tool_launch", "ue.development.linux_tool_collection")
}
$allTargets = $toolkitTargets + $developmentTargets
$allNames = $toolkitNames + $developmentNames
foreach ($configuration in @("Debug", "Release")) {
    $build = Join-Path $work "both-$configuration"
    $stage = Join-Path $work "stage-$configuration"
    cmake -S . -B $build -G Ninja @common "-DCMAKE_BUILD_TYPE=$configuration" -DBUILD_TESTING=ON -DUE_BUILD_TOOLKIT=ON -DUE_BUILD_DEVELOPMENT=ON "-DUE_DEVELOPMENT_JSON_HEADER=$json" @crypto
    cmake --build $build --target @allTargets --parallel 2 --verbose
    Invoke-ExactTests $build $allNames
    if ($IsLinux) {
        foreach ($targetName in @("ue_toolkit_tests", "ue_native_tool_tests")) {
            $resolved = @((ldd (Join-Path $build $targetName)) | Where-Object { $_ -match '^\s*libcrypto\.so\.3\s+=>' })
            if ($resolved.Count -ne 1 -or $resolved[0] -notmatch '=>\s+(\S+)\s+\(') {
                throw "Missing or ambiguous crypto runtime for $targetName."
            }
            $loaded = readlink -f $Matches[1]
            $expected = readlink -f (Join-Path $prefix "lib/libcrypto.so.3")
            if ($loaded -ne $expected) { throw "$targetName resolved the wrong Crypto provider." }
            Write-Output "$targetName exact runtime provider:"
            sha256sum $loaded
        }
    }
    if ($configuration -eq "Release") {
        if ($IsWindows) {
            cmake --build $build --target ue_windows_tool_measure_allocation --parallel 2 --verbose
            & (Join-Path $build "ue_windows_tool_operation_tests.exe") --ue-measure
            & (Join-Path $build "ue_windows_tool_measure_allocation.exe") --ue-measure
        }
        cmake --build $build --target ue_product_allocation_tests ue_tool_collection_failure_tests ue_toolkit_measure_timing ue_toolkit_measure_allocation ue_project_measure_timing ue_project_measure_allocation --parallel 2 --verbose
        $suffix = if ($IsWindows) { ".exe" } else { "" }
        foreach ($target in @("ue_product_allocation_tests", "ue_tool_collection_failure_tests", "ue_toolkit_measure_timing", "ue_toolkit_measure_allocation", "ue_project_measure_timing", "ue_project_measure_allocation")) {
            & (Join-Path $build ($target + $suffix))
        }
    }
    $consumer = Join-Path $work "consumer-$configuration"
    New-Item -ItemType Directory -Path $consumer | Out-Null
    Copy-Item products/tests/installed/CMakeLists.txt $consumer
    Copy-Item products/tests/ToolkitTests.cpp $consumer
    Copy-Item products/tests/ProjectTests.cpp $consumer
    Copy-Item products/tests/WorkspaceTests.cpp $consumer
    Copy-Item products/tests/ToolApiTests.cpp $consumer
    foreach ($product in @("TOOLKIT", "DEVELOPMENT")) {
        $productStage = Join-Path $stage $product
        cmake --install $build --prefix $productStage --component SDK
        $component = if ($product -eq "TOOLKIT") { "ToolkitSDK" } else { "DevelopmentSDK" }
        cmake --install $build --prefix $productStage --component $component
        $relocated = Join-Path $work "relocated-$configuration-$product"
        Move-Item -LiteralPath $productStage -Destination $relocated
        $other = if ($product -eq "TOOLKIT") { "development" } else { "toolkit" }
        if (Test-Path (Join-Path $relocated "include/ue/$other")) {
            throw "Independent installation contains the other optional SDK."
        }
        $consumerBuild = Join-Path $work "consumer-$configuration-$product"
        cmake -S $consumer -B $consumerBuild -G Ninja "-DCMAKE_CXX_COMPILER=$env:UE_COMPILER" "-DCMAKE_BUILD_TYPE=$configuration" "-DCMAKE_PREFIX_PATH=$relocated" "-DUE_TEST_$product=ON" @crypto
        cmake --build $consumerBuild --parallel 2 --verbose
        $names = if ($product -eq "TOOLKIT") { @("installed.toolkit") } else { @("installed.development", "installed.workspace", "installed.tool_api") }
        Invoke-ExactTests $consumerBuild $names
    }
}
foreach ($product in @("TOOLKIT", "DEVELOPMENT")) {
    $build = Join-Path $work "only-$product"
    [string[]]$targets = if ($product -eq "TOOLKIT") { $toolkitTargets } else { $developmentTargets }
    $names = if ($product -eq "TOOLKIT") { $toolkitNames } else { $developmentNames }
    cmake -S . -B $build -G Ninja @common -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DUE_BUILD_$product=ON" "-DUE_DEVELOPMENT_JSON_HEADER=$json" @crypto
    # Explicit target arguments avoid PowerShell's single-string splat behavior.
    foreach ($targetName in $targets) {
        cmake --build $build --target $targetName --parallel 2 --verbose
    }
    Invoke-ExactTests $build $names
}
$minimal = Join-Path $work "minimal"
cmake -S . -B $minimal -G Ninja @common -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE
cmake --build $minimal --target ue_core --parallel 2
if ((Get-Content (Join-Path $minimal "CMakeCache.txt")) -match '^UE_BUILD_(TOOLKIT|DEVELOPMENT):BOOL=ON$') {
    throw "Optional product enabled in the minimal build."
}
# Instrument the new product targets themselves, not just the old engine tests.
$sanitized = Join-Path $work "sanitized"
if ($IsWindows) {
    $sanFlags = @("-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=/O2 /Ob2 /DNDEBUG /Zi /fsanitize=address",
        "-DCMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO=/DEBUG /INCREMENTAL:NO")
} else {
    $sanFlags = @("-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O1 -g -DNDEBUG -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer",
        "-DCMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO=-fsanitize=address,undefined")
}
cmake -S . -B $sanitized -G Ninja @common -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=ON -DUE_BUILD_TOOLKIT=ON -DUE_BUILD_DEVELOPMENT=ON "-DUE_DEVELOPMENT_JSON_HEADER=$json" @crypto @sanFlags
cmake --build $sanitized --target @allTargets --parallel 2 --verbose
if ($IsWindows) {
    # The supervised child receives no ambient PATH. Keep it instrumented
    # and provision the exact selected compiler's dynamic ASan runtime
    # beside the fixture in this disposable, non-installed build only.
    $compiler = (Get-Command cl.exe -CommandType Application -ErrorAction Stop).Source
    $compilerBin = Split-Path -Parent $compiler
    $runtimeName = "clang_rt.asan_dynamic-x86_64.dll"
    $runtime = Join-Path $compilerBin $runtimeName
    $fixture = Join-Path $sanitized "ue_windows_tool_operation_tests.exe"
    $imports = @(& (Join-Path $compilerBin "dumpbin.exe") /DEPENDENTS $fixture)
    if (@($imports | Where-Object { $_ -match '^\s*clang_rt\.asan_dynamic-x86_64\.dll\s*
# Negative configuration controls, with exact diagnostic checks.
function Require-ConfigureRefusal([string]$reason, [string[]]$arguments) {
    $PSNativeCommandUseErrorActionPreference = $false
    $output = @(& cmake @arguments 2>&1 | ForEach-Object { $_.ToString() })
    $status = $LASTEXITCODE
    $output | Write-Output
    if ($status -eq 0 -or (($output -join " ") -notmatch $reason)) {
        throw "Missing expected configuration refusal: $reason"
    }
}
$invalidJson = Join-Path $work "invalid.json.hpp"
Set-Content -LiteralPath $invalidJson -Value "not the pinned dependency"
$badJson = @("-S", ".", "-B", (Join-Path $work "bad-json"), "-G", "Ninja") + $common +
    @("-DBUILD_TESTING=OFF", "-DUE_BUILD_DEVELOPMENT=ON", "-DUE_DEVELOPMENT_JSON_HEADER=$invalidJson")
Require-ConfigureRefusal "Unapproved Development JSON header" $badJson
if ($IsLinux) {
    $badCrypto = @("-S", ".", "-B", (Join-Path $work "bad-crypto"), "-G", "Ninja") + $common +
        @("-DBUILD_TESTING=OFF", "-DUE_BUILD_TOOLKIT=ON", "-DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE")
    Require-ConfigureRefusal "CMAKE_DISABLE_FIND_PACKAGE_OpenSSL" $badCrypto
    $badDevelopmentCrypto = @("-S", ".", "-B", (Join-Path $work "bad-development-crypto"), "-G", "Ninja") + $common +
        @("-DBUILD_TESTING=OFF", "-DUE_BUILD_DEVELOPMENT=ON", "-DUE_DEVELOPMENT_JSON_HEADER=$json",
            "-DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE")
    Require-ConfigureRefusal "CMAKE_DISABLE_FIND_PACKAGE_OpenSSL" $badDevelopmentCrypto
}
if (git status --porcelain) { throw "Qualification modified the checkout." }
 }).Count -ne 1 -or
        -not (Test-Path -LiteralPath $runtime -PathType Leaf)) {
        throw "Expected the selected MSVC x64 dynamic ASan runtime."
    }
    $stagedRuntime = Join-Path $sanitized $runtimeName
    if (Test-Path -LiteralPath $stagedRuntime) {
        throw "Unexpected preexisting ASan runtime in fresh build."
    }
    Copy-Item -LiteralPath $runtime -Destination $stagedRuntime
    $expectedDigest = (Get-FileHash -LiteralPath $runtime -Algorithm SHA256).Hash
    $stagedDigest = (Get-FileHash -LiteralPath $stagedRuntime -Algorithm SHA256).Hash
    if ($stagedDigest -ne $expectedDigest) {
        throw "Staged ASan runtime bytes differ from selected compiler runtime."
    }
    Write-Output "Supervised ASan fixture runtime $runtimeName SHA256=$stagedDigest"
}
Invoke-ExactTests $sanitized $allNames
# Negative configuration controls, with exact diagnostic checks.
function Require-ConfigureRefusal([string]$reason, [string[]]$arguments) {
    $PSNativeCommandUseErrorActionPreference = $false
    $output = @(& cmake @arguments 2>&1 | ForEach-Object { $_.ToString() })
    $status = $LASTEXITCODE
    $output | Write-Output
    if ($status -eq 0 -or (($output -join " ") -notmatch $reason)) {
        throw "Missing expected configuration refusal: $reason"
    }
}
$invalidJson = Join-Path $work "invalid.json.hpp"
Set-Content -LiteralPath $invalidJson -Value "not the pinned dependency"
$badJson = @("-S", ".", "-B", (Join-Path $work "bad-json"), "-G", "Ninja") + $common +
    @("-DBUILD_TESTING=OFF", "-DUE_BUILD_DEVELOPMENT=ON", "-DUE_DEVELOPMENT_JSON_HEADER=$invalidJson")
Require-ConfigureRefusal "Unapproved Development JSON header" $badJson
if ($IsLinux) {
    $badCrypto = @("-S", ".", "-B", (Join-Path $work "bad-crypto"), "-G", "Ninja") + $common +
        @("-DBUILD_TESTING=OFF", "-DUE_BUILD_TOOLKIT=ON", "-DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE")
    Require-ConfigureRefusal "CMAKE_DISABLE_FIND_PACKAGE_OpenSSL" $badCrypto
    $badDevelopmentCrypto = @("-S", ".", "-B", (Join-Path $work "bad-development-crypto"), "-G", "Ninja") + $common +
        @("-DBUILD_TESTING=OFF", "-DUE_BUILD_DEVELOPMENT=ON", "-DUE_DEVELOPMENT_JSON_HEADER=$json",
            "-DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE")
    Require-ConfigureRefusal "CMAKE_DISABLE_FIND_PACKAGE_OpenSSL" $badDevelopmentCrypto
}
if (git status --porcelain) { throw "Qualification modified the checkout." }
