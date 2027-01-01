option(UE_BUILD_TOOLKIT "Build optional Universal Toolkit" OFF)
option(UE_BUILD_DEVELOPMENT "Build optional Universal Development contracts" OFF)

if(NOT UE_BUILD_TOOLKIT AND NOT UE_BUILD_DEVELOPMENT)
    return()
endif()
if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The initial optional products support Windows and Linux only")
endif()

function(ue_add_optional_product target alias package component directory)
    set_target_properties(${target} PROPERTIES EXPORT_NAME ${alias})
    add_library(ue::${alias} ALIAS ${target})
    target_compile_features(${target} PUBLIC cxx_std_23)
    target_link_libraries(${target} PUBLIC ue::core)
    target_include_directories(${target} PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/${directory}/include>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/products/common")
    ue_enable_warnings(${target})

    set(package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/${package}")
    set(product_package "${package}")
    set(product_crypto FALSE)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(product_crypto TRUE)
    endif()
    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/OptionalProductConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/${package}Config.cmake"
        INSTALL_DESTINATION "${package_dir}")
    # Reuse the numeric, architecture and full release guard of the core.
    file(READ "${CMAKE_CURRENT_BINARY_DIR}/UniversalEngineConfigVersion.cmake" version_guard)
    string(REPLACE "UniversalEngine_REQUIRED_RELEASE_VERSION" "${package}_REQUIRED_RELEASE_VERSION"
        version_guard "${version_guard}")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${package}ConfigVersion.cmake" "${version_guard}")
    install(TARGETS ${target} EXPORT ${package}Targets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT ${component})
    install(EXPORT ${package}Targets FILE ${package}Targets.cmake NAMESPACE ue::
        DESTINATION "${package_dir}" COMPONENT ${component})
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${package}Config.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/${package}ConfigVersion.cmake"
        DESTINATION "${package_dir}" COMPONENT ${component})
    foreach(header IN LISTS ARGN)
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/include/ue/${alias}/${header}"
            DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/ue/${alias}" COMPONENT ${component})
    endforeach()
endfunction()

if(UE_BUILD_TOOLKIT)
    add_library(ue_toolkit STATIC
        products/toolkit/src/Utilities.cpp
        products/toolkit/src/Integrity.cpp)
    if(WIN32)
        target_link_libraries(ue_toolkit PRIVATE bcrypt)
    else()
        find_package(OpenSSL 3.5.10 EXACT REQUIRED COMPONENTS Crypto)
        target_link_libraries(ue_toolkit PRIVATE OpenSSL::Crypto)
    endif()
    ue_add_optional_product(ue_toolkit toolkit UniversalToolkit ToolkitSDK products/toolkit
        Text.hpp Path.hpp File.hpp Diagnostic.hpp Integrity.hpp)
endif()

if(UE_BUILD_DEVELOPMENT)
    include("${CMAKE_CURRENT_LIST_DIR}/HostJson.cmake")
    set(UE_DEVELOPMENT_JSON_HEADER "" CACHE FILEPATH "Exact verified nlohmann/json header")
    if(NOT EXISTS "${UE_DEVELOPMENT_JSON_HEADER}" OR IS_DIRECTORY "${UE_DEVELOPMENT_JSON_HEADER}")
        message(FATAL_ERROR "Provision the exact UE_DEVELOPMENT_JSON_HEADER explicitly")
    endif()
    file(SHA256 "${UE_DEVELOPMENT_JSON_HEADER}" json_digest)
    if(NOT json_digest STREQUAL UE_HOST_JSON_SHA256)
        message(FATAL_ERROR "Unapproved Development JSON header")
    endif()
    configure_file("${UE_DEVELOPMENT_JSON_HEADER}"
        "${CMAKE_CURRENT_BINARY_DIR}/development-json/json.hpp" COPYONLY)
    file(SHA256 "${CMAKE_CURRENT_BINARY_DIR}/development-json/json.hpp" copied_digest)
    if(NOT copied_digest STREQUAL UE_HOST_JSON_SHA256)
        message(FATAL_ERROR "Copied Development JSON header digest mismatch")
    endif()
    add_library(ue_development STATIC
        products/development/src/Project.cpp
        products/development/src/Workspace.cpp
        products/development/src/ToolNativeAdmission.cpp)
    if(WIN32)
        target_link_libraries(ue_development PRIVATE bcrypt)
    else()
        find_package(OpenSSL 3.5.10 EXACT REQUIRED COMPONENTS Crypto)
        target_link_libraries(ue_development PRIVATE OpenSSL::Crypto)
    endif()
    target_include_directories(ue_development SYSTEM PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/development-json")
    ue_add_optional_product(ue_development development UniversalDevelopment DevelopmentSDK
        products/development Project.hpp Workspace.hpp)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/licenses/nlohmann-json-3.12.0.txt"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/UniversalDevelopment/licenses"
        COMPONENT DevelopmentSDK)
