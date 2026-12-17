cmake_minimum_required(VERSION 3.25)

project(
    UniversalEngine
    VERSION 0.0.1
    DESCRIPTION "A minimal, universal and extensible computing engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

option(
    UE_WARNINGS_AS_ERRORS
    "Treat Universal Engine compiler warnings as errors"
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

add_library(ue_core STATIC
    src/Version.cpp
    src/foundation/Error.cpp
    src/behavior/ReadUpTo.cpp
    src/authority/FileReadAccess.cpp
)

add_library(ue::core ALIAS ue_core)

target_compile_features(ue_core PUBLIC cxx_std_23)

target_include_directories(ue_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(ue_core PRIVATE
    UE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    UE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    UE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
)

ue_enable_warnings(ue_core)

if(BUILD_TESTING)
    add_executable(ue_version_tests
        tests/VersionTests.cpp
    )

    target_link_libraries(ue_version_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_version_tests)

    add_test(
        NAME ue.version
        COMMAND ue_version_tests "${PROJECT_VERSION}"
    )

    add_executable(ue_error_tests
        tests/ErrorTests.cpp
    )

    target_link_libraries(ue_error_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_error_tests)

    add_test(
        NAME ue.error
        COMMAND ue_error_tests
    )

    add_executable(ue_result_tests
        tests/ResultTests.cpp
    )

    target_link_libraries(ue_result_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_result_tests)

    add_test(
        NAME ue.result
        COMMAND ue_result_tests
    )

    file(GENERATE
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ue-resource-fixture.txt"
        CONTENT "Universal Engine"
    )

    add_executable(ue_resource_tests
        tests/ResourceTests.cpp
    )

    target_link_libraries(ue_resource_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_resource_tests)

    add_test(
        NAME ue.resource
        COMMAND ue_resource_tests "ue-resource-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    add_executable(ue_behavior_tests
        tests/BehaviorTests.cpp
    )

    target_link_libraries(ue_behavior_tests PRIVATE
        ue::core
    )

    target_include_directories(ue_behavior_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )

    ue_enable_warnings(ue_behavior_tests)

    add_test(
        NAME ue.behavior
        COMMAND ue_behavior_tests "ue-resource-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    add_executable(ue_authority_tests
        tests/AuthorityTests.cpp
    )

    target_link_libraries(ue_authority_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_authority_tests)

    add_test(
        NAME ue.authority
        COMMAND ue_authority_tests "ue-resource-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )
endif()
