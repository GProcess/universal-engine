cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS
    UE_BUILD_DIR
    UE_CONFIG
    UE_COMPILER
    UE_EXPECTED_VERSION
    UE_PACKAGE_INSTALL_DIR
    UE_DATA_INSTALL_DIR
    UE_EXECUTABLE_SUFFIX
)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR
            "Missing SDK test configuration: ${variable}"
        )
    endif()
endforeach()

if(UE_CI_HANDOFF)
    if(NOT (CMAKE_HOST_WIN32 OR CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
       OR NOT UE_CONFIG STREQUAL "Release"
       OR NOT "$ENV{GITHUB_ACTIONS}" STREQUAL "true"
       OR NOT "$ENV{RUNNER_ENVIRONMENT}" STREQUAL "github-hosted"
       OR NOT "$ENV{UE_QUALIFY_REMOTE}" STREQUAL "ON")
        message(FATAL_ERROR "Invalid CI SDK handoff environment.")
    endif()
    if((DEFINED UE_CI_INSTALLED_PREFIX AND DEFINED UE_SDK_PREFIX) OR
       (NOT DEFINED UE_CI_INSTALLED_PREFIX AND NOT DEFINED UE_SDK_PREFIX))
        message(FATAL_ERROR "A CI handoff must identify exactly one SDK role.")
    endif()
elseif(DEFINED UE_CI_INSTALLED_PREFIX)
    message(FATAL_ERROR "An installed SDK handoff requires explicit CI mode.")
endif()

unset(ENV{DESTDIR})
set(ENV{CMAKE_INSTALL_MODE} "COPY")

function(RunCheckedWithTimeout timeout)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE diagnostics
        TIMEOUT ${timeout}
    )

    if(NOT "${result}" STREQUAL "0")
        message(FATAL_ERROR
            "SDK test command failed.\n"
            "Command: ${ARGN}\n"
            "Result: ${result}\n"
            "Output: ${output}\n"
            "Diagnostics: ${diagnostics}"
        )
    endif()

    if(NOT output STREQUAL "")
        message(STATUS "${output}")
    endif()
endfunction()

function(RunChecked)
    RunCheckedWithTimeout(120 ${ARGN})
endfunction()

if(DEFINED UE_SDK_PREFIX)
    if(NOT UE_SDK_PROFILE MATCHES "^(sdk|complete)$")
        message(FATAL_ERROR
            "Invalid SDK archive profile."
        )
    endif()

    set(test_dir
        "${UE_BUILD_DIR}/ue-sdk-archive-test-${UE_CONFIG}-${UE_SDK_PROFILE}"
    )
else()
    set(test_dir
        "${UE_BUILD_DIR}/ue-sdk-test-${UE_CONFIG}"
    )
endif()

set(original_prefix
    "${test_dir}/original-installation"
)

set(relocated_prefix
    "${test_dir}/relocated-installation"
)

set(consumer_source
    "${test_dir}/consumer-source"
)

set(consumer_build
    "${test_dir}/consumer-build"
)

file(REMOVE_RECURSE "${test_dir}")
file(MAKE_DIRECTORY "${test_dir}")

if(DEFINED UE_SDK_PREFIX)
    set(relocated_prefix "${UE_SDK_PREFIX}")

    if(NOT IS_DIRECTORY "${relocated_prefix}")
        message(FATAL_ERROR
            "Extracted SDK installation is missing."
        )
    endif()
else()
    if(UE_CI_HANDOFF)
        # This is the original independently installed prefix from the producer,
        # not a configured build directory or a reused consumer build.
        set(original_prefix "${UE_CI_INSTALLED_PREFIX}")
        if(NOT IS_ABSOLUTE "${original_prefix}" OR NOT IS_DIRECTORY "${original_prefix}"
           OR IS_SYMLINK "${original_prefix}")
            message(FATAL_ERROR "Invalid original installed SDK handoff.")
        endif()
    else()
        RunChecked(
            "${CMAKE_COMMAND}"
            --install "${UE_BUILD_DIR}"
            --config "${UE_CONFIG}"
            --prefix "${original_prefix}"
            --component Common
        )

        RunChecked(
            "${CMAKE_COMMAND}"
            --install "${UE_BUILD_DIR}"
            --config "${UE_CONFIG}"
            --prefix "${original_prefix}"
            --component SDK
        )
    endif()

    file(
        RENAME
        "${original_prefix}"
        "${relocated_prefix}"
    )

    if(EXISTS "${original_prefix}")
        message(FATAL_ERROR
            "Original installation still exists."
        )
    endif()
endif()

file(GLOB_RECURSE installed_entries
    LIST_DIRECTORIES true
    "${relocated_prefix}/*"
)

