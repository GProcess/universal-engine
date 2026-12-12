cmake_minimum_required(VERSION 3.25)
project(UniversalEngine VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
add_library(universal_core src/error.cpp src/system_provider.cpp src/version.cpp)
add_library(Universal::Core ALIAS universal_core)
target_include_directories(universal_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

function(universal_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()
universal_warnings(universal_core)

find_package(Threads REQUIRED)
add_library(universal_runtime src/runtime.cpp src/runtime_time.cpp)
add_library(Universal::Runtime ALIAS universal_runtime)
target_link_libraries(universal_runtime PUBLIC Universal::Core Threads::Threads)
target_compile_features(universal_runtime PUBLIC cxx_std_23)
universal_warnings(universal_runtime)

add_executable(universal apps/cli/main.cpp)
target_link_libraries(universal PRIVATE Universal::Core)
universal_warnings(universal)

set(UNIVERSAL_SYSTEM_NATIVE AUTO CACHE STRING "Build the native System Provider (AUTO, ON, OFF)")
set_property(CACHE UNIVERSAL_SYSTEM_NATIVE PROPERTY STRINGS AUTO ON OFF)
if(NOT UNIVERSAL_SYSTEM_NATIVE MATCHES "^(AUTO|ON|OFF)$")
    message(FATAL_ERROR "UNIVERSAL_SYSTEM_NATIVE must be AUTO, ON, or OFF")
endif()

function(universal_check_native_target result)
    set(${result} FALSE PARENT_SCOPE)
    if(NOT CMAKE_SYSTEM_NAME MATCHES "^(Windows|Linux)$")
        return()
    endif()
    # Test the compiler target, including Ninja with MSVC, without executing target code.
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    try_compile(is_x64 SOURCE_FROM_CONTENT check_x64.cpp [=[
#if !(defined(_M_X64) || defined(__x86_64__)) || defined(_M_ARM64EC)
#error The compiler must target x64
#endif
static_assert(sizeof(void*) == 8);
]=] NO_CACHE)
    set(${result} "${is_x64}" PARENT_SCOPE)
endfunction()

set(universal_has_system_native FALSE)
if(NOT UNIVERSAL_SYSTEM_NATIVE STREQUAL "OFF")
    universal_check_native_target(universal_has_system_native)
    if(UNIVERSAL_SYSTEM_NATIVE STREQUAL "ON" AND NOT universal_has_system_native)
        message(FATAL_ERROR "UNIVERSAL_SYSTEM_NATIVE=ON requires a Windows x64 or Linux x64 target")
    endif()
endif()

if(universal_has_system_native)
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" native_platform)
    add_library(universal_system_native "src/native_system/${native_platform}.cpp")
    add_library(Universal::SystemNative ALIAS universal_system_native)
    target_link_libraries(universal_system_native PUBLIC Universal::Core)
    target_compile_features(universal_system_native PUBLIC cxx_std_23)
    if(native_platform STREQUAL "windows")
        target_compile_definitions(universal_system_native PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    universal_warnings(universal_system_native)
endif()

if(BUILD_TESTING)
    add_executable(universal_tests tests/core_test.cpp)
    target_link_libraries(universal_tests PRIVATE Universal::Core)
    universal_warnings(universal_tests)
    add_test(NAME core COMMAND universal_tests)
    add_test(NAME cli_version COMMAND universal --version)
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "Universal Engine 0\\.0\\.1")
    add_test(NAME cli_invalid COMMAND universal --invalid)
    set_tests_properties(cli_invalid PROPERTIES WILL_FAIL TRUE)
    add_test(NAME cli_help
        COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:universal>" -DCLI_ARGUMENT=--help
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_cli_usage.cmake")
    add_test(NAME cli_no_args
        COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:universal>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_cli_usage.cmake")

    add_executable(universal_error_tests tests/error_test.cpp)
    target_link_libraries(universal_error_tests PRIVATE Universal::Core)
    universal_warnings(universal_error_tests)
    target_compile_definitions(universal_error_tests PRIVATE
        "UNIVERSAL_TEST_PLATFORM=\"${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR}\""
        "UNIVERSAL_TEST_CONFIGURATION=\"$<CONFIG>\"")
    add_test(NAME error COMMAND universal_error_tests)

    add_executable(universal_error_allocation_tests tests/error_allocation_test.cpp)
    target_link_libraries(universal_error_allocation_tests PRIVATE Universal::Core)
    universal_warnings(universal_error_allocation_tests)
    add_test(NAME error_allocation COMMAND universal_error_allocation_tests)

    add_executable(universal_system_provider_tests tests/system_provider_test.cpp)
    target_link_libraries(universal_system_provider_tests PRIVATE Universal::Core)
    universal_warnings(universal_system_provider_tests)
    target_compile_definitions(universal_system_provider_tests PRIVATE
        "UNIVERSAL_TEST_PLATFORM=\"${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR}\""
        "UNIVERSAL_TEST_CONFIGURATION=\"$<CONFIG>\"")
    add_test(NAME system_provider COMMAND universal_system_provider_tests)

    foreach(area IN ITEMS lifecycle concurrency deadline allocation)
        set(target universal_runtime_${area}_tests)
        add_executable(${target} "tests/runtime/${area}.cpp")
        if(area STREQUAL "deadline")
            # Exercise the same lifecycle with an explicitly advanced steady-clock reading.
            target_sources(${target} PRIVATE src/runtime.cpp)
            target_include_directories(${target} PRIVATE src)
            target_link_libraries(${target} PRIVATE Universal::Core Threads::Threads)
        else()
            target_link_libraries(${target} PRIVATE Universal::Runtime)
        endif()
        universal_warnings(${target})
        add_test(NAME runtime_${area} COMMAND ${target})
        set_tests_properties(runtime_${area} PROPERTIES TIMEOUT 30)
    endforeach()

    if(universal_has_system_native)
        add_executable(universal_system_native_integration_tests tests/native_system/integration.cpp)
        target_link_libraries(universal_system_native_integration_tests PRIVATE Universal::SystemNative)
        universal_warnings(universal_system_native_integration_tests)
        add_test(NAME system_native_integration COMMAND universal_system_native_integration_tests)

        add_executable(universal_system_native_tests "tests/native_system/${native_platform}.cpp")
        target_include_directories(universal_system_native_tests PRIVATE src/native_system)
        target_link_libraries(universal_system_native_tests PRIVATE Universal::SystemNative)
        if(native_platform STREQUAL "windows")
            target_compile_definitions(universal_system_native_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        endif()
        universal_warnings(universal_system_native_tests)
        add_test(NAME system_native_synthetic COMMAND universal_system_native_tests)
    endif()
endif()
