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
$common = @("-DCMAKE_CXX_COMPILER=$env:UE_COMPILER", "-DUE_BUILD_APP=OFF",
    "-DUE_BUILD_HOST=OFF", "-DUE_BUILD_REMOTE_INTERACTION=OFF", "-DUE_BUILD_BENCHMARKS=OFF",
    "-DUE_WARNINGS_AS_ERRORS=ON", "-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF")
foreach ($configuration in @("Debug", "Release")) {
    $build = Join-Path $work "both-$configuration"
    $stage = Join-Path $work "stage-$configuration"
    cmake -S . -B $build -G Ninja @common "-DCMAKE_BUILD_TYPE=$configuration" -DBUILD_TESTING=ON -DUE_BUILD_TOOLKIT=ON -DUE_BUILD_DEVELOPMENT=ON "-DUE_DEVELOPMENT_JSON_HEADER=$json" @crypto
    cmake --build $build --target ue_toolkit_tests ue_development_tests --parallel 2 --verbose
    ctest --test-dir $build -R "^ue[.](toolkit[.]foundation|development[.]project)$" --verbose --no-tests=error
    cmake --install $build --prefix $stage --component SDK
    cmake --install $build --prefix $stage --component ToolkitSDK
    cmake --install $build --prefix $stage --component DevelopmentSDK
    $relocated = Join-Path $work "relocated-$configuration"
    Move-Item -LiteralPath $stage -Destination $relocated
    $consumer = Join-Path $work "consumer-$configuration"
    New-Item -ItemType Directory -Path $consumer | Out-Null
    Copy-Item products/tests/installed/CMakeLists.txt $consumer
    Copy-Item products/tests/ToolkitTests.cpp $consumer
    Copy-Item products/tests/ProjectTests.cpp $consumer
    foreach ($product in @("TOOLKIT", "DEVELOPMENT")) {
        $consumerBuild = Join-Path $work "consumer-$configuration-$product"
        cmake -S $consumer -B $consumerBuild -G Ninja "-DCMAKE_CXX_COMPILER=$env:UE_COMPILER" "-DCMAKE_BUILD_TYPE=$configuration" "-DCMAKE_PREFIX_PATH=$relocated" "-DUE_TEST_$product=ON" @crypto
        cmake --build $consumerBuild --parallel 2 --verbose
        ctest --test-dir $consumerBuild --verbose --no-tests=error
    }
}
foreach ($product in @("TOOLKIT", "DEVELOPMENT")) {
    $build = Join-Path $work "only-$product"
    $target = if ($product -eq "TOOLKIT") { "ue_toolkit_tests" } else { "ue_development_tests" }
    $test = if ($product -eq "TOOLKIT") { "^ue[.]toolkit[.]foundation$" } else { "^ue[.]development[.]project$" }
    cmake -S . -B $build -G Ninja @common -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DUE_BUILD_$product=ON" "-DUE_DEVELOPMENT_JSON_HEADER=$json" @crypto
    cmake --build $build --target $target --parallel 2 --verbose
    ctest --test-dir $build -R $test --verbose --no-tests=error
}
$minimal = Join-Path $work "minimal"
cmake -S . -B $minimal -G Ninja @common -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=TRUE
cmake --build $minimal --target ue_core --parallel 2
if ((Get-Content (Join-Path $minimal "CMakeCache.txt")) -match '^UE_BUILD_(TOOLKIT|DEVELOPMENT):BOOL=ON$') {
    throw "Optional product enabled in the minimal build."
}
if (git status --porcelain) { throw "Qualification modified the checkout." }