foreach(entry IN LISTS installed_entries)
    if(IS_SYMLINK "${entry}")
        message(FATAL_ERROR
            "Unexpected symbolic link in installed SDK: ${entry}"
        )
    endif()
endforeach()

set(data_dir
    "${relocated_prefix}/${UE_DATA_INSTALL_DIR}"
)

set(package_dir
    "${relocated_prefix}/${UE_PACKAGE_INSTALL_DIR}"
)

foreach(required_file IN ITEMS
    "${data_dir}/LICENSE"
    "${data_dir}/docs/sdk-integration.md"
    "${package_dir}/UniversalEngineConfig.cmake"
    "${package_dir}/UniversalEngineConfigVersion.cmake"
    "${package_dir}/UniversalEngineTargets.cmake"
)
    if(NOT EXISTS "${required_file}")
        message(FATAL_ERROR
            "Required SDK file is missing: ${required_file}"
        )
    endif()
endforeach()

# Compile the literal minimal project delivered in the SDK guide. Keep this
# separate from the comprehensive consumer and its private test module.
file(READ "${data_dir}/docs/sdk-integration.md" sdk_guide)
string(REPLACE "\r\n" "\n" sdk_guide "${sdk_guide}")
string(REGEX MATCH
    "### Minimal CMake project\n\n```cmake\n([^`]+)\n```"
    guide_cmake_match "${sdk_guide}"
)
if(NOT guide_cmake_match)
    message(FATAL_ERROR "Missing minimal CMake project in the SDK guide.")
endif()
set(guide_cmake "${CMAKE_MATCH_1}")
string(REGEX MATCH
    "### Minimal program\n\n```cpp\n([^`]+)\n```"
    guide_cpp_match "${sdk_guide}"
)
if(NOT guide_cpp_match)
    message(FATAL_ERROR "Missing minimal C++ program in the SDK guide.")
endif()
set(guide_cpp "${CMAKE_MATCH_1}")

set(guide_source "${test_dir}/guide-source")
set(guide_build "${test_dir}/guide-build")
file(MAKE_DIRECTORY "${guide_source}")
file(WRITE "${guide_source}/CMakeLists.txt" "${guide_cmake}\n")
file(WRITE "${guide_source}/Main.cpp" "${guide_cpp}\n")

set(guide_configure
    "${CMAKE_COMMAND}"
    -S "${guide_source}"
    -G Ninja
    "-DCMAKE_CXX_COMPILER=${UE_COMPILER}"
    "-DCMAKE_BUILD_TYPE=${UE_CONFIG}"
    "-DUE_SDK_CONFIG_DIR=${package_dir}"
)
RunChecked(${guide_configure} -B "${guide_build}"
    "-DUE_REQUIRED_VERSION=${UE_EXPECTED_VERSION}")
RunChecked("${CMAKE_COMMAND}" --build "${guide_build}" --config "${UE_CONFIG}")

execute_process(
    COMMAND "${guide_build}/external_app${UE_EXECUTABLE_SUFFIX}"
    RESULT_VARIABLE guide_exit
    OUTPUT_VARIABLE guide_stdout
    ERROR_VARIABLE guide_stderr
    TIMEOUT 10
)
string(REPLACE "\r\n" "\n" guide_stdout "${guide_stdout}")
if(NOT "${guide_exit}" STREQUAL "0"
   OR NOT guide_stdout STREQUAL "Universal Engine ${UE_EXPECTED_VERSION}\n"
   OR NOT guide_stderr STREQUAL "")
    message(FATAL_ERROR "Documented minimal SDK program failed: ${guide_exit}\n${guide_stdout}\n${guide_stderr}")
endif()

execute_process(
    COMMAND ${guide_configure} -B "${test_dir}/guide-incompatible"
        "-DUE_REQUIRED_VERSION=999.0.0"
    RESULT_VARIABLE guide_rejected
    OUTPUT_VARIABLE guide_rejected_stdout
    ERROR_VARIABLE guide_rejected_stderr
    TIMEOUT 120
)
if(NOT guide_rejected MATCHES "^[1-9][0-9]*$"
   OR NOT guide_rejected_stderr MATCHES "UniversalEngineConfig\\.cmake"
   OR NOT guide_rejected_stderr MATCHES "999\\.0\\.0")
    message(FATAL_ERROR "Documented minimal SDK project did not demonstrate exact version refusal: ${guide_rejected}\n${guide_rejected_stdout}\n${guide_rejected_stderr}")
endif()
message(STATUS "Documented minimal SDK project and version refusal: OK")