endif()

if(BUILD_TESTING)
    if(UE_BUILD_TOOLKIT)
        add_executable(ue_toolkit_tests products/tests/ToolkitTests.cpp)
        target_link_libraries(ue_toolkit_tests PRIVATE ue::toolkit)
        ue_enable_warnings(ue_toolkit_tests)
        add_test(NAME ue.toolkit.foundation COMMAND ue_toolkit_tests)
        set_tests_properties(ue.toolkit.foundation PROPERTIES TIMEOUT 30)
        add_executable(ue_toolkit_failure_tests
            products/tests/IntegrityFailureTests.cpp products/toolkit/src/Integrity.cpp)
        target_include_directories(ue_toolkit_failure_tests PRIVATE
            products/tests products/toolkit/include products/common)
        target_compile_definitions(ue_toolkit_failure_tests PRIVATE UE_TOOLKIT_PROVIDER_FAILURE_TEST=1)
        target_link_libraries(ue_toolkit_failure_tests PRIVATE ue::core)
        if(WIN32)
            target_link_libraries(ue_toolkit_failure_tests PRIVATE bcrypt)
        else()
            target_link_libraries(ue_toolkit_failure_tests PRIVATE OpenSSL::Crypto)
        endif()
        ue_enable_warnings(ue_toolkit_failure_tests)
        add_test(NAME ue.toolkit.provider_failure COMMAND ue_toolkit_failure_tests)
        set_tests_properties(ue.toolkit.provider_failure PROPERTIES TIMEOUT 30)

        foreach(mode IN ITEMS timing allocation)
            set(target ue_toolkit_measure_${mode})
            add_executable(${target} products/tests/IntegrityMeasurements.cpp)
            target_link_libraries(${target} PRIVATE ue::toolkit)
            if(WIN32)
                target_link_libraries(${target} PRIVATE bcrypt)
            else()
                target_link_libraries(${target} PRIVATE OpenSSL::Crypto)
            endif()
            if(mode STREQUAL "allocation")
                target_sources(${target} PRIVATE benchmarks/AllocationTracking.cpp)
                target_include_directories(${target} PRIVATE benchmarks)
                target_compile_definitions(${target} PRIVATE UE_PRODUCT_ALLOCATION_BENCHMARK=1)
            endif()
            set_target_properties(${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
            ue_enable_warnings(${target})
        endforeach()

    endif()
    if(UE_BUILD_DEVELOPMENT)
        add_executable(ue_development_tests products/tests/ProjectTests.cpp)
        target_link_libraries(ue_development_tests PRIVATE ue::development)
        ue_enable_warnings(ue_development_tests)
        add_test(NAME ue.development.project COMMAND ue_development_tests)
        set_tests_properties(ue.development.project PROPERTIES TIMEOUT 30)
        add_executable(ue_workspace_tests products/tests/WorkspaceTests.cpp)
        target_link_libraries(ue_workspace_tests PRIVATE ue::development)
        ue_enable_warnings(ue_workspace_tests)
        add_test(NAME ue.development.workspace COMMAND ue_workspace_tests)
        set_tests_properties(ue.development.workspace PROPERTIES TIMEOUT 30)
        foreach(mode IN ITEMS timing allocation)
            set(target ue_project_measure_${mode})
            add_executable(${target} products/tests/ProjectMeasurements.cpp)
            target_link_libraries(${target} PRIVATE ue::development)
            target_include_directories(${target} SYSTEM PRIVATE
                "${CMAKE_CURRENT_BINARY_DIR}/development-json")
            if(mode STREQUAL "allocation")
                target_sources(${target} PRIVATE benchmarks/AllocationTracking.cpp)
                target_include_directories(${target} PRIVATE benchmarks)
                target_compile_definitions(${target} PRIVATE UE_PRODUCT_ALLOCATION_BENCHMARK=1)
            endif()
            set_target_properties(${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
            ue_enable_warnings(${target})
        endforeach()

    endif()
    if(UE_BUILD_TOOLKIT AND UE_BUILD_DEVELOPMENT)
        add_executable(ue_product_allocation_tests
            products/tests/ProductAllocations.cpp benchmarks/AllocationTracking.cpp)
        target_include_directories(ue_product_allocation_tests PRIVATE benchmarks)
        target_compile_definitions(ue_product_allocation_tests PRIVATE UE_ALLOCATION_FAILURE_INJECTION=1)
        target_link_libraries(ue_product_allocation_tests PRIVATE ue::toolkit ue::development)
        ue_enable_warnings(ue_product_allocation_tests)
    endif()
endif()
