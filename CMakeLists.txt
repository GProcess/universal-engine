cmake_minimum_required(VERSION 3.25)
project(UniversalEngine VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
add_library(universal_core src/version.cpp)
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

add_executable(universal apps/cli/main.cpp)
target_link_libraries(universal PRIVATE Universal::Core)
universal_warnings(universal)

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
endif()
