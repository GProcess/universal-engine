cmake_minimum_required(VERSION 3.25)

project(
    UniversalEngineSdkConsumer
    LANGUAGES CXX
)

set(CMAKE_CXX_EXTENSIONS OFF)

set(
    UE_REQUIRED_VERSION
    ""
    CACHE STRING
    "Required Universal Engine version"
)

set(
    UE_SDK_CONFIG_DIR
    ""
    CACHE PATH
    "Explicit Universal Engine package configuration directory"
)

if(UE_REQUIRED_VERSION STREQUAL "")
    message(FATAL_ERROR
        "Set UE_REQUIRED_VERSION to the required SDK version."
    )
endif()

if(UE_SDK_CONFIG_DIR STREQUAL "")
    find_package(
        UniversalEngine
        "${UE_REQUIRED_VERSION}"
        EXACT
        CONFIG
        REQUIRED
    )
else()
    find_package(
        UniversalEngine
        999.0.0
        EXACT
        CONFIG
        QUIET
        PATHS "${UE_SDK_CONFIG_DIR}"
        NO_DEFAULT_PATH
    )

    if(UniversalEngine_FOUND)
        message(FATAL_ERROR
            "An incompatible SDK version was accepted."
        )
    endif()

    find_package(
        UniversalEngine
        "${UE_REQUIRED_VERSION}"
        EXACT
        CONFIG
        REQUIRED
        PATHS "${UE_SDK_CONFIG_DIR}"
        NO_DEFAULT_PATH
    )

    file(
        REAL_PATH
        "${UniversalEngine_CONFIG}"
        actual_config
    )

    file(
        REAL_PATH
        "${UE_SDK_CONFIG_DIR}/UniversalEngineConfig.cmake"
        expected_config
    )

    if(NOT actual_config STREQUAL expected_config)
        message(FATAL_ERROR
            "Unexpected Universal Engine package location."
        )
    endif()
endif()

find_package(Threads REQUIRED)

add_executable(
    ue-sdk-consumer
    Main.cpp
    DynamicFoundation.cpp
    ExecutionInteraction.cpp
)

target_link_libraries(
    ue-sdk-consumer
    PRIVATE
        ue::core
        Threads::Threads
)

file(
    WRITE
    "${CMAKE_CURRENT_BINARY_DIR}/ue-sdk-fixture.txt"
    "Universal Engine"
)

file(
    WRITE
    "${CMAKE_CURRENT_BINARY_DIR}/ue-sdk-protected-second-fixture.txt"
    "Replacement resource"
)
