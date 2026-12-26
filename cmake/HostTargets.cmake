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
    app/host/ConfigurationFile.cpp
    app/host/Environment.cpp
)
target_link_libraries(ue_host_support PUBLIC ue::core)
target_include_directories(ue_host_support SYSTEM PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/host-json"
)
ue_enable_warnings(ue_host_support)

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
