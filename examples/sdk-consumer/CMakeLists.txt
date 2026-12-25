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

if(NOT UE_REQUIRED_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-rc\\.[1-9][0-9]*)?$")
    message(FATAL_ERROR "Set UE_REQUIRED_VERSION to the complete SDK version.")
endif()
set(ue_required_numeric_version "${CMAKE_MATCH_1}")
set(UniversalEngine_REQUIRED_RELEASE_VERSION "${UE_REQUIRED_VERSION}")

if(UE_SDK_CONFIG_DIR STREQUAL "")
    find_package(
        UniversalEngine
        "${ue_required_numeric_version}"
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
        "${ue_required_numeric_version}"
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

# The ordinary C++ SDK example does not need a C compiler.
option(UE_BUILD_ABI_EXAMPLE "Build the independent C ABI producer and consumer" OFF)
if(UE_BUILD_ABI_EXAMPLE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/NativeAbi.cmake")
    get_target_property(ue_abi_include_dirs ue::core INTERFACE_INCLUDE_DIRECTORIES)
    add_library(ue-abi-producer SHARED NativeAbiProducer.c)
    target_include_directories(ue-abi-producer PUBLIC "${ue_abi_include_dirs}")
    target_compile_definitions(ue-abi-producer
        PRIVATE UE_ABI_EXPORT_EXTENSION
        INTERFACE UE_ABI_IMPORT_EXTENSION
    )
    set_target_properties(ue-abi-producer PROPERTIES C_VISIBILITY_PRESET hidden)
    ue_configure_abi_c(ue-abi-producer ON)

    add_executable(ue-abi-consumer NativeAbiConsumer.cpp)
    add_executable(ue-abi-negotiation-consumer AbiNegotiationConsumer.cpp)
    foreach(target IN ITEMS ue-abi-consumer ue-abi-negotiation-consumer)
        target_compile_features(${target} PRIVATE cxx_std_23)
        target_link_libraries(${target} PRIVATE ue-abi-producer)
        set_target_properties(${target} PROPERTIES COMPILE_WARNING_AS_ERROR ON)
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /permissive-)
        elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endforeach()
endif()

add_executable(ue-control-consumer ControlConsumer.cpp)
target_compile_features(ue-control-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-control-consumer PRIVATE ue::core)
set_target_properties(ue-control-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-control-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-control-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-recursive-consumer RecursiveConsumer.cpp)
target_compile_features(ue-recursive-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-recursive-consumer PRIVATE ue::core)
set_target_properties(ue-recursive-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-recursive-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-recursive-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-points-consumer PointConsumer.cpp)
target_compile_features(ue-points-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-points-consumer PRIVATE ue::core)
set_target_properties(ue-points-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-points-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-points-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-deferred-consumer DeferredConsumer.cpp DeferredProvider.cpp DeferredTarget.cpp)
target_compile_features(ue-deferred-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-deferred-consumer PRIVATE ue::core Threads::Threads)
set_target_properties(ue-deferred-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-deferred-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-deferred-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-framed-consumer FramedConsumer.cpp FramedCodec.cpp FramedParticipant.cpp)
target_compile_features(ue-framed-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-framed-consumer PRIVATE ue::core Threads::Threads)
set_target_properties(ue-framed-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-framed-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-framed-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-restrictive-consumer RestrictiveConsumer.cpp RestrictivePolicy.cpp RestrictiveTarget.cpp)
target_compile_features(ue-restrictive-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-restrictive-consumer PRIVATE ue::core Threads::Threads)
set_target_properties(ue-restrictive-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-restrictive-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-restrictive-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-sequence-consumer SequenceConsumer.cpp)
target_compile_features(ue-sequence-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-sequence-consumer PRIVATE ue::core)
set_target_properties(ue-sequence-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-sequence-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-sequence-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-composition-consumer CompositionConsumer.cpp)
target_compile_features(ue-composition-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-composition-consumer PRIVATE ue::core)
set_target_properties(ue-composition-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-composition-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-composition-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Discovery is independent of the C producer and the optional ABI example.
add_executable(ue-extension-discovery-consumer ExtensionDiscoveryConsumer.cpp)
target_compile_features(ue-extension-discovery-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-extension-discovery-consumer PRIVATE ue::core)
set_target_properties(ue-extension-discovery-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-extension-discovery-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-extension-discovery-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-extension-dependencies-consumer ExtensionDependenciesConsumer.cpp)
target_compile_features(ue-extension-dependencies-consumer PRIVATE cxx_std_23)
target_link_libraries(ue-extension-dependencies-consumer PRIVATE ue::core)
set_target_properties(ue-extension-dependencies-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-extension-dependencies-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-extension-dependencies-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(UE_BUILD_NATIVE_LOADER_EXAMPLE "Build optional native loader example" OFF)
if(UE_BUILD_NATIVE_LOADER_EXAMPLE)
    if(NOT UE_BUILD_ABI_EXAMPLE)
        include("${CMAKE_CURRENT_SOURCE_DIR}/NativeAbi.cmake")
    endif()
    get_target_property(ue_loader_includes ue::core INTERFACE_INCLUDE_DIRECTORIES)
    include("${CMAKE_CURRENT_SOURCE_DIR}/NativeLoader.cmake")
    ue_add_native_loader_example(ue-native-loader-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" "${ue_loader_includes}" ON)
    include("${CMAKE_CURRENT_SOURCE_DIR}/NativeActivation.cmake")
    ue_add_native_activation_example(ue-native-activation-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" "${ue_loader_includes}" ON)
    include("${CMAKE_CURRENT_SOURCE_DIR}/NativePublication.cmake")
    ue_add_native_publication_example(ue-native-publication-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" "${ue_loader_includes}" ON "")
    include("${CMAKE_CURRENT_SOURCE_DIR}/NativeLifetime.cmake")
    ue_add_native_lifetime_example(ue-native-lifetime-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" "${ue_loader_includes}" ON "")
    include("${CMAKE_CURRENT_SOURCE_DIR}/ExtensionLoading.cmake")
    ue_add_extension_loading_example(ue-extension-loading-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" "${ue_loader_includes}" ON "")
    include("${CMAKE_CURRENT_SOURCE_DIR}/NativeReplacement.cmake")
    ue_add_native_replacement_example(ue-native-replacement-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" "${ue_loader_includes}" ON "")
endif()

option(UE_BUILD_EXTERNAL_PROCESS_EXAMPLE "Build optional trusted external process example" OFF)
if(UE_BUILD_EXTERNAL_PROCESS_EXAMPLE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/ExternalProcess.cmake")
    ue_add_external_process_example(ue-external-process-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" ON "")
    include("${CMAKE_CURRENT_SOURCE_DIR}/LocalTransport.cmake")
    ue_add_local_transport_example(ue-local-transport-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" ON ue-external-process-consumer-fixture "")
    include("${CMAKE_CURRENT_SOURCE_DIR}/ExternalSession.cmake")
    ue_add_external_session_example(ue-external-session-consumer
        "${CMAKE_CURRENT_SOURCE_DIR}" ON "")
endif()

add_executable(ue-boundary-frame-consumer BoundaryFrameConsumer.cpp)
target_link_libraries(ue-boundary-frame-consumer PRIVATE ue::core)
target_compile_features(ue-boundary-frame-consumer PRIVATE cxx_std_23)
set_target_properties(ue-boundary-frame-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-boundary-frame-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-boundary-frame-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ue-isolation-consumer IsolationConsumer.cpp)
target_link_libraries(ue-isolation-consumer PRIVATE ue::core)
target_compile_features(ue-isolation-consumer PRIVATE cxx_std_23)
set_target_properties(ue-isolation-consumer PROPERTIES COMPILE_WARNING_AS_ERROR ON)
if(MSVC)
    target_compile_options(ue-isolation-consumer PRIVATE /W4 /permissive-)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(ue-isolation-consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_custom_target(ue-isolation-consumer-run
    COMMAND "$<TARGET_FILE:ue-isolation-consumer>" DEPENDS ue-isolation-consumer
    VERBATIM USES_TERMINAL)

include("${CMAKE_CURRENT_SOURCE_DIR}/WindowsLpac.cmake")
ue_add_windows_lpac_example(ue-windows-job-consumer "${CMAKE_CURRENT_SOURCE_DIR}" ON "")

include("${CMAKE_CURRENT_SOURCE_DIR}/LinuxNative.cmake")
ue_add_linux_native_example(ue-linux-native-consumer "${CMAKE_CURRENT_SOURCE_DIR}" ON "")

include("${CMAKE_CURRENT_SOURCE_DIR}/ResourceControl.cmake")
ue_add_resource_control_example(ue-resource-control-consumer "${CMAKE_CURRENT_SOURCE_DIR}" ON "")

include("${CMAKE_CURRENT_SOURCE_DIR}/LocalInstance.cmake")
ue_add_local_instance_example(ue-local-instance-consumer "${CMAKE_CURRENT_SOURCE_DIR}" ON "" test)

option(UE_BUILD_REMOTE_EXAMPLE "Build the optional TCP/TLS SDK example" OFF)
if(UE_BUILD_REMOTE_EXAMPLE)
    if(UE_SDK_CONFIG_DIR STREQUAL "")
        find_package(UniversalEngine "${ue_required_numeric_version}" EXACT CONFIG REQUIRED COMPONENTS remote)
    else()
        find_package(UniversalEngine "${ue_required_numeric_version}" EXACT CONFIG REQUIRED
            COMPONENTS remote PATHS "${UE_SDK_CONFIG_DIR}" NO_DEFAULT_PATH)
    endif()
    include("${CMAKE_CURRENT_SOURCE_DIR}/RemoteInstance.cmake")
    ue_add_remote_instance_example(ue-remote-instance-consumer "${CMAKE_CURRENT_SOURCE_DIR}" ON "" test)
endif()
