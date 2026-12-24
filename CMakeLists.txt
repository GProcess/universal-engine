cmake_minimum_required(VERSION 3.25)

project(
    UniversalEngine
    VERSION 0.6.0
    DESCRIPTION "A minimal, universal and extensible computing engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
include(GNUInstallDirs)

option(
    UE_WARNINGS_AS_ERRORS
    "Treat Universal Engine compiler warnings as errors"
    OFF
)

option(
    UE_BUILD_APP
    "Build the Universal Engine standalone application"
    ON
)

option(
    UE_BUILD_BENCHMARKS
    "Build Universal Engine performance benchmarks"
    OFF
)

option(
    UE_BUILD_REMOTE_INTERACTION
    "Build optional remote interaction qualification with OpenSSL"
    OFF
)

function(ue_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /permissive-
        )
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
        )
    endif()

    set_target_properties(${target} PROPERTIES
        COMPILE_WARNING_AS_ERROR "${UE_WARNINGS_AS_ERRORS}"
    )
endfunction()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CoreTargets.cmake")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/NativeTests.cmake")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/NativeBenchmarks.cmake")

if(UE_BUILD_APP)
    add_executable(ue_app
        app/Main.cpp
    )

    target_link_libraries(ue_app PRIVATE
        ue::core
    )

    set_target_properties(ue_app PROPERTIES
        OUTPUT_NAME "universal-engine"
    )

    ue_enable_warnings(ue_app)
endif()

if(UE_BUILD_BENCHMARKS OR BUILD_TESTING)
    find_package(Threads REQUIRED)
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Benchmarks.cmake")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Tests.cmake")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Install.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Distribution.cmake")

if(BUILD_TESTING)
    add_test(
        NAME ue.sdk.installed
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_BUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            "-DUE_CONFIG=$<CONFIG>"
            "-DUE_COMPILER=${CMAKE_CXX_COMPILER}"
            "-DUE_EXPECTED_VERSION=${PROJECT_VERSION}"
            "-DUE_PACKAGE_INSTALL_DIR=${ue_package_install_dir}"
            "-DUE_DATA_INSTALL_DIR=${ue_data_install_dir}"
            "-DUE_EXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/SdkTests.cmake"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    set_tests_properties(
        ue.sdk.installed
        PROPERTIES
            TIMEOUT 600
    )
endif()
