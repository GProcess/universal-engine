option(UE_BUILD_CAPACITY_DEPLOYMENT "Build the explicitly approved capacity host profile" OFF)
option(UE_BUILD_CAPACITY_PACKAGE "Bind a verified producer pair for Complete" OFF)
if(UE_BUILD_CAPACITY_PACKAGE AND (UE_BUILD_CAPACITY_DEPLOYMENT OR NOT UE_BUILD_APP
   OR NOT BUILD_TESTING OR NOT CMAKE_BUILD_TYPE STREQUAL "Release"))
    message(FATAL_ERROR "Complete requires a separate tested Release application build")
endif()
if((UE_BUILD_CAPACITY_DEPLOYMENT OR UE_BUILD_CAPACITY_PACKAGE) AND NOT UE_BUILD_HOST)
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
    app/host/BoundedSelection.cpp
    app/host/BoundedRun.cpp
    app/host/CompositionPlan.cpp
    app/host/CompositionSelection.cpp
    app/host/CompositionStructure.cpp
    app/host/CompositionExecution.cpp
    app/host/CompositionSession.cpp
    app/host/CompositionNative.cpp
    app/host/ConfigurationFile.cpp
    app/host/Environment.cpp
    app/host/Foreground.cpp
    app/host/Service.cpp
    app/host/Checkpoint.cpp
    app/host/LocalControl.cpp
    app/host/Discovery.cpp
    app/host/Invocation.cpp
    app/host/Commands.cpp
)
find_package(Threads REQUIRED)
target_link_libraries(ue_host_support PUBLIC ue::core PRIVATE Threads::Threads)
target_include_directories(ue_host_support SYSTEM PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/host-json"
)
ue_enable_warnings(ue_host_support)
if(WIN32)
    target_link_libraries(ue_host_support PRIVATE bcrypt advapi32)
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

    add_executable(ue_host_checkpoint_tests tests/HostCheckpointTests.cpp)
    target_link_libraries(ue_host_checkpoint_tests PRIVATE ue_host_support)
    ue_enable_warnings(ue_host_checkpoint_tests)
    add_dependencies(ue_host_checkpoint_tests ue_host)
    add_test(NAME ue.host_checkpoint COMMAND "${CMAKE_COMMAND}"
        "-DUE_HOST_PATH=$<TARGET_FILE:ue_host>"
        "-DUE_CHECKPOINT_TEST=$<TARGET_FILE:ue_host_checkpoint_tests>"
        "-DUE_FIXTURE_DIR=${CMAKE_CURRENT_BINARY_DIR}/checkpoint-files"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/HostCheckpointTests.cmake")
    set_tests_properties(ue.host_checkpoint PROPERTIES TIMEOUT 90)

    add_executable(ue_host_control_tests tests/HostControlTests.cpp)
    target_link_libraries(ue_host_control_tests PRIVATE ue_host_support)
    ue_enable_warnings(ue_host_control_tests)
    add_dependencies(ue_host_control_tests ue_host)
    add_test(NAME ue.host_control COMMAND ue_host_control_tests "$<TARGET_FILE:ue_host>")
    set_tests_properties(ue.host_control PROPERTIES TIMEOUT 90)

    # Independent host trial. No optional Rust or Wasm runtime is required
    # to build or run the ordinary native-only controls.
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeAbi.cmake")
    add_library(ue_bounded_host_producer STATIC tests/interop/NativeProducer.c)
    target_include_directories(ue_bounded_host_producer PRIVATE include src)
    target_compile_definitions(ue_bounded_host_producer PRIVATE UE_BOUNDED_HOST_FIXTURE)
    ue_configure_abi_c(ue_bounded_host_producer "${UE_WARNINGS_AS_ERRORS}")
    add_executable(ue_bounded_host_tests tests/interop/BoundedHostTests.cpp)
    add_executable(ue_bounded_host_tracking EXCLUDE_FROM_ALL tests/interop/BoundedHostTests.cpp
        benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_bounded_host_tracking PRIVATE UE_ALLOCATION_FAILURE_INJECTION=1)
    target_include_directories(ue_bounded_host_tracking PRIVATE benchmarks)
    foreach(target IN ITEMS ue_bounded_host_tests ue_bounded_host_tracking)
        target_link_libraries(${target} PRIVATE ue_host_support ue_bounded_host_producer)
        if(WIN32)
            target_link_libraries(${target} PRIVATE bcrypt advapi32)
        else()
            target_link_libraries(${target} PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
        endif()
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    endforeach()
    add_test(NAME ue.bounded_host COMMAND ue_bounded_host_tests)
    set_tests_properties(ue.bounded_host PROPERTIES TIMEOUT 60)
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

if(BUILD_TESTING OR UE_BUILD_BENCHMARKS OR UE_BUILD_CAPACITY_DEPLOYMENT)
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

# Source approvals and prebuilt package identities are separate trust inputs.
if(UE_BUILD_CAPACITY_DEPLOYMENT OR UE_BUILD_CAPACITY_PACKAGE)
    set(UE_CAPACITY_NATIVE_SHA256 "" CACHE STRING "Independently approved native producer digest")
    set(UE_CAPACITY_EXTERNAL_SHA256 "" CACHE STRING "Independently approved external producer digest")
    foreach(pin IN ITEMS UE_CAPACITY_NATIVE_SHA256 UE_CAPACITY_EXTERNAL_SHA256)
        string(LENGTH "${${pin}}" length)
        if(NOT length EQUAL 64 OR NOT "${${pin}}" MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "Missing or invalid independently approved ${pin}")
        endif()
    endforeach()
    add_executable(ue_capacity_host app/integrations/CapacityDeployment.cpp)
    target_link_libraries(ue_capacity_host PRIVATE ue_host_support)
    target_compile_definitions(ue_capacity_host PRIVATE
        UE_CAPACITY_NATIVE_SHA256="${UE_CAPACITY_NATIVE_SHA256}"
        UE_CAPACITY_EXTERNAL_SHA256="${UE_CAPACITY_EXTERNAL_SHA256}")
    if(UE_BUILD_CAPACITY_PACKAGE)
        string(LENGTH "${UE_CAPACITY_REVISION}" length)
        if(NOT length EQUAL 40 OR NOT UE_CAPACITY_REVISION MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "Missing verified producer source revision")
        endif()
        target_compile_definitions(ue_capacity_host PRIVATE
            UE_CAPACITY_PREBUILT UE_CAPACITY_REVISION="${UE_CAPACITY_REVISION}")
        if(WIN32)
            target_link_libraries(ue_capacity_host PRIVATE advapi32 shell32 ole32 uuid bcrypt)
        endif()
    else()
        if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
            message(FATAL_ERROR "Source approval currently supports glibc Linux only")
        endif()
        set(UE_CAPACITY_APPROVAL "" CACHE STRING "Administrator provenance and environment approval ID")
        option(UE_CAPACITY_ALLOW_RECEIPT "Enable the separately approved protected receipt target" OFF)
        string(LENGTH "${UE_CAPACITY_APPROVAL}" approval_length)
        if(approval_length LESS 1 OR approval_length GREATER 64 OR
           NOT UE_CAPACITY_APPROVAL MATCHES "^[A-Za-z0-9._-]+$")
            message(FATAL_ERROR "An independent administrator approval ID is required")
        endif()
        target_compile_definitions(ue_capacity_host PRIVATE
            UE_CAPACITY_APPROVAL="${UE_CAPACITY_APPROVAL}"
            UE_CAPACITY_ALLOW_RECEIPT=$<BOOL:${UE_CAPACITY_ALLOW_RECEIPT}>)
    endif()
    if(NOT WIN32)
        target_link_libraries(ue_capacity_host PRIVATE OpenSSL::Crypto)
    endif()
    set_target_properties(ue_capacity_host PROPERTIES OUTPUT_NAME "universal-engine-capacity-host")
    ue_enable_warnings(ue_capacity_host)
endif()

if(BUILD_TESTING OR UE_BUILD_BENCHMARKS)
    include("${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer/NativeAbi.cmake")
    if(BUILD_TESTING)
        add_executable(ue_capacity_fault_external app/integrations/CapacityExternal.cpp)
        target_compile_definitions(ue_capacity_fault_external PRIVATE UE_CAPACITY_TEST_FAULTS)
        target_link_libraries(ue_capacity_fault_external PRIVATE ue::core)
        if(WIN32)
            target_link_libraries(ue_capacity_fault_external PRIVATE advapi32)
        endif()
        ue_enable_warnings(ue_capacity_fault_external)

        add_executable(ue_capacity_tests tests/CapacityProducerTests.cpp)
        target_link_libraries(ue_capacity_tests PRIVATE ue_host_support ue_capacity_native)
        target_compile_definitions(ue_capacity_tests PRIVATE UE_ABI_IMPORT_EXTENSION)
        if(WIN32)
            target_link_libraries(ue_capacity_tests PRIVATE advapi32)
        endif()
        ue_enable_warnings(ue_capacity_tests)
        add_dependencies(ue_capacity_tests ue_capacity_external ue_capacity_fault_external)
        add_test(NAME ue.capacity_producers COMMAND ue_capacity_tests
            "$<TARGET_FILE:ue_capacity_external>" "$<TARGET_FILE:ue_capacity_fault_external>")
        set_tests_properties(ue.capacity_producers PROPERTIES TIMEOUT 60)

        add_executable(ue_capacity_mixed_fixture tests/CapacityMixedFixture.cpp)
        target_link_libraries(ue_capacity_mixed_fixture PRIVATE ue_host_support)
        if(WIN32)
            target_link_libraries(ue_capacity_mixed_fixture PRIVATE advapi32)
        endif()
        ue_enable_warnings(ue_capacity_mixed_fixture)
        add_dependencies(ue_capacity_mixed_fixture ue_capacity_native ue_capacity_external
            ue_capacity_fault_external)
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
        set(capacity_policy_positive "")
        # One ordinary GCC Debug hosted job proves the real policy using isolated
        # test administrator inputs. Never provision a maintainer machine.
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU"
           AND CMAKE_BUILD_TYPE STREQUAL "Debug"
           AND "$ENV{GITHUB_ACTIONS}" STREQUAL "true"
           AND "$ENV{RUNNER_ENVIRONMENT}" STREQUAL "github-hosted"
           AND "$ENV{UE_QUALIFY_REMOTE}" STREQUAL "ON")
            set(pin_dir "${CMAKE_CURRENT_BINARY_DIR}/capacity-test-pins")
            set(pin_header "${pin_dir}/CapacityTestPins.hpp")
            add_custom_command(OUTPUT "${pin_header}"
                COMMAND "${CMAKE_COMMAND}" "-DNATIVE=$<TARGET_FILE:ue_capacity_native>"
                    "-DEXTERNAL=$<TARGET_FILE:ue_capacity_external>" "-DOUTPUT=${pin_header}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/CapacityTestPins.cmake"
                DEPENDS ue_capacity_native ue_capacity_external
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/CapacityTestPins.cmake"
                VERBATIM)
            add_executable(ue_capacity_policy_positive
                app/integrations/CapacityDeployment.cpp "${pin_header}")
            target_include_directories(ue_capacity_policy_positive PRIVATE "${pin_dir}")
            target_compile_definitions(ue_capacity_policy_positive PRIVATE UE_CAPACITY_TEST_PINS)
            target_link_libraries(ue_capacity_policy_positive PRIVATE ue_host_support OpenSSL::Crypto)
            ue_enable_warnings(ue_capacity_policy_positive)
            add_dependencies(ue_capacity_mixed_fixture ue_capacity_policy_positive)
            set(capacity_policy_positive "-DUE_POLICY_POSITIVE=$<TARGET_FILE:ue_capacity_policy_positive>")
        endif()
        add_test(NAME ue.capacity_mixed COMMAND "${CMAKE_COMMAND}"
            ${capacity_policy_control} ${capacity_policy_positive}
            "-DUE_FIXTURE=$<TARGET_FILE:ue_capacity_mixed_fixture>"
            "-DUE_NATIVE=$<TARGET_FILE:ue_capacity_native>"
            "-DUE_EXTERNAL=$<TARGET_FILE:ue_capacity_external>"
            "-DUE_FAULT_EXTERNAL=$<TARGET_FILE:ue_capacity_fault_external>"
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
        foreach(target IN ITEMS ue_capacity_allocation_benchmarks ue_capacity_benchmarks)
            add_executable(${target} benchmarks/CapacityBenchmarks.cpp)
            target_link_libraries(${target} PRIVATE ue_host_support)
            if(WIN32)
                target_link_libraries(${target} PRIVATE advapi32)
            endif()
            ue_enable_warnings(${target})
            add_dependencies(${target} ue_capacity_external)
            add_custom_target(${target}-run
                COMMAND "$<TARGET_FILE:${target}>" "$<TARGET_FILE:ue_capacity_external>"
                DEPENDS ${target} VERBATIM USES_TERMINAL)
        endforeach()
        target_sources(ue_capacity_allocation_benchmarks PRIVATE benchmarks/AllocationTracking.cpp)
        target_compile_definitions(ue_capacity_allocation_benchmarks PRIVATE
            UE_CAPACITY_ALLOCATIONS UE_ALLOCATION_FAILURE_INJECTION)
    endif()
endif()

# Native validation needs no Rust tools. Only the explicit trial stages applications.
if(BUILD_TESTING)
    add_library(ue_application_validator STATIC EXCLUDE_FROM_ALL examples/interop/Validate.cpp)
    target_link_libraries(ue_application_validator PRIVATE ue::core)
    add_executable(ue_application_validator_tests tests/interop/ApplicationValidatorTests.cpp)
    target_link_libraries(ue_application_validator_tests PRIVATE ue_application_validator ue::core)
    ue_enable_warnings(ue_application_validator_tests)
    add_test(NAME ue.application_validator COMMAND ue_application_validator_tests)
    add_library(ue_application_profile STATIC EXCLUDE_FROM_ALL examples/interop/Deployment.cpp)
    target_compile_definitions(ue_application_profile PRIVATE
        UE_APPLICATION_STAGE="${CMAKE_CURRENT_BINARY_DIR}/applications"
        UE_APPLICATION_SUFFIX="${CMAKE_EXECUTABLE_SUFFIX}")
    target_link_libraries(ue_application_profile PUBLIC ue_host_support ue_application_validator)
    add_executable(ue_applications EXCLUDE_FROM_ALL examples/interop/Main.cpp)
    target_link_libraries(ue_applications PRIVATE ue_application_profile)
    # The explicit packager replaces the empty (fail-closed) build-tree header.
    set(pin_dir "${CMAKE_CURRENT_BINARY_DIR}/application-config")
    if(NOT EXISTS "${pin_dir}/ApplicationPins.hpp")
        file(WRITE "${pin_dir}/ApplicationPins.hpp" "#define UE_APPLICATION_DIGESTS \"\"\n")
    endif()
    add_executable(ue_installed_applications EXCLUDE_FROM_ALL
        examples/interop/Main.cpp examples/interop/Deployment.cpp)
    target_link_libraries(ue_installed_applications PRIVATE ue_host_support ue_application_validator)
    target_include_directories(ue_installed_applications PRIVATE "${pin_dir}")
    target_compile_definitions(ue_installed_applications PRIVATE
        UE_INSTALLED_APPLICATIONS UE_APPLICATION_SUFFIX="${CMAKE_EXECUTABLE_SUFFIX}")
    add_executable(ue_application_review EXCLUDE_FROM_ALL tests/interop/ApplicationReview.cpp)
    target_link_libraries(ue_application_review PRIVATE ue_application_profile)
    if(WIN32)
        target_link_libraries(ue_application_review PRIVATE Psapi)
    endif()
    add_executable(ue_application_timing EXCLUDE_FROM_ALL benchmarks/ApplicationBenchmarks.cpp)
    add_executable(ue_application_tracking EXCLUDE_FROM_ALL benchmarks/ApplicationBenchmarks.cpp
        benchmarks/AllocationTracking.cpp)
    target_compile_definitions(ue_application_tracking PRIVATE UE_ALLOCATION_FAILURE_INJECTION=1)
    target_link_libraries(ue_application_timing PRIVATE ue_application_profile)
    target_link_libraries(ue_application_tracking PRIVATE ue_application_profile)
    foreach(target IN ITEMS ue_application_validator ue_application_profile ue_applications
            ue_installed_applications ue_application_review ue_application_timing ue_application_tracking)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    endforeach()
endif()
