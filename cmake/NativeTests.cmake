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
    # Private exchange fixtures. No Rust toolchain is required by a normal build.
    add_library(ue_bounded_producer STATIC tests/interop/NativeProducer.c)
    target_include_directories(ue_bounded_producer PRIVATE include src)
    ue_configure_abi_c(ue_bounded_producer "${UE_WARNINGS_AS_ERRORS}")
    add_executable(ue_bounded_exchange_tests tests/interop/ExchangeTests.cpp)
    add_executable(ue_bounded_exchange_tracking EXCLUDE_FROM_ALL
        tests/interop/ExchangeTests.cpp benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_bounded_exchange_tracking PRIVATE UE_ALLOCATION_FAILURE_INJECTION=1)
    target_include_directories(ue_bounded_exchange_tracking PRIVATE benchmarks)
    foreach(target IN ITEMS ue_bounded_exchange_tests ue_bounded_exchange_tracking)
        target_include_directories(${target} PRIVATE src)
        target_link_libraries(${target} PRIVATE ue::core ue_bounded_producer)
        if(WIN32)
            target_link_libraries(${target} PRIVATE advapi32)
        endif()
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    endforeach()
    add_test(NAME ue.bounded_exchange COMMAND ue_bounded_exchange_tests)
    # Optional, explicitly invoked worker qualification only.
    add_executable(ue_wasm_tests EXCLUDE_FROM_ALL tests/interop/WasmTests.cpp)
    add_executable(ue_wasm_tracking EXCLUDE_FROM_ALL tests/interop/WasmTests.cpp
        benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_wasm_tracking PRIVATE UE_ALLOCATION_FAILURE_INJECTION=1)
    target_include_directories(ue_wasm_tracking PRIVATE benchmarks)
    foreach(target IN ITEMS ue_wasm_tests ue_wasm_tracking)
        target_include_directories(${target} PRIVATE src)
        target_link_libraries(${target} PRIVATE ue::core)
        if(WIN32)
            target_link_libraries(${target} PRIVATE bcrypt advapi32)
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            find_package(OpenSSL REQUIRED COMPONENTS Crypto)
            target_link_libraries(${target} PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
        endif()
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    endforeach()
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
