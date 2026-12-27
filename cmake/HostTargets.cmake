option(UE_BUILD_CAPACITY_DEPLOYMENT "Build the explicitly approved capacity host profile" OFF)
if(UE_BUILD_CAPACITY_DEPLOYMENT AND NOT UE_BUILD_HOST)
    message(FATAL_ERROR "Capacity deployment requires UE_BUILD_HOST")
endif()
if(NOT UE_BUILD_HOST)
    return()
endif()

if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The initial operational host supports Windows and Linux only")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/HostJson.cmake")
set(UE_HOST_JSON_HEADER "" CACHE FILEPATH "Explicit verified nlohmann/json single header")
get_filename_component(header "${UE_HOST_JSON_HEADER}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
if(NOT EXISTS "${header}" OR IS_DIRECTORY "${header}")
    message(FATAL_ERROR "Provision the exact UE_HOST_JSON_HEADER before configuring the host")
endif()
file(SHA256 "${header}" actual)
if(NOT actual STREQUAL UE_HOST_JSON_SHA256)
    message(FATAL_ERROR "Unapproved host JSON header digest")
endif()
configure_file("${header}" "${CMAKE_CURRENT_BINARY_DIR}/host-json/json.hpp" COPYONLY)
file(SHA256 "${CMAKE_CURRENT_BINARY_DIR}/host-json/json.hpp" copied)
if(NOT copied STREQUAL UE_HOST_JSON_SHA256)
    message(FATAL_ERROR "Copied host JSON header digest mismatch")
endif()

add_library(ue_host_support STATIC
    app/host/Configuration.cpp
    app/host/CompositionPlan.cpp
    app/host/CompositionSelection.cpp
    app/host/CompositionStructure.cpp
    app/host/CompositionExecution.cpp
    app/host/CompositionSession.cpp
    app/host/CompositionNative.cpp
    app/host/ConfigurationFile.cpp
    app/host/Environment.cpp
    app/host/Discovery.cpp
    app/host/Invocation.cpp
    app/host/Commands.cpp
)
target_link_libraries(ue_host_support PUBLIC ue::core)
target_include_directories(ue_host_support SYSTEM PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/host-json"
)
ue_enable_warnings(ue_host_support)
if(WIN32)
    target_link_libraries(ue_host_support PRIVATE bcrypt)
else()
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_link_libraries(ue_host_support PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
endif()

add_executable(ue_host app/host/Main.cpp)
target_link_libraries(ue_host PRIVATE ue_host_support)
set_target_properties(ue_host PROPERTIES OUTPUT_NAME "universal-engine-host")
ue_enable_warnings(ue_host)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/host-release-version.txt"
    CONTENT "${UE_RELEASE_VERSION}\n")

if(BUILD_TESTING)
    add_executable(ue_host_tests tests/HostTests.cpp)
    target_link_libraries(ue_host_tests PRIVATE ue_host_support)
    ue_enable_warnings(ue_host_tests)
    add_test(NAME ue.host COMMAND ue_host_tests "${CMAKE_CURRENT_BINARY_DIR}/host-test-files")
    set_tests_properties(ue.host PROPERTIES TIMEOUT 30)
    add_test(NAME ue.host_cli COMMAND "${CMAKE_COMMAND}"
        "-DUE_HOST_PATH=$<TARGET_FILE:ue_host>"
        "-DUE_EXPECTED_VERSION=${UE_RELEASE_VERSION}"
        "-DUE_FIXTURE_DIR=${CMAKE_CURRENT_BINARY_DIR}/host-cli-files"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/HostCliTests.cmake")
    set_tests_properties(ue.host_cli PROPERTIES TIMEOUT 30)
endif()

if(UE_BUILD_BENCHMARKS)
    add_executable(ue_host_allocation_benchmarks
        benchmarks/HostAllocationBenchmarks.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_host_allocation_benchmarks PRIVATE
        UE_ALLOCATION_FAILURE_INJECTION=1)
    target_link_libraries(ue_host_allocation_benchmarks PRIVATE ue_host_support)
    ue_enable_warnings(ue_host_allocation_benchmarks)
    add_custom_target(ue_run_host_allocation_benchmarks
        COMMAND $<TARGET_FILE:ue_host_allocation_benchmarks>
        DEPENDS ue_host_allocation_benchmarks)
endif()

if(BUILD_TESTING OR UE_BUILD_CAPACITY_DEPLOYMENT)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeAbi.cmake")
    add_library(ue_capacity_native SHARED app/integrations/CapacityNative.c)
    target_include_directories(ue_capacity_native PRIVATE include)
    target_compile_definitions(ue_capacity_native PRIVATE UE_ABI_EXPORT_EXTENSION)
    set_target_properties(ue_capacity_native PROPERTIES C_VISIBILITY_PRESET hidden)
    ue_configure_abi_c(ue_capacity_native "${UE_WARNINGS_AS_ERRORS}")

    add_executable(ue_capacity_external app/integrations/CapacityExternal.cpp)
    target_link_libraries(ue_capacity_external PRIVATE ue::core)
    if(WIN32)
        target_link_libraries(ue_capacity_external PRIVATE advapi32)
    endif()
    ue_enable_warnings(ue_capacity_external)

endif()

# A real deployment is a separate host executable with the same command grammar,
# never part of the default installed inventory. Its immutable pins originate
# in an independently approved administrator manifest, not in this build's outputs.
if(UE_BUILD_CAPACITY_DEPLOYMENT)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "Capacity deployment trust policy currently supports glibc Linux only")
    endif()
    set(UE_CAPACITY_NATIVE_SHA256 "" CACHE STRING "Independently approved native producer digest")
    set(UE_CAPACITY_EXTERNAL_SHA256 "" CACHE STRING "Independently approved external producer digest")
    set(UE_CAPACITY_APPROVAL "" CACHE STRING "Administrator provenance and environment approval ID")
    option(UE_CAPACITY_ALLOW_RECEIPT "Enable the separately approved protected receipt target" OFF)
    foreach(pin IN ITEMS UE_CAPACITY_NATIVE_SHA256 UE_CAPACITY_EXTERNAL_SHA256)
        string(LENGTH "${${pin}}" length)
        if(NOT length EQUAL 64 OR NOT "${${pin}}" MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "Missing or invalid independently approved ${pin}")
        endif()
    endforeach()
    string(LENGTH "${UE_CAPACITY_APPROVAL}" approval_length)
    if(approval_length LESS 1 OR approval_length GREATER 64 OR
       NOT UE_CAPACITY_APPROVAL MATCHES "^[A-Za-z0-9._-]+$")
        message(FATAL_ERROR "An independent administrator approval ID is required")
    endif()
    add_executable(ue_capacity_host app/integrations/CapacityDeployment.cpp)
    target_link_libraries(ue_capacity_host PRIVATE ue_host_support OpenSSL::Crypto)
    target_compile_definitions(ue_capacity_host PRIVATE
        UE_CAPACITY_NATIVE_SHA256="${UE_CAPACITY_NATIVE_SHA256}"
        UE_CAPACITY_EXTERNAL_SHA256="${UE_CAPACITY_EXTERNAL_SHA256}"
        UE_CAPACITY_APPROVAL="${UE_CAPACITY_APPROVAL}"
        UE_CAPACITY_ALLOW_RECEIPT=$<BOOL:${UE_CAPACITY_ALLOW_RECEIPT}>)
    set_target_properties(ue_capacity_host PROPERTIES OUTPUT_NAME "universal-engine-capacity-host")
    ue_enable_warnings(ue_capacity_host)
endif()

if(BUILD_TESTING OR UE_BUILD_BENCHMARKS)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeAbi.cmake")
    if(BUILD_TESTING)
        add_executable(ue_capacity_tests tests/CapacityProducerTests.cpp)
        target_link_libraries(ue_capacity_tests PRIVATE ue_host_support ue_capacity_native)
        target_compile_definitions(ue_capacity_tests PRIVATE UE_ABI_IMPORT_EXTENSION)
        if(WIN32)
            target_link_libraries(ue_capacity_tests PRIVATE advapi32)
        endif()
        ue_enable_warnings(ue_capacity_tests)
        add_dependencies(ue_capacity_tests ue_capacity_external)
        add_test(NAME ue.capacity_producers COMMAND ue_capacity_tests
            "$<TARGET_FILE:ue_capacity_external>")
        set_tests_properties(ue.capacity_producers PROPERTIES TIMEOUT 60)

        add_executable(ue_capacity_mixed_fixture tests/CapacityMixedFixture.cpp)
        target_link_libraries(ue_capacity_mixed_fixture PRIVATE ue_host_support)
        if(WIN32)
            target_link_libraries(ue_capacity_mixed_fixture PRIVATE advapi32)
        endif()
        ue_enable_warnings(ue_capacity_mixed_fixture)
        add_dependencies(ue_capacity_mixed_fixture ue_capacity_native ue_capacity_external)
        set(capacity_policy_control "")
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_executable(ue_capacity_policy_control app/integrations/CapacityDeployment.cpp)
            target_link_libraries(ue_capacity_policy_control PRIVATE ue_host_support OpenSSL::Crypto)
            target_compile_definitions(ue_capacity_policy_control PRIVATE
                UE_CAPACITY_NATIVE_SHA256="" UE_CAPACITY_EXTERNAL_SHA256=""
                UE_CAPACITY_APPROVAL="" UE_CAPACITY_ALLOW_RECEIPT=0)
            ue_enable_warnings(ue_capacity_policy_control)
            add_dependencies(ue_capacity_mixed_fixture ue_capacity_policy_control)
            set(capacity_policy_control
                "-DUE_POLICY_CONTROL=$<TARGET_FILE:ue_capacity_policy_control>")
        endif()
        add_test(NAME ue.capacity_mixed COMMAND "${CMAKE_COMMAND}"
            ${capacity_policy_control}
            "-DUE_FIXTURE=$<TARGET_FILE:ue_capacity_mixed_fixture>"
            "-DUE_NATIVE=$<TARGET_FILE:ue_capacity_native>"
            "-DUE_EXTERNAL=$<TARGET_FILE:ue_capacity_external>"
            "-DUE_FIXTURE_DIR=${CMAKE_CURRENT_BINARY_DIR}/capacity-mixed-files"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/CapacityMixed.cmake")
        set_tests_properties(ue.capacity_mixed PROPERTIES TIMEOUT 120)
    endif()

    foreach(role IN ITEMS base child failure partial)
        add_library(ue_host_${role} SHARED examples/sdk-consumer/NativePublicationProducer.c)
        target_include_directories(ue_host_${role} PRIVATE include)
        target_compile_definitions(ue_host_${role} PRIVATE
            UE_ABI_EXPORT_EXTENSION UE_TEST_LIFETIME UE_TEST_LOADING_TARGET)
        set_target_properties(ue_host_${role} PROPERTIES C_VISIBILITY_PRESET hidden)
        ue_configure_abi_c(ue_host_${role} "${UE_WARNINGS_AS_ERRORS}")
    endforeach()
    target_compile_definitions(ue_host_child PRIVATE UE_REPLACEMENT_INCOMPATIBLE)
    target_compile_definitions(ue_host_partial PRIVATE UE_REPLACEMENT_BAD_ACTIVATE)
    target_compile_definitions(ue_host_failure PRIVATE UE_LIFETIME_BAD_RELEASE)

    function(ue_discovery_probe target mode)
        add_executable(${target} tests/HostDiscoveryTests.cpp)
        target_link_libraries(${target} PRIVATE ue_host_support)
        ue_enable_warnings(${target})
        add_dependencies(${target} ue_host_base ue_host_child ue_host_failure ue_host_partial)
        set(command "${CMAKE_COMMAND}"
            "-DUE_EXE=$<TARGET_FILE:${target}>"
            "-DUE_BASE=$<TARGET_FILE:ue_host_base>"
            "-DUE_CHILD=$<TARGET_FILE:ue_host_child>"
            "-DUE_FAILURE=$<TARGET_FILE:ue_host_failure>"
            "-DUE_PARTIAL=$<TARGET_FILE:ue_host_partial>"
            "-DUE_MODE=${mode}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/HostDiscovery.cmake")
        if(mode STREQUAL "tests")
            add_test(NAME ue.host_discovery COMMAND ${command})
            set_tests_properties(ue.host_discovery PROPERTIES TIMEOUT 60)
        else()
            add_custom_target(${target}-run COMMAND ${command}
                DEPENDS ${target} VERBATIM USES_TERMINAL)
        endif()
    endfunction()
    if(BUILD_TESTING)
        ue_discovery_probe(ue_host_discovery_tests tests)
    endif()
    if(UE_BUILD_BENCHMARKS)
        ue_discovery_probe(ue_host_discovery_allocation_benchmarks allocation)
        target_sources(ue_host_discovery_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
        target_compile_definitions(ue_host_discovery_allocation_benchmarks PRIVATE
            UE_DISCOVERY_ALLOCATIONS UE_ALLOCATION_FAILURE_INJECTION)
        ue_discovery_probe(ue_host_discovery_benchmarks timing)
        target_compile_definitions(ue_host_discovery_benchmarks PRIVATE UE_DISCOVERY_TIMING)
    endif()
endif()