# A matching numeric version must not silently select a release candidate.
if(UE_EXPECTED_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)-rc\\.[1-9][0-9]*$")
    set(numeric_version "${CMAKE_MATCH_1}")
    set(wrong_identities "${numeric_version}" "${numeric_version}-rc.999999")
else()
    set(numeric_version "${UE_EXPECTED_VERSION}")
    set(wrong_identities "${numeric_version}-rc.1")
endif()
foreach(wrong_identity IN LISTS wrong_identities)
    execute_process(
        COMMAND ${guide_configure} -B "${test_dir}/guide-wrong-${wrong_identity}"
            "-DUE_REQUIRED_VERSION=${wrong_identity}"
        RESULT_VARIABLE wrong_exit
        OUTPUT_VARIABLE wrong_stdout
        ERROR_VARIABLE wrong_stderr
        TIMEOUT 120
    )
    if(NOT wrong_exit MATCHES "^[1-9][0-9]*$"
       OR NOT wrong_stderr MATCHES "UniversalEngineConfig\\.cmake")
        message(FATAL_ERROR "SDK identity mismatch accepted: ${wrong_identity}\n${wrong_stdout}\n${wrong_stderr}")
    endif()
endforeach()

# Direct legacy numeric and unversioned discovery must not import an RC.
if(NOT UE_EXPECTED_VERSION STREQUAL numeric_version)
    set(legacy_source "${test_dir}/legacy-source")
    file(MAKE_DIRECTORY "${legacy_source}")
    file(WRITE "${legacy_source}/CMakeLists.txt"
        "cmake_minimum_required(VERSION 3.25)\nproject(Legacy LANGUAGES CXX)\n"
        "if(UE_LEGACY_NUMERIC)\n"
        "  find_package(UniversalEngine ${numeric_version} EXACT CONFIG QUIET PATHS \"\${UE_SDK_CONFIG_DIR}\" NO_DEFAULT_PATH)\n"
        "else()\n  find_package(UniversalEngine CONFIG QUIET PATHS \"\${UE_SDK_CONFIG_DIR}\" NO_DEFAULT_PATH)\nendif()\n"
        "if(UniversalEngine_FOUND OR TARGET ue::core)\n  message(FATAL_ERROR \"Unexpected prerelease selection\")\nendif()\n")
    foreach(legacy_numeric IN ITEMS ON OFF)
        RunChecked("${CMAKE_COMMAND}" -S "${legacy_source}" -G Ninja
            -B "${test_dir}/legacy-${legacy_numeric}"
            "-DCMAKE_CXX_COMPILER=${UE_COMPILER}" "-DCMAKE_BUILD_TYPE=${UE_CONFIG}"
            "-DUE_SDK_CONFIG_DIR=${package_dir}" "-DUE_LEGACY_NUMERIC=${legacy_numeric}")
    endforeach()
endif()
message(STATUS "Complete SDK identity selection and refusal: OK")

file(
    COPY
    "${data_dir}/examples/sdk-consumer/"
    DESTINATION "${consumer_source}"
)

# Add the private qualification module only to the disposable consumer copy.
# The installed SDK and shipped example remain unmodified.
file(COPY "${CMAKE_CURRENT_LIST_DIR}/HeaderChecks.cmake"
    DESTINATION "${consumer_source}")
file(APPEND "${consumer_source}/CMakeLists.txt"
    "\ninclude(\"\${CMAKE_CURRENT_LIST_DIR}/HeaderChecks.cmake\")\n")

set(remote_example OFF)
if(UE_CI_HANDOFF)
    # Producer and consumer are remote-enabled by the checked CI contract.
    # No producer CMake cache is transferred.
    set(remote_example ON)
else()
    file(STRINGS "${UE_BUILD_DIR}/CMakeCache.txt" remote_cache
        REGEX "^UE_BUILD_REMOTE_INTERACTION:BOOL=")
    if("$ENV{UE_QUALIFY_REMOTE}" STREQUAL "ON" OR remote_cache MATCHES "=ON$")
        set(remote_example ON)
    endif()
endif()

RunChecked(
    "${CMAKE_COMMAND}"
    -S "${consumer_source}"
    -B "${consumer_build}"
    -G Ninja
    "-DCMAKE_CXX_COMPILER=${UE_COMPILER}"
    "-DCMAKE_BUILD_TYPE=${UE_CONFIG}"
    "-DUE_REQUIRED_VERSION=${UE_EXPECTED_VERSION}"
    "-DUE_SDK_CONFIG_DIR=${package_dir}"
    "-DUE_BUILD_ABI_EXAMPLE=ON"
    "-DUE_BUILD_NATIVE_LOADER_EXAMPLE=ON"
    "-DUE_BUILD_EXTERNAL_PROCESS_EXAMPLE=ON"
    "-DUE_BUILD_REMOTE_EXAMPLE=${remote_example}"
)

