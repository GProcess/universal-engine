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
            UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK=1 UE_ALLOCATION_FAILURE_INJECTION=1)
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
    if(WIN32)
        target_compile_definitions(ue_native_loader_allocation_benchmarks PRIVATE
            UE_ALLOCATION_FAILURE_INJECTION=1)
    endif()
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
        target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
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
