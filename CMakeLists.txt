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

add_library(ue_core STATIC
    src/Version.cpp
    src/foundation/Error.cpp
    src/behavior/ReadUpTo.cpp
    src/authority/FileReadAccess.cpp
)

add_library(ue::core ALIAS ue_core)

set_target_properties(ue_core PROPERTIES
    EXPORT_NAME core
)

target_compile_features(ue_core PUBLIC cxx_std_23)

target_include_directories(ue_core
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(ue_core PRIVATE
    UE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    UE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    UE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
)

ue_enable_warnings(ue_core)

if(UE_BUILD_REMOTE_INTERACTION)
    if(NOT (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
        message(FATAL_ERROR "The initial remote interaction profile requires Windows or Linux")
    endif()
    find_package(OpenSSL 3.0 REQUIRED COMPONENTS SSL Crypto)
    find_package(Threads REQUIRED)
    add_library(ue_remote INTERFACE)
    add_library(ue::remote ALIAS ue_remote)
    target_link_libraries(ue_remote INTERFACE ue::core OpenSSL::SSL OpenSSL::Crypto)
    if(WIN32)
        target_link_libraries(ue_remote INTERFACE ws2_32)
    endif()
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/RemoteInstance.cmake")
    if(BUILD_TESTING)
        add_executable(ue_remote_tls_tests tests/RemoteTlsTests.cpp)
        target_link_libraries(ue_remote_tls_tests PRIVATE ue::core OpenSSL::SSL OpenSSL::Crypto)
        ue_enable_warnings(ue_remote_tls_tests)
        add_test(NAME ue.remote_tls COMMAND ue_remote_tls_tests)
        set_tests_properties(ue.remote_tls PROPERTIES TIMEOUT 30)
        ue_add_remote_instance_example(ue_remote_instance_tests
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
            "${UE_WARNINGS_AS_ERRORS}" ue.remote_instance test)
    endif()
    if(UE_BUILD_BENCHMARKS)
        ue_add_remote_instance_example(ue_remote_instance_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
            "${UE_WARNINGS_AS_ERRORS}" "" benchmarks)
        ue_add_remote_instance_example(ue_remote_instance_allocation_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
            "${UE_WARNINGS_AS_ERRORS}" "" benchmarks)
        target_compile_definitions(ue_remote_instance_allocation_benchmarks
            PRIVATE UE_REMOTE_INSTANCE_ALLOCATION_BENCHMARK=1)
        target_sources(ue_remote_instance_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
        target_include_directories(ue_remote_instance_allocation_benchmarks PRIVATE benchmarks)
    endif()
endif()

# The reference producer is a test/benchmark fixture, never part of ue_core.
if(BUILD_TESTING OR UE_BUILD_BENCHMARKS)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeAbi.cmake")
    add_library(ue_abi_fixture STATIC
        examples/sdk-consumer/NativeAbiProducer.c
    )
    target_include_directories(ue_abi_fixture PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )
    ue_configure_abi_c(ue_abi_fixture "${UE_WARNINGS_AS_ERRORS}")
endif()

if(BUILD_TESTING)
    add_executable(ue_native_abi_tests
        examples/sdk-consumer/NativeAbiConsumer.cpp
    )
    target_link_libraries(ue_native_abi_tests PRIVATE ue_abi_fixture)
    ue_enable_warnings(ue_native_abi_tests)
    add_test(NAME ue.native_abi COMMAND ue_native_abi_tests)

    add_executable(ue_abi_negotiation_tests examples/sdk-consumer/AbiNegotiationConsumer.cpp)
    target_link_libraries(ue_abi_negotiation_tests PRIVATE ue_abi_fixture)
    ue_enable_warnings(ue_abi_negotiation_tests)
    add_test(NAME ue.abi_negotiation COMMAND ue_abi_negotiation_tests)

    add_executable(ue_extension_discovery_tests examples/sdk-consumer/ExtensionDiscoveryConsumer.cpp)
    target_link_libraries(ue_extension_discovery_tests PRIVATE ue::core)
    ue_enable_warnings(ue_extension_discovery_tests)
    add_test(NAME ue.extension_discovery COMMAND ue_extension_discovery_tests)

    add_executable(ue_extension_dependencies_tests examples/sdk-consumer/ExtensionDependenciesConsumer.cpp)
    target_link_libraries(ue_extension_dependencies_tests PRIVATE ue::core)
    ue_enable_warnings(ue_extension_dependencies_tests)
    add_test(NAME ue.extension_dependencies COMMAND ue_extension_dependencies_tests)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeLoader.cmake")
    ue_add_native_loader_example(ue_native_loader_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}")
    add_test(NAME ue.native_loader
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_LOADER_EXE=$<TARGET_FILE:ue_native_loader_tests>"
            "-DUE_LOADER_GOOD=$<TARGET_FILE:ue_native_loader_tests-good>"
            "-DUE_LOADER_MISSING=$<TARGET_FILE:ue_native_loader_tests-missing>"
            "-DUE_LOADER_MALFORMED=$<TARGET_FILE:ue_native_loader_tests-malformed>"
            "-DUE_LOADER_MARKER=$<TARGET_FILE_DIR:ue_native_loader_tests>/ue-native-loader-tests.marker"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeLoaderRun.cmake")

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeActivation.cmake")
    ue_add_native_activation_example(ue_native_activation_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}")
    add_test(NAME ue.native_activation
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_ACTIVATION_EXE=$<TARGET_FILE:ue_native_activation_tests>"
            "-DUE_ACTIVATION_GOOD=$<TARGET_FILE:ue_native_activation_tests-good>"
            "-DUE_ACTIVATION_LOAD_ONLY=$<TARGET_FILE:ue_native_activation_tests-load_only>"
            "-DUE_ACTIVATION_BAD_INTERFACE=$<TARGET_FILE:ue_native_activation_tests-bad_interface>"
            "-DUE_ACTIVATION_PARTIAL=$<TARGET_FILE:ue_native_activation_tests-partial>"
            "-DUE_ACTIVATION_DIRTY=$<TARGET_FILE:ue_native_activation_tests-dirty>"
            "-DUE_ACTIVATION_BAD_VERSION=$<TARGET_FILE:ue_native_activation_tests-bad_version>"
            "-DUE_ACTIVATION_NULL_INSTANCE=$<TARGET_FILE:ue_native_activation_tests-null_instance>"
            "-DUE_ACTIVATION_BAD_STATUS=$<TARGET_FILE:ue_native_activation_tests-bad_status>"
            "-DUE_ACTIVATION_CHANGED_FAILURE=$<TARGET_FILE:ue_native_activation_tests-changed_failure>"
            "-DUE_ACTIVATION_NO_STATE=$<TARGET_FILE:ue_native_activation_tests-no_state>"
            "-DUE_ACTIVATION_MARKER=$<TARGET_FILE_DIR:ue_native_activation_tests>/ue-native-activation-tests.marker"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeActivationRun.cmake")

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativePublication.cmake")
    ue_add_native_publication_example(ue_native_publication_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" ue.native_publication)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeLifetime.cmake")
    ue_add_native_lifetime_example(ue_native_lifetime_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" ue.native_lifetime)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/ExtensionLoading.cmake")
    ue_add_extension_loading_example(ue_extension_loading_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" ue.extension_loading)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeReplacement.cmake")
    ue_add_native_replacement_example(ue_native_replacement_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" ue.native_replacement)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/ExternalProcess.cmake")
    ue_add_external_process_example(ue_external_process_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue.external_process)
    add_executable(ue_boundary_frame_tests examples/sdk-consumer/BoundaryFrameConsumer.cpp)
    target_link_libraries(ue_boundary_frame_tests PRIVATE ue::core)
    target_compile_features(ue_boundary_frame_tests PRIVATE cxx_std_23)
    set_target_properties(ue_boundary_frame_tests PROPERTIES COMPILE_WARNING_AS_ERROR "${UE_WARNINGS_AS_ERRORS}")
    if(MSVC)
        target_compile_options(ue_boundary_frame_tests PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(ue_boundary_frame_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME ue.boundary_frame COMMAND ue_boundary_frame_tests)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/LocalTransport.cmake")
    ue_add_local_transport_example(ue_local_transport_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue_external_process_tests-fixture ue.local_transport)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/ExternalSession.cmake")
    ue_add_external_session_example(ue_external_session_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue.external_session)
    add_executable(ue_isolation_tests examples/sdk-consumer/IsolationConsumer.cpp)
    target_link_libraries(ue_isolation_tests PRIVATE ue::core)
    ue_enable_warnings(ue_isolation_tests)
    add_test(NAME ue.isolation_admission COMMAND ue_isolation_tests)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/WindowsLpac.cmake")
    ue_add_windows_lpac_example(ue_windows_job_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue.windows_job_preparation)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/LinuxNative.cmake")
    ue_add_linux_native_example(ue_linux_native_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue.linux_native_preparation)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/ResourceControl.cmake")
    ue_add_resource_control_example(ue_resource_control_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue.resource_control)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/LocalInstance.cmake")
    ue_add_local_instance_example(ue_local_instance_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue.local_instance test)
endif()

if(UE_BUILD_BENCHMARKS)
    if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
        include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/LocalInstance.cmake")
        ue_add_local_instance_example(ue_local_instance_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "" benchmarks)
        ue_add_local_instance_example(ue_local_instance_allocation_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "" benchmarks)
        target_compile_definitions(ue_local_instance_allocation_benchmarks
            PRIVATE UE_LOCAL_INSTANCE_ALLOCATION_BENCHMARK=1)
        target_sources(ue_local_instance_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
        target_include_directories(ue_local_instance_allocation_benchmarks PRIVATE benchmarks)
    endif()
    if(WIN32 OR (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"))
        include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/ResourceControl.cmake")
        ue_add_resource_control_example(ue_resource_control_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
        ue_add_resource_control_example(ue_resource_control_allocation_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
        target_compile_definitions(ue_resource_control_benchmarks PRIVATE UE_RESOURCE_CONTROL_BENCHMARK=1)
        target_compile_definitions(ue_resource_control_allocation_benchmarks PRIVATE UE_RESOURCE_CONTROL_ALLOCATION_BENCHMARK=1)
        target_sources(ue_resource_control_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
        target_include_directories(ue_resource_control_allocation_benchmarks PRIVATE benchmarks)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
        include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/LinuxNative.cmake")
        ue_add_linux_native_example(ue_linux_native_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
        ue_add_linux_native_example(ue_linux_native_allocation_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
        target_compile_definitions(ue_linux_native_benchmarks PRIVATE UE_LINUX_NATIVE_BENCHMARK=1)
        target_compile_definitions(ue_linux_native_allocation_benchmarks PRIVATE
            UE_LINUX_NATIVE_ALLOCATION_BENCHMARK=1)
        target_sources(ue_linux_native_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
        target_include_directories(ue_linux_native_allocation_benchmarks PRIVATE benchmarks)
    endif()
    if(WIN32)
        include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/WindowsLpac.cmake")
        ue_add_windows_lpac_example(ue_windows_lpac_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
        ue_add_windows_lpac_example(ue_windows_lpac_allocation_benchmarks
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
        target_compile_definitions(ue_windows_lpac_benchmarks PRIVATE UE_WINDOWS_LPAC_BENCHMARK=1)
        target_compile_definitions(ue_windows_lpac_allocation_benchmarks PRIVATE
            UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK=1)
        target_sources(ue_windows_lpac_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
        target_include_directories(ue_windows_lpac_allocation_benchmarks PRIVATE benchmarks)
    endif()
    add_executable(ue_native_abi_benchmarks
        benchmarks/NativeAbiBenchmarks.cpp
        benchmarks/NativeAbiReference.cpp
    )
    add_executable(ue_native_abi_allocation_benchmarks
        benchmarks/NativeAbiBenchmarks.cpp
        benchmarks/NativeAbiReference.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_native_abi_allocation_benchmarks PRIVATE
        UE_NATIVE_ABI_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_native_abi_benchmarks ue_native_abi_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue_abi_fixture)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()
endif()

if(UE_BUILD_BENCHMARKS)
    add_executable(ue_abi_negotiation_benchmarks
        benchmarks/AbiNegotiationBenchmarks.cpp
        benchmarks/AbiNegotiationReference.cpp
    )
    add_executable(ue_abi_negotiation_allocation_benchmarks
        benchmarks/AbiNegotiationBenchmarks.cpp
        benchmarks/AbiNegotiationReference.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_abi_negotiation_allocation_benchmarks PRIVATE
        UE_ABI_NEGOTIATION_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_abi_negotiation_benchmarks ue_abi_negotiation_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue_abi_fixture)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()
endif()

if(UE_BUILD_BENCHMARKS)
    add_executable(ue_extension_discovery_benchmarks
        benchmarks/ExtensionDiscoveryBenchmarks.cpp
        benchmarks/ExtensionDiscoveryReference.cpp
    )
    add_executable(ue_extension_discovery_allocation_benchmarks
        benchmarks/ExtensionDiscoveryBenchmarks.cpp
        benchmarks/ExtensionDiscoveryReference.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_extension_discovery_allocation_benchmarks PRIVATE
        UE_EXTENSION_DISCOVERY_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_extension_discovery_benchmarks ue_extension_discovery_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()
endif()

if(UE_BUILD_BENCHMARKS)
    add_executable(ue_extension_dependencies_benchmarks
        benchmarks/ExtensionDependenciesBenchmarks.cpp
        benchmarks/ExtensionDependenciesReference.cpp
    )
    add_executable(ue_extension_dependencies_allocation_benchmarks
        benchmarks/ExtensionDependenciesBenchmarks.cpp
        benchmarks/ExtensionDependenciesReference.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_extension_dependencies_allocation_benchmarks PRIVATE
        UE_EXTENSION_DEPENDENCIES_ALLOCATION_BENCHMARK=1
        UE_ALLOCATION_FAILURE_INJECTION=1
    )
    foreach(target IN ITEMS ue_extension_dependencies_benchmarks ue_extension_dependencies_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()
endif()

if(UE_BUILD_BENCHMARKS)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeLoader.cmake")
    ue_add_native_loader_example(ue_native_loader_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}")
    ue_add_native_loader_example(ue_native_loader_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}")
    foreach(target IN ITEMS ue_native_loader_benchmarks ue_native_loader_allocation_benchmarks)
        target_sources(${target} PRIVATE benchmarks/NativeLoaderReference.cpp)
        target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    endforeach()
    target_sources(ue_native_loader_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_native_loader_benchmarks PRIVATE UE_NATIVE_LOADER_BENCHMARK=1)
    target_compile_definitions(ue_native_loader_allocation_benchmarks PRIVATE
        UE_NATIVE_LOADER_ALLOCATION_BENCHMARK=1)
    add_custom_target(ue_run_native_loader_benchmarks DEPENDS ue_native_loader_benchmarks-run)
    add_custom_target(ue_run_native_loader_allocation_benchmarks
        DEPENDS ue_native_loader_allocation_benchmarks-run)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeActivation.cmake")
    ue_add_native_activation_example(ue_native_activation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}")
    ue_add_native_activation_example(ue_native_activation_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}")
    target_sources(ue_native_activation_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_include_directories(ue_native_activation_allocation_benchmarks PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    target_compile_definitions(ue_native_activation_benchmarks PRIVATE UE_NATIVE_ACTIVATION_BENCHMARK=1)
    target_compile_definitions(ue_native_activation_allocation_benchmarks PRIVATE
        UE_NATIVE_ACTIVATION_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    add_custom_target(ue_run_native_activation_benchmarks DEPENDS ue_native_activation_benchmarks-run)
    add_custom_target(ue_run_native_activation_allocation_benchmarks
        DEPENDS ue_native_activation_allocation_benchmarks-run)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativePublication.cmake")
    ue_add_native_publication_example(ue_native_publication_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    ue_add_native_publication_example(ue_native_publication_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    target_sources(ue_native_publication_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_include_directories(ue_native_publication_allocation_benchmarks PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    target_compile_definitions(ue_native_publication_benchmarks PRIVATE UE_NATIVE_PUBLICATION_BENCHMARK=1)
    target_compile_definitions(ue_native_publication_allocation_benchmarks PRIVATE
        UE_NATIVE_PUBLICATION_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    add_custom_target(ue_run_native_publication_benchmarks DEPENDS ue_native_publication_benchmarks-run)
    add_custom_target(ue_run_native_publication_allocation_benchmarks
        DEPENDS ue_native_publication_allocation_benchmarks-run)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeLifetime.cmake")
    ue_add_native_lifetime_example(ue_native_lifetime_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    ue_add_native_lifetime_example(ue_native_lifetime_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    target_sources(ue_native_lifetime_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_include_directories(ue_native_lifetime_allocation_benchmarks PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    target_compile_definitions(ue_native_lifetime_benchmarks PRIVATE UE_NATIVE_LIFETIME_BENCHMARK=1)
    target_compile_definitions(ue_native_lifetime_allocation_benchmarks PRIVATE
        UE_NATIVE_LIFETIME_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    add_custom_target(ue_run_native_lifetime_benchmarks DEPENDS ue_native_lifetime_benchmarks-run)
    add_custom_target(ue_run_native_lifetime_allocation_benchmarks
        DEPENDS ue_native_lifetime_allocation_benchmarks-run)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/ExtensionLoading.cmake")
    ue_add_extension_loading_example(ue_extension_loading_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    ue_add_extension_loading_example(ue_extension_loading_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    target_sources(ue_extension_loading_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_include_directories(ue_extension_loading_allocation_benchmarks PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    target_compile_definitions(ue_extension_loading_benchmarks PRIVATE UE_EXTENSION_LOADING_BENCHMARK=1)
    target_compile_definitions(ue_extension_loading_allocation_benchmarks PRIVATE
        UE_EXTENSION_LOADING_ALLOCATION_BENCHMARK=1)
    add_custom_target(ue_run_extension_loading_benchmarks DEPENDS ue_extension_loading_benchmarks-run)
    add_custom_target(ue_run_extension_loading_allocation_benchmarks
        DEPENDS ue_extension_loading_allocation_benchmarks-run)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeReplacement.cmake")
    ue_add_native_replacement_example(ue_native_replacement_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    ue_add_native_replacement_example(ue_native_replacement_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${CMAKE_CURRENT_SOURCE_DIR}/include" "${UE_WARNINGS_AS_ERRORS}" "")
    target_sources(ue_native_replacement_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_include_directories(ue_native_replacement_allocation_benchmarks PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    target_compile_definitions(ue_native_replacement_benchmarks PRIVATE UE_NATIVE_REPLACEMENT_BENCHMARK=1)
    target_compile_definitions(ue_native_replacement_allocation_benchmarks PRIVATE
        UE_NATIVE_REPLACEMENT_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    add_custom_target(ue_run_native_replacement_benchmarks DEPENDS ue_native_replacement_benchmarks-run)
    add_custom_target(ue_run_native_replacement_allocation_benchmarks
        DEPENDS ue_native_replacement_allocation_benchmarks-run)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/ExternalProcess.cmake")
    ue_add_external_process_example(ue_external_process_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
    ue_add_external_process_example(ue_external_process_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer" "${UE_WARNINGS_AS_ERRORS}" "")
    target_sources(ue_external_process_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_include_directories(ue_external_process_allocation_benchmarks PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    target_compile_definitions(ue_external_process_benchmarks PRIVATE UE_PROCESS_BENCHMARK=1)
    target_compile_definitions(ue_external_process_allocation_benchmarks PRIVATE
        UE_PROCESS_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    add_custom_target(ue_run_external_process_benchmarks DEPENDS ue_external_process_benchmarks-run)
    add_custom_target(ue_run_external_process_allocation_benchmarks
        DEPENDS ue_external_process_allocation_benchmarks-run)

    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/LocalTransport.cmake")
    ue_add_local_transport_example(ue_local_transport_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue_external_process_benchmarks-fixture "")
    ue_add_local_transport_example(ue_local_transport_allocation_benchmarks
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
        "${UE_WARNINGS_AS_ERRORS}" ue_external_process_benchmarks-fixture "")
    target_sources(ue_local_transport_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
    target_include_directories(ue_local_transport_allocation_benchmarks PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
    target_compile_definitions(ue_local_transport_benchmarks PRIVATE UE_LOCAL_TRANSPORT_BENCHMARK=1)
    target_compile_definitions(ue_local_transport_allocation_benchmarks PRIVATE
        UE_LOCAL_TRANSPORT_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    add_custom_target(ue_run_local_transport_benchmarks DEPENDS ue_local_transport_benchmarks-run)
    add_custom_target(ue_run_local_transport_allocation_benchmarks
        DEPENDS ue_local_transport_allocation_benchmarks-run)

    add_executable(ue_external_session_benchmark_fixture
        examples/sdk-consumer/ExternalSessionProducer.cpp)
    target_compile_features(ue_external_session_benchmark_fixture PRIVATE cxx_std_23)
    ue_enable_warnings(ue_external_session_benchmark_fixture)
    set_target_properties(ue_external_session_benchmark_fixture PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    add_executable(ue_external_session_benchmarks benchmarks/ExternalSessionBenchmarks.cpp)
    add_executable(ue_external_session_allocation_benchmarks
        benchmarks/ExternalSessionBenchmarks.cpp benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_external_session_allocation_benchmarks PRIVATE
        UE_EXTERNAL_SESSION_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    foreach(target IN ITEMS ue_external_session_benchmarks ue_external_session_allocation_benchmarks)
        target_include_directories(${target} PRIVATE examples/sdk-consumer benchmarks)
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
        target_compile_features(${target} PRIVATE cxx_std_23)
        ue_enable_warnings(${target})
        if(WIN32)
            target_link_libraries(${target} PRIVATE advapi32)
        endif()
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
                "$<TARGET_FILE:ue_external_session_benchmark_fixture>"
                "${CMAKE_CURRENT_BINARY_DIR}/${target}.marker"
            DEPENDS ${target} ue_external_session_benchmark_fixture
            VERBATIM USES_TERMINAL)
    endforeach()

    add_executable(ue_isolation_benchmarks
        benchmarks/IsolationBenchmarks.cpp benchmarks/IsolationWorkload.cpp)
    add_executable(ue_isolation_allocation_benchmarks
        benchmarks/IsolationBenchmarks.cpp benchmarks/IsolationWorkload.cpp
        benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_isolation_allocation_benchmarks PRIVATE
        UE_ISOLATION_ALLOCATION_BENCHMARK=1)
    foreach(target IN ITEMS ue_isolation_benchmarks ue_isolation_allocation_benchmarks)
        target_include_directories(${target} PRIVATE examples/sdk-consumer)
        target_link_libraries(${target} PRIVATE ue::core)
        target_compile_features(${target} PRIVATE cxx_std_23)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM USES_TERMINAL)
    endforeach()

    add_executable(ue_boundary_benchmarks
        benchmarks/BoundaryBenchmarks.cpp benchmarks/BoundaryWorkload.cpp)
    add_executable(ue_boundary_allocation_benchmarks
        benchmarks/BoundaryBenchmarks.cpp benchmarks/BoundaryWorkload.cpp
        benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_boundary_allocation_benchmarks PRIVATE
        UE_BOUNDARY_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
    foreach(target IN ITEMS ue_boundary_benchmarks ue_boundary_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        target_compile_features(${target} PRIVATE cxx_std_23)
        ue_enable_warnings(${target})
        if(WIN32)
            target_link_libraries(${target} PRIVATE advapi32)
        endif()
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM USES_TERMINAL)
    endforeach()
endif()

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

if(UE_BUILD_BENCHMARKS)
    if(BUILD_TESTING)
        add_executable(ue_invocation_allocation_failure_tests
            tests/InvocationAllocationTests.cpp
            benchmarks/AllocationTracking.cpp
        )

        target_include_directories(
            ue_invocation_allocation_failure_tests PRIVATE
            benchmarks
        )

        target_compile_definitions(
            ue_invocation_allocation_failure_tests PRIVATE
            UE_ALLOCATION_FAILURE_INJECTION=1
        )

        target_link_libraries(
            ue_invocation_allocation_failure_tests PRIVATE
            ue::core
        )

        ue_enable_warnings(ue_invocation_allocation_failure_tests)

        set_target_properties(
            ue_invocation_allocation_failure_tests PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        add_test(
            NAME ue.invocation_allocation_failure
            COMMAND ue_invocation_allocation_failure_tests
            CONFIGURATIONS Release
        )
    endif()

    add_executable(ue_deferred_benchmarks
        benchmarks/DeferredBenchmarks.cpp
        benchmarks/DeferredBenchmarkOperations.cpp
        examples/sdk-consumer/DeferredProvider.cpp
        examples/sdk-consumer/DeferredTarget.cpp
    )
    add_executable(ue_deferred_allocation_benchmarks
        benchmarks/DeferredBenchmarks.cpp
        benchmarks/DeferredBenchmarkOperations.cpp
        examples/sdk-consumer/DeferredProvider.cpp
        examples/sdk-consumer/DeferredTarget.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_deferred_allocation_benchmarks PRIVATE
        UE_DEFERRED_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_deferred_benchmarks ue_deferred_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_framed_benchmarks
        benchmarks/FramedBenchmarks.cpp
        benchmarks/FramedBenchmarkOperations.cpp
        examples/sdk-consumer/FramedCodec.cpp
        examples/sdk-consumer/FramedParticipant.cpp
    )
    add_executable(ue_framed_allocation_benchmarks
        benchmarks/FramedBenchmarks.cpp
        benchmarks/FramedBenchmarkOperations.cpp
        examples/sdk-consumer/FramedCodec.cpp
        examples/sdk-consumer/FramedParticipant.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_framed_allocation_benchmarks PRIVATE
        UE_FRAMED_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_framed_benchmarks ue_framed_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_restrictive_benchmarks
        benchmarks/RestrictiveBenchmarks.cpp
        benchmarks/RestrictiveBenchmarkOperations.cpp
        examples/sdk-consumer/RestrictivePolicy.cpp
        examples/sdk-consumer/RestrictiveTarget.cpp
    )
    add_executable(ue_restrictive_allocation_benchmarks
        benchmarks/RestrictiveBenchmarks.cpp
        benchmarks/RestrictiveBenchmarkOperations.cpp
        examples/sdk-consumer/RestrictivePolicy.cpp
        examples/sdk-consumer/RestrictiveTarget.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_restrictive_allocation_benchmarks PRIVATE
        UE_RESTRICTIVE_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_restrictive_benchmarks ue_restrictive_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_points_benchmarks
        benchmarks/PointBenchmarks.cpp
        benchmarks/PointBenchmarkOperations.cpp
    )
    add_executable(ue_points_allocation_benchmarks
        benchmarks/PointBenchmarks.cpp
        benchmarks/PointBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_points_allocation_benchmarks PRIVATE
        UE_POINTS_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_points_benchmarks ue_points_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_recursive_benchmarks
        benchmarks/RecursiveBenchmarks.cpp
        benchmarks/RecursiveBenchmarkOperations.cpp
    )
    add_executable(ue_recursive_allocation_benchmarks
        benchmarks/RecursiveBenchmarks.cpp
        benchmarks/RecursiveBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_recursive_allocation_benchmarks PRIVATE
        UE_RECURSIVE_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_recursive_benchmarks ue_recursive_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_control_benchmarks
        benchmarks/ControlBenchmarks.cpp
        benchmarks/ControlBenchmarkOperations.cpp
    )
    add_executable(ue_control_allocation_benchmarks
        benchmarks/ControlBenchmarks.cpp
        benchmarks/ControlBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_control_allocation_benchmarks PRIVATE
        UE_CONTROL_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_control_benchmarks ue_control_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_sequence_benchmarks
        benchmarks/SequenceBenchmarks.cpp
        benchmarks/SequenceBenchmarkOperations.cpp
    )
    add_executable(ue_sequence_allocation_benchmarks
        benchmarks/SequenceBenchmarks.cpp
        benchmarks/SequenceBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_sequence_allocation_benchmarks PRIVATE
        UE_SEQUENCE_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_sequence_benchmarks ue_sequence_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_composition_benchmarks
        benchmarks/CompositionBenchmarks.cpp
        benchmarks/CompositionBenchmarkOperations.cpp
    )
    add_executable(ue_composition_allocation_benchmarks
        benchmarks/CompositionBenchmarks.cpp
        benchmarks/CompositionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_composition_allocation_benchmarks PRIVATE
        UE_COMPOSITION_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_composition_benchmarks ue_composition_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_invocation_benchmarks
        benchmarks/InvocationBenchmarks.cpp
        benchmarks/InvocationBenchmarkOperations.cpp
    )

    add_executable(ue_invocation_allocation_benchmarks
        benchmarks/InvocationBenchmarks.cpp
        benchmarks/InvocationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_invocation_allocation_benchmarks PRIVATE
        UE_INVOCATION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_invocation_benchmarks
        ue_invocation_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_dynamic_foundation_benchmarks
        benchmarks/DynamicFoundationBenchmarks.cpp
        benchmarks/DynamicFoundationBenchmarkOperations.cpp
    )

    add_executable(ue_dynamic_foundation_allocation_benchmarks
        benchmarks/DynamicFoundationBenchmarks.cpp
        benchmarks/DynamicFoundationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_dynamic_foundation_allocation_benchmarks PRIVATE
        UE_DYNAMIC_FOUNDATION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_dynamic_foundation_benchmarks
        ue_dynamic_foundation_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_execution_lifecycle_benchmarks
        benchmarks/ExecutionLifecycleBenchmarks.cpp
        benchmarks/ExecutionLifecycleBenchmarkOperations.cpp
    )

    add_executable(ue_execution_lifecycle_allocation_benchmarks
        benchmarks/ExecutionLifecycleBenchmarks.cpp
        benchmarks/ExecutionLifecycleBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_execution_lifecycle_allocation_benchmarks PRIVATE
        UE_EXECUTION_LIFECYCLE_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_execution_lifecycle_benchmarks
        ue_execution_lifecycle_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_execution_context_benchmarks
        benchmarks/ExecutionContextBenchmarks.cpp
        benchmarks/ExecutionContextBenchmarkOperations.cpp
    )

    add_executable(ue_execution_context_allocation_benchmarks
        benchmarks/ExecutionContextBenchmarks.cpp
        benchmarks/ExecutionContextBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_execution_context_allocation_benchmarks PRIVATE
        UE_EXECUTION_CONTEXT_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_execution_context_benchmarks
        ue_execution_context_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_completion_benchmarks
        benchmarks/CompletionBenchmarks.cpp
        benchmarks/CompletionBenchmarkOperations.cpp
    )

    add_executable(ue_completion_allocation_benchmarks
        benchmarks/CompletionBenchmarks.cpp
        benchmarks/CompletionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_completion_allocation_benchmarks PRIVATE
        UE_COMPLETION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_completion_benchmarks
        ue_completion_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_cancellation_temporal_benchmarks
        benchmarks/CancellationTemporalBenchmarks.cpp
        benchmarks/CancellationTemporalBenchmarkOperations.cpp
    )

    add_executable(ue_cancellation_temporal_allocation_benchmarks
        benchmarks/CancellationTemporalBenchmarks.cpp
        benchmarks/CancellationTemporalBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_cancellation_temporal_allocation_benchmarks PRIVATE
        UE_CANCELLATION_TEMPORAL_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_cancellation_temporal_benchmarks
        ue_cancellation_temporal_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_concurrent_execution_benchmarks
        benchmarks/ConcurrentExecutionBenchmarks.cpp
        benchmarks/ConcurrentExecutionBenchmarkOperations.cpp
    )

    add_executable(ue_concurrent_execution_allocation_benchmarks
        benchmarks/ConcurrentExecutionBenchmarks.cpp
        benchmarks/ConcurrentExecutionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_concurrent_execution_allocation_benchmarks PRIVATE
        UE_CONCURRENT_EXECUTION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_concurrent_execution_benchmarks
        ue_concurrent_execution_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_messages_benchmarks
        benchmarks/MessageBenchmarks.cpp
        benchmarks/MessageBenchmarkOperations.cpp
    )

    add_executable(ue_messages_allocation_benchmarks
        benchmarks/MessageBenchmarks.cpp
        benchmarks/MessageBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_messages_allocation_benchmarks PRIVATE
        UE_MESSAGES_ALLOCATION_BENCHMARK=1
        UE_ALLOCATION_FAILURE_INJECTION=1
    )

    foreach(target IN ITEMS
        ue_messages_benchmarks
        ue_messages_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_events_benchmarks
        benchmarks/EventBenchmarks.cpp
        benchmarks/EventBenchmarkOperations.cpp
    )

    add_executable(ue_events_allocation_benchmarks
        benchmarks/EventBenchmarks.cpp
        benchmarks/EventBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_events_allocation_benchmarks PRIVATE
        UE_EVENTS_ALLOCATION_BENCHMARK=1
        UE_ALLOCATION_FAILURE_INJECTION=1
    )

    foreach(target IN ITEMS
        ue_events_benchmarks
        ue_events_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_streams_benchmarks
        benchmarks/StreamBenchmarks.cpp
        benchmarks/StreamBenchmarkOperations.cpp
    )

    add_executable(ue_streams_allocation_benchmarks
        benchmarks/StreamBenchmarks.cpp
        benchmarks/StreamBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_streams_allocation_benchmarks PRIVATE
        UE_STREAMS_ALLOCATION_BENCHMARK=1
        UE_ALLOCATION_FAILURE_INJECTION=1
    )

    foreach(target IN ITEMS
        ue_streams_benchmarks
        ue_streams_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_flow_control_benchmarks
        benchmarks/FlowControlBenchmarks.cpp
    )

    add_executable(ue_flow_control_allocation_benchmarks
        benchmarks/FlowControlBenchmarks.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_flow_control_allocation_benchmarks PRIVATE
        UE_FLOW_CONTROL_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_flow_control_benchmarks
        ue_flow_control_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_authority_benchmarks
        benchmarks/AuthorityBenchmarks.cpp
        benchmarks/AuthorityBenchmarkOperations.cpp
    )

    add_executable(ue_authority_allocation_benchmarks
        benchmarks/AuthorityBenchmarks.cpp
        benchmarks/AuthorityBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_authority_allocation_benchmarks PRIVATE
        UE_AUTHORITY_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_authority_benchmarks
        ue_authority_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_resolution_benchmarks
        benchmarks/ResolutionBenchmarks.cpp
        benchmarks/ResolutionBenchmarkOperations.cpp
    )

    add_executable(ue_resolution_allocation_benchmarks
        benchmarks/ResolutionBenchmarks.cpp
        benchmarks/ResolutionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_resolution_allocation_benchmarks PRIVATE
        UE_RESOLUTION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_resolution_benchmarks
        ue_resolution_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_contribution_benchmarks
        benchmarks/ContributionBenchmarks.cpp
        benchmarks/ContributionBenchmarkOperations.cpp
    )

    add_executable(ue_contribution_allocation_benchmarks
        benchmarks/ContributionBenchmarks.cpp
        benchmarks/ContributionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_contribution_allocation_benchmarks PRIVATE
        UE_CONTRIBUTION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_contribution_benchmarks
        ue_contribution_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_contract_benchmarks
        benchmarks/ContractBenchmarks.cpp
        benchmarks/ContractBenchmarkOperations.cpp
    )

    add_executable(ue_contract_allocation_benchmarks
        benchmarks/ContractBenchmarks.cpp
        benchmarks/ContractBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_contract_allocation_benchmarks PRIVATE
        UE_CONTRACT_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_contract_benchmarks
        ue_contract_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_conversion_benchmarks
        benchmarks/ConversionBenchmarks.cpp
        benchmarks/ConversionBenchmarkOperations.cpp
    )

    add_executable(ue_conversion_allocation_benchmarks
        benchmarks/ConversionBenchmarks.cpp
        benchmarks/ConversionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_conversion_allocation_benchmarks PRIVATE
        UE_CONVERSION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_conversion_benchmarks
        ue_conversion_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_representation_benchmarks
        benchmarks/RepresentationBenchmarks.cpp
        benchmarks/RepresentationBenchmarkOperations.cpp
    )

    add_executable(ue_representation_allocation_benchmarks
        benchmarks/RepresentationBenchmarks.cpp
        benchmarks/RepresentationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_representation_allocation_benchmarks PRIVATE
        UE_REPRESENTATION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_representation_benchmarks
        ue_representation_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_information_benchmarks
        benchmarks/InformationBenchmarks.cpp
        benchmarks/InformationBenchmarkOperations.cpp
    )

    target_link_libraries(ue_information_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_information_benchmarks)

    set_target_properties(ue_information_benchmarks PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
    )

    add_custom_target(
        ue_run_information_benchmarks
        COMMAND "$<TARGET_FILE:ue_information_benchmarks>"
        DEPENDS ue_information_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    add_executable(ue_information_allocation_benchmarks
        benchmarks/InformationAllocationBenchmarks.cpp
        benchmarks/InformationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_link_libraries(ue_information_allocation_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_information_allocation_benchmarks)

    set_target_properties(ue_information_allocation_benchmarks PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
    )

    add_custom_target(
        ue_run_information_allocation_benchmarks
        COMMAND "$<TARGET_FILE:ue_information_allocation_benchmarks>"
        DEPENDS ue_information_allocation_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    add_executable(ue_native_benchmarks
        benchmarks/NativeBenchmarks.cpp
    )

    target_link_libraries(ue_native_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_native_benchmarks)

    add_custom_target(
        ue_run_native_benchmarks
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_BENCHMARK_DIR=${CMAKE_CURRENT_BINARY_DIR}/ue-benchmark-data"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/PrepareFixture.cmake"
        COMMAND "${CMAKE_COMMAND}" -E chdir
            "${CMAKE_CURRENT_BINARY_DIR}/ue-benchmark-data"
            "$<TARGET_FILE:ue_native_benchmarks>"
        DEPENDS ue_native_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    add_executable(ue_allocation_benchmarks
        benchmarks/AllocationBenchmarks.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_link_libraries(ue_allocation_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_allocation_benchmarks)

    set(ue_allocation_data_dir
        "${CMAKE_CURRENT_BINARY_DIR}/ue-allocation-benchmark-data"
    )

    add_custom_target(
        ue_run_allocation_benchmarks
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_BENCHMARK_DIR=${ue_allocation_data_dir}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/PrepareFixture.cmake"
        COMMAND "${CMAKE_COMMAND}" -E chdir
            "${ue_allocation_data_dir}"
            "$<TARGET_FILE:ue_allocation_benchmarks>"
        DEPENDS ue_allocation_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(ue_idle_benchmarks
            benchmarks/IdleBenchmarks.cpp
        )

        target_link_libraries(ue_idle_benchmarks PRIVATE
            ue::core Threads::Threads
        )

        ue_enable_warnings(ue_idle_benchmarks)

        set_target_properties(ue_idle_benchmarks PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        if(WIN32)
            target_compile_definitions(ue_idle_benchmarks PRIVATE
                WIN32_LEAN_AND_MEAN
                NOMINMAX
            )

            target_link_libraries(ue_idle_benchmarks PRIVATE Psapi)
        endif()

        add_custom_target(
            ue_run_idle_benchmarks
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" reference_idle
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" engine_inactive
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" standard_worker
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" engine_worker
            DEPENDS ue_idle_benchmarks
            VERBATIM
            USES_TERMINAL
        )
    endif()

    if(UE_BUILD_APP AND (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
        add_executable(ue_process_benchmarks
            benchmarks/ProcessBenchmarks.cpp
        )

        ue_enable_warnings(ue_process_benchmarks)

        if(WIN32)
            target_compile_definitions(ue_process_benchmarks PRIVATE
                WIN32_LEAN_AND_MEAN
                NOMINMAX
            )

            target_link_libraries(ue_process_benchmarks PRIVATE Psapi)
        endif()

        set(ue_process_data_dir
            "${CMAKE_CURRENT_BINARY_DIR}/ue-process-benchmark-data"
        )

        add_custom_target(
            ue_run_process_benchmarks
            COMMAND "${CMAKE_COMMAND}"
                "-DUE_BENCHMARK_DIR=${ue_process_data_dir}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/PrepareFixture.cmake"
            COMMAND "$<TARGET_FILE:ue_process_benchmarks>"
                "$<TARGET_FILE:ue_app>"
                "${ue_process_data_dir}/ue-benchmark-fixture.bin"
            DEPENDS ue_process_benchmarks ue_app
            VERBATIM
            USES_TERMINAL
        )
    endif()
endif()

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

    file(GENERATE
        OUTPUT
            "${CMAKE_CURRENT_BINARY_DIR}/ue-authority-replacement-fixture.txt"
        CONTENT "Replacement resource"
    )

    add_executable(ue_information_tests
        tests/InformationTests.cpp
    )

    target_link_libraries(ue_information_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_information_tests)

    add_test(
        NAME ue.information
        COMMAND ue_information_tests
    )

    add_executable(ue_identity_tests
        tests/IdentityTests.cpp
    )

    target_link_libraries(ue_identity_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_identity_tests)

    add_test(
        NAME ue.identity
        COMMAND ue_identity_tests
    )

    add_executable(ue_descriptor_tests
        tests/DescriptorTests.cpp
    )

    target_link_libraries(ue_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_descriptor_tests)

    add_test(
        NAME ue.descriptor
        COMMAND ue_descriptor_tests
    )

    add_executable(ue_native_representation_tests
        tests/NativeRepresentationTests.cpp
    )

    target_link_libraries(ue_native_representation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_native_representation_tests)

    add_test(
        NAME ue.native_representation
        COMMAND ue_native_representation_tests
    )

    add_executable(ue_semantic_value_tests
        tests/SemanticValueTests.cpp
    )

    target_link_libraries(ue_semantic_value_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_semantic_value_tests)

    add_test(
        NAME ue.semantic_value
        COMMAND ue_semantic_value_tests
    )

    add_executable(ue_representation_extension_tests
        tests/RepresentationExtensionTests.cpp
    )

    target_link_libraries(ue_representation_extension_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_representation_extension_tests)

    add_test(
        NAME ue.representation_extension
        COMMAND ue_representation_extension_tests
    )

    add_executable(ue_compatibility_tests
        tests/CompatibilityTests.cpp
    )

    target_link_libraries(ue_compatibility_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_compatibility_tests)

    add_test(
        NAME ue.compatibility
        COMMAND ue_compatibility_tests
    )

    add_executable(ue_conversion_descriptor_tests
        tests/ConversionDescriptorTests.cpp
    )

    target_link_libraries(ue_conversion_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_conversion_descriptor_tests)

    add_test(
        NAME ue.conversion_descriptor
        COMMAND ue_conversion_descriptor_tests
    )

    add_executable(ue_native_conversion_tests
        tests/NativeConversionTests.cpp
    )

    target_link_libraries(ue_native_conversion_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_native_conversion_tests)

    add_test(
        NAME ue.native_conversion
        COMMAND ue_native_conversion_tests
    )

    add_executable(ue_conversion_policy_tests
        tests/ConversionPolicyTests.cpp
    )

    target_link_libraries(ue_conversion_policy_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_conversion_policy_tests)

    add_test(
        NAME ue.conversion_policy
        COMMAND ue_conversion_policy_tests
    )

    add_executable(ue_conversion_chain_tests
        tests/ConversionChainTests.cpp
    )

    target_link_libraries(ue_conversion_chain_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_conversion_chain_tests)

    add_test(
        NAME ue.conversion_chain
        COMMAND ue_conversion_chain_tests
    )

    add_executable(ue_contract_descriptor_tests
        tests/ContractDescriptorTests.cpp
    )

    target_link_libraries(ue_contract_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_descriptor_tests)

    add_test(
        NAME ue.contract_descriptor
        COMMAND ue_contract_descriptor_tests
    )

    find_package(Threads REQUIRED)
    add_executable(ue_deferred_tests examples/sdk-consumer/DeferredConsumer.cpp
        examples/sdk-consumer/DeferredProvider.cpp examples/sdk-consumer/DeferredTarget.cpp)
    target_link_libraries(ue_deferred_tests PRIVATE ue::core Threads::Threads)
    ue_enable_warnings(ue_deferred_tests)
    add_test(NAME ue.deferred COMMAND ue_deferred_tests)

    add_executable(ue_framed_tests examples/sdk-consumer/FramedConsumer.cpp
        examples/sdk-consumer/FramedCodec.cpp examples/sdk-consumer/FramedParticipant.cpp)
    target_link_libraries(ue_framed_tests PRIVATE ue::core Threads::Threads)
    ue_enable_warnings(ue_framed_tests)
    add_test(NAME ue.framed COMMAND ue_framed_tests)

    add_executable(ue_restrictive_tests examples/sdk-consumer/RestrictiveConsumer.cpp
        examples/sdk-consumer/RestrictivePolicy.cpp examples/sdk-consumer/RestrictiveTarget.cpp)
    target_link_libraries(ue_restrictive_tests PRIVATE ue::core Threads::Threads)
    ue_enable_warnings(ue_restrictive_tests)
    add_test(NAME ue.restrictive COMMAND ue_restrictive_tests)

    add_executable(ue_points_tests examples/sdk-consumer/PointConsumer.cpp)
    target_link_libraries(ue_points_tests PRIVATE ue::core)
    ue_enable_warnings(ue_points_tests)
    add_test(NAME ue.points COMMAND ue_points_tests)

    add_executable(ue_recursive_tests examples/sdk-consumer/RecursiveConsumer.cpp)
    target_link_libraries(ue_recursive_tests PRIVATE ue::core)
    ue_enable_warnings(ue_recursive_tests)
    add_test(NAME ue.recursive COMMAND ue_recursive_tests)

    add_executable(ue_control_tests examples/sdk-consumer/ControlConsumer.cpp)
    target_link_libraries(ue_control_tests PRIVATE ue::core)
    ue_enable_warnings(ue_control_tests)
    add_test(NAME ue.control COMMAND ue_control_tests)

    add_executable(ue_sequence_tests examples/sdk-consumer/SequenceConsumer.cpp)
    target_link_libraries(ue_sequence_tests PRIVATE ue::core)
    ue_enable_warnings(ue_sequence_tests)
    add_test(NAME ue.sequence COMMAND ue_sequence_tests)

    add_executable(ue_composition_tests examples/sdk-consumer/CompositionConsumer.cpp)
    target_link_libraries(ue_composition_tests PRIVATE ue::core)
    ue_enable_warnings(ue_composition_tests)
    add_test(NAME ue.composition COMMAND ue_composition_tests)

    add_executable(ue_contract_signature_tests
        tests/ContractSignatureTests.cpp
    )

    target_link_libraries(ue_contract_signature_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_signature_tests)

    add_test(
        NAME ue.contract_signature
        COMMAND ue_contract_signature_tests
    )

    add_executable(ue_argument_validation_tests
        tests/ArgumentValidationTests.cpp
    )

    target_link_libraries(ue_argument_validation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_argument_validation_tests)

    add_test(
        NAME ue.argument_validation
        COMMAND ue_argument_validation_tests
    )

    add_executable(ue_contract_conditions_tests
        tests/ContractConditionsTests.cpp
    )

    target_link_libraries(ue_contract_conditions_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_conditions_tests)

    add_test(
        NAME ue.contract_conditions
        COMMAND ue_contract_conditions_tests
    )

    add_executable(ue_contract_declarations_tests
        tests/ContractDeclarationsTests.cpp
    )

    target_link_libraries(ue_contract_declarations_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_declarations_tests)

    add_test(
        NAME ue.contract_declarations
        COMMAND ue_contract_declarations_tests
    )

    add_executable(ue_contract_view_tests
        tests/ContractViewTests.cpp
    )

    target_link_libraries(ue_contract_view_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_view_tests)

    add_test(
        NAME ue.contract_view
        COMMAND ue_contract_view_tests
    )

    add_executable(ue_contribution_descriptor_tests
        tests/ContributionDescriptorTests.cpp
    )

    target_link_libraries(ue_contribution_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_descriptor_tests)

    add_test(
        NAME ue.contribution_descriptor
        COMMAND ue_contribution_descriptor_tests
    )

    add_executable(ue_contribution_view_tests
        tests/ContributionViewTests.cpp
    )

    target_link_libraries(ue_contribution_view_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_view_tests)

    add_test(
        NAME ue.contribution_view
        COMMAND ue_contribution_view_tests
    )

    add_executable(ue_contribution_catalog_tests
        tests/ContributionCatalogTests.cpp
    )

    target_link_libraries(ue_contribution_catalog_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_catalog_tests)

    add_test(
        NAME ue.contribution_catalog
        COMMAND ue_contribution_catalog_tests
    )

    add_executable(ue_contribution_discovery_tests
        tests/ContributionDiscoveryTests.cpp
    )

    target_link_libraries(ue_contribution_discovery_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_discovery_tests)

    add_test(
        NAME ue.contribution_discovery
        COMMAND ue_contribution_discovery_tests
    )

    add_executable(ue_contribution_extension_tests
        tests/ContributionExtensionTests.cpp
    )

    target_link_libraries(ue_contribution_extension_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_extension_tests)

    add_test(
        NAME ue.contribution_extension
        COMMAND ue_contribution_extension_tests
    )

    add_executable(ue_contract_compatibility_tests
        tests/ContractCompatibilityTests.cpp
    )

    target_link_libraries(ue_contract_compatibility_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_compatibility_tests)

    add_test(
        NAME ue.contract_compatibility
        COMMAND ue_contract_compatibility_tests
    )

    add_executable(ue_contribution_resolution_tests
        tests/ContributionResolutionTests.cpp
    )

    target_link_libraries(ue_contribution_resolution_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_resolution_tests)

    add_test(
        NAME ue.contribution_resolution
        COMMAND ue_contribution_resolution_tests
    )

    add_executable(ue_contribution_binding_tests
        tests/ContributionBindingTests.cpp
    )

    target_link_libraries(ue_contribution_binding_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_binding_tests)

    add_test(
        NAME ue.contribution_binding
        COMMAND ue_contribution_binding_tests
    )

    add_executable(ue_invocation_endpoint_tests
        tests/InvocationEndpointTests.cpp
    )

    target_link_libraries(ue_invocation_endpoint_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_invocation_endpoint_tests)

    add_test(
        NAME ue.invocation_endpoint
        COMMAND ue_invocation_endpoint_tests
    )

    add_executable(ue_invocation_outputs_tests
        tests/InvocationOutputsTests.cpp
    )

    target_link_libraries(ue_invocation_outputs_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_invocation_outputs_tests)

    add_test(
        NAME ue.invocation_outputs
        COMMAND ue_invocation_outputs_tests
    )

    add_executable(ue_invocation_tests
        tests/InvocationTests.cpp
    )

    target_link_libraries(ue_invocation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_invocation_tests)

    add_test(
        NAME ue.invocation
        COMMAND ue_invocation_tests
    )

    add_executable(ue_resolved_invocation_tests
        tests/ResolvedInvocationTests.cpp
    )

    target_link_libraries(ue_resolved_invocation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_resolved_invocation_tests)

    add_test(
        NAME ue.resolved_invocation
        COMMAND ue_resolved_invocation_tests
    )

    add_executable(ue_protected_authority_tests
        tests/ProtectedAuthorityTests.cpp
    )

    target_link_libraries(ue_protected_authority_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_protected_authority_tests)

    add_test(
        NAME ue.protected_authority
        COMMAND ue_protected_authority_tests
    )

    add_executable(ue_effect_bindings_tests
        tests/EffectBindingsTests.cpp
    )

    target_link_libraries(ue_effect_bindings_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_effect_bindings_tests)

    add_test(
        NAME ue.effect_bindings
        COMMAND ue_effect_bindings_tests
    )

    add_executable(ue_protected_invocation_tests
        tests/ProtectedInvocationTests.cpp
    )

    target_link_libraries(ue_protected_invocation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_protected_invocation_tests)

    add_test(
        NAME ue.protected_invocation
        COMMAND ue_protected_invocation_tests
    )

    add_executable(ue_protected_resource_tests
        tests/ProtectedResourceTests.cpp
    )

    target_link_libraries(ue_protected_resource_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_protected_resource_tests)

    add_test(
        NAME ue.protected_resource
        COMMAND ue_protected_resource_tests
            "ue-resource-fixture.txt"
            "ue-authority-replacement-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    add_executable(ue_dynamic_foundation_tests
        tests/DynamicFoundationTests.cpp
        examples/sdk-consumer/DynamicFoundation.cpp
    )

    target_include_directories(ue_dynamic_foundation_tests PRIVATE
        examples/sdk-consumer
    )

    target_link_libraries(ue_dynamic_foundation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_dynamic_foundation_tests)

    add_test(
        NAME ue.dynamic_foundation
        COMMAND ue_dynamic_foundation_tests
    )

    add_executable(ue_execution_lifecycle_tests
        tests/ExecutionLifecycleTests.cpp
    )

    target_link_libraries(ue_execution_lifecycle_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_execution_lifecycle_tests)

    add_test(
        NAME ue.execution_lifecycle
        COMMAND ue_execution_lifecycle_tests
    )

    add_executable(ue_execution_context_tests
        tests/ExecutionContextTests.cpp
    )

    target_link_libraries(ue_execution_context_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_execution_context_tests)

    add_test(
        NAME ue.execution_context
        COMMAND ue_execution_context_tests
    )

    add_executable(ue_completion_tests
        tests/CompletionTests.cpp
    )

    target_link_libraries(ue_completion_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_completion_tests)

    add_test(
        NAME ue.completion
        COMMAND ue_completion_tests
    )
    set_tests_properties(ue.completion PROPERTIES TIMEOUT 60)

    add_executable(ue_cancellation_temporal_tests
        tests/CancellationTemporalTests.cpp
    )

    target_link_libraries(ue_cancellation_temporal_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_cancellation_temporal_tests)

    add_test(
        NAME ue.cancellation_temporal
        COMMAND ue_cancellation_temporal_tests
    )
    set_tests_properties(ue.cancellation_temporal PROPERTIES TIMEOUT 60)

    add_executable(ue_concurrent_execution_tests
        tests/ConcurrentExecutionTests.cpp
    )

    target_link_libraries(ue_concurrent_execution_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_concurrent_execution_tests)

    add_test(
        NAME ue.concurrent_execution
        COMMAND ue_concurrent_execution_tests
    )
    set_tests_properties(ue.concurrent_execution PROPERTIES TIMEOUT 60)

    add_executable(ue_messages_tests
        tests/MessageChannelTests.cpp
    )

    target_link_libraries(ue_messages_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_messages_tests)

    add_test(
        NAME ue.messages
        COMMAND ue_messages_tests
    )
    set_tests_properties(ue.messages PROPERTIES TIMEOUT 60)

    add_executable(ue_events_tests
        tests/EventSourceTests.cpp
    )

    target_link_libraries(ue_events_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_events_tests)

    add_test(
        NAME ue.events
        COMMAND ue_events_tests
    )
    set_tests_properties(ue.events PROPERTIES TIMEOUT 60)

    add_executable(ue_streams_tests
        tests/ByteStreamTests.cpp
    )

    target_link_libraries(ue_streams_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_streams_tests)

    add_test(
        NAME ue.streams
        COMMAND ue_streams_tests
    )
    set_tests_properties(ue.streams PROPERTIES TIMEOUT 60)

    add_executable(ue_flow_control_tests
        tests/FlowControlTests.cpp
    )

    target_link_libraries(ue_flow_control_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_flow_control_tests)

    add_test(
        NAME ue.flow_control
        COMMAND ue_flow_control_tests
    )
    set_tests_properties(ue.flow_control PROPERTIES TIMEOUT 60)

    add_executable(ue_execution_interaction_tests
        tests/ExecutionInteractionTests.cpp
        examples/sdk-consumer/ExecutionInteraction.cpp
    )

    target_include_directories(ue_execution_interaction_tests PRIVATE
        examples/sdk-consumer
    )

    target_link_libraries(ue_execution_interaction_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_execution_interaction_tests)

    add_test(
        NAME ue.execution_interaction
        COMMAND ue_execution_interaction_tests
    )
    set_tests_properties(ue.execution_interaction PROPERTIES TIMEOUT 60)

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
        COMMAND ue_authority_tests
            "ue-resource-fixture.txt"
            "ue-authority-replacement-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    if(UE_BUILD_APP)
        set(ue_cli_scenarios
            identity
            help
            version
            unsupported_arguments
            missing_path
            extra_path
            empty_path
            extra_help
            extra_version
            read_missing
            read_empty
            read_text
            read_binary
            read_large
            read_space
            read_unicode
        )

        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            list(APPEND ue_cli_scenarios
                read_native_bytes
                read_output_failure
            )
        endif()

        foreach(scenario IN LISTS ue_cli_scenarios)
            add_test(
                NAME ue.standalone.${scenario}
                COMMAND "${CMAKE_COMMAND}"
                    "-DUE_APP_PATH=$<TARGET_FILE:ue_app>"
                    "-DUE_EXPECTED_VERSION=${PROJECT_VERSION}"
                    "-DUE_SCENARIO=${scenario}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/StandaloneTests.cmake"
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            )
        endforeach()
    endif()
endif()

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