if(remote_example)
    include("${CMAKE_CURRENT_LIST_DIR}/../cmake/QualificationOpenSSL.cmake")
    ue_verify_hosted_openssl("${consumer_build}")
endif()

# Building the complete independent SDK consumer suite is a growing
# compilation workload, not a runtime test. Keep its watchdog separate
# from individual consumer execution and all other command watchdogs.
RunCheckedWithTimeout(300
    "${CMAKE_COMMAND}"
    --build "${consumer_build}"
    --config "${UE_CONFIG}"
)
message(STATUS "Standalone SDK header compilation: OK")

execute_process(
    COMMAND
        "${consumer_build}/ue-sdk-consumer${UE_EXECUTABLE_SUFFIX}"
    WORKING_DIRECTORY "${consumer_build}"
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE actual_stdout
    ERROR_VARIABLE actual_stderr
    TIMEOUT 10
)

string(REPLACE "\r\n" "\n" actual_stdout "${actual_stdout}")

if(NOT "${actual_exit}" STREQUAL "0")
    message(FATAL_ERROR
        "SDK consumer execution failed: ${actual_exit}\n"
        "${actual_stderr}"
    )
endif()

if(NOT "${actual_stdout}" STREQUAL
    "Universal Engine ${UE_EXPECTED_VERSION}\n"
)
    message(FATAL_ERROR
        "Unexpected SDK consumer output: ${actual_stdout}"
    )
endif()

if(NOT "${actual_stderr}" STREQUAL "")
    message(FATAL_ERROR
        "Unexpected SDK consumer diagnostic: ${actual_stderr}"
    )
endif()

RunChecked("${consumer_build}/ue-abi-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK C ABI producer/consumer: OK")
RunChecked("${consumer_build}/ue-abi-negotiation-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK ABI negotiation: OK")
RunChecked("${consumer_build}/ue-control-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK structured control: OK")
RunChecked("${consumer_build}/ue-recursive-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK recursive composition: OK")
RunChecked("${consumer_build}/ue-points-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK custom extension points: OK")
RunChecked("${consumer_build}/ue-deferred-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK extension-provided execution: OK")
RunChecked("${consumer_build}/ue-framed-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK extension-provided interaction: OK")
RunChecked("${consumer_build}/ue-restrictive-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK extension-provided authority: OK")
RunChecked("${consumer_build}/ue-sequence-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK sequence composition: OK")
RunChecked("${consumer_build}/ue-composition-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK composition contracts: OK")
RunChecked("${consumer_build}/ue-extension-discovery-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK extension discovery and trust: OK")
RunChecked("${consumer_build}/ue-extension-dependencies-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK extension dependencies: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-native-loader-consumer-run)
message(STATUS "Installed SDK native extension loading: OK")

message(STATUS "Installed SDK consumption: OK")
message(STATUS "SDK version validation: OK")

if(DEFINED UE_SDK_PREFIX)
    message(STATUS "SDK archive consumption: OK")
else()
    message(STATUS "SDK relocation: OK")
endif()
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-native-activation-consumer-run)
message(STATUS "Installed SDK native extension activation: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-native-publication-consumer-run)
message(STATUS "Installed SDK native contribution publication: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-native-lifetime-consumer-run)
message(STATUS "Installed SDK native extension lifetime: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-extension-loading-consumer-run)
message(STATUS "Installed SDK extension-provided loading and integrated M07: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-native-replacement-consumer-run)
message(STATUS "Installed SDK controlled native replacement: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-external-process-consumer-run)
message(STATUS "Installed SDK trusted external process: OK")
RunChecked("${consumer_build}/ue-boundary-frame-consumer${UE_EXECUTABLE_SUFFIX}")
message(STATUS "Installed SDK boundary framing: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-local-transport-consumer-run)
message(STATUS "Installed SDK local transport: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-external-session-consumer-run)
message(STATUS "Installed SDK external session: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-isolation-consumer-run)
message(STATUS "Installed SDK isolation admission: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-windows-job-consumer-run)
message(STATUS "Installed SDK Windows job preparation: OK")
RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-linux-native-consumer-run)
message(STATUS "Installed SDK Linux native preparation: OK")

RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-resource-control-consumer-run)
message(STATUS "Installed SDK resource control foundation: OK")

RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-local-instance-consumer-run)
message(STATUS "Installed SDK local instance interaction: OK")

if(remote_example)
    RunChecked("${CMAKE_COMMAND}" --build "${consumer_build}" --target ue-remote-instance-consumer-run)
    message(STATUS "Installed SDK remote instance interaction: OK")
endif()
