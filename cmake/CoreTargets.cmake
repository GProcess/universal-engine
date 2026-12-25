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
    "UE_VERSION_STRING=\"${UE_RELEASE_VERSION}\""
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
