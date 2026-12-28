set(ue_source_revision "unknown")
set(ue_source_state "unknown")

find_package(Git QUIET)

if(Git_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse --verify HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE revision_result
        OUTPUT_VARIABLE revision
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )

    if("${revision_result}" STREQUAL "0")
        set(ue_source_revision "${revision}")

        execute_process(
            COMMAND "${GIT_EXECUTABLE}"
                status --porcelain --untracked-files=normal
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            RESULT_VARIABLE status_result
            OUTPUT_VARIABLE source_status
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )

        if("${status_result}" STREQUAL "0")
            if(source_status STREQUAL "")
                set(ue_source_state "clean")
            else()
                set(ue_source_state "dirty")
            endif()
        endif()
    endif()
endif()

set(ue_target_architecture "${CMAKE_SYSTEM_PROCESSOR}")

if(MSVC AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID)
    set(ue_target_architecture
        "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}"
    )
endif()

string(TOLOWER "${ue_target_architecture}" ue_architecture)

if(
    ue_architecture MATCHES "^(amd64|x86_64|x64)$" AND
    CMAKE_SIZEOF_VOID_P EQUAL 8
)
    set(ue_architecture "x64")
endif()

string(CONCAT ue_build_info
    "product=Universal Engine\n"
    "version=${UE_RELEASE_VERSION}\n"
    "source_revision=${ue_source_revision}\n"
    "source_state=${ue_source_state}\n"
    "source_metadata_scope=configure-time snapshot\n"
    "system=${CMAKE_SYSTEM_NAME}\n"
    "system_version=${CMAKE_SYSTEM_VERSION}\n"
    "architecture=${ue_architecture}\n"
    "configuration=$<CONFIG>\n"
    "compiler=${CMAKE_CXX_COMPILER_ID}\n"
    "compiler_version=${CMAKE_CXX_COMPILER_VERSION}\n"
    "cmake_version=${CMAKE_VERSION}\n"
    "cpp_standard=23\n"
    "library_type=static\n"
)

file(GENERATE
    OUTPUT
        "${CMAKE_CURRENT_BINARY_DIR}/ue-build-info/$<CONFIG>/build-info.txt"
    CONTENT "${ue_build_info}"
    NEWLINE_STYLE LF
)

install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/ue-build-info/$<CONFIG>/build-info.txt"
    DESTINATION "${ue_data_install_dir}"
    COMPONENT Common
)
install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/distribution-compatibility.md"
    DESTINATION "${ue_data_install_dir}/docs"
    COMPONENT Common
)

set(ue_archive_format "")
set(ue_platform "")
set(ue_toolchain "")

if(
    NOT CMAKE_CROSSCOMPILING AND
    ue_architecture STREQUAL "x64"
)
    if(
        CMAKE_SYSTEM_NAME STREQUAL "Windows" AND
        CMAKE_CXX_COMPILER_ID STREQUAL "MSVC"
    )
        set(ue_platform "windows")
        set(ue_toolchain "msvc")
        set(ue_archive_format "zip")

    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(ue_platform "linux")

        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            set(ue_toolchain "gcc")
            set(ue_archive_format "tar.gz")
        elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
            set(ue_toolchain "clang")
            set(ue_archive_format "tar.gz")
        endif()
    endif()
endif()

if(NOT ue_archive_format STREQUAL "")
    set(ue_package_dependencies ue_core)
    set(ue_package_app_name "")
    set(ue_package_host_name "")
    if(UE_BUILD_CAPACITY_PACKAGE)
        if(NOT ue_source_state STREQUAL "clean" OR NOT ue_source_revision STREQUAL UE_CAPACITY_REVISION
           OR NOT ue_architecture STREQUAL "x64")
            message(FATAL_ERROR "Unverified capacity package source or architecture")
        endif()
        # Noninstalled same-run observer. Keep the Release comparison separate
        # from allocation instrumentation and the shipped host.
        add_executable(ue_installed_probe benchmarks/ProcessBenchmarks.cpp)
        ue_enable_warnings(ue_installed_probe)
        set_target_properties(ue_installed_probe PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
        if(WIN32)
            target_compile_definitions(ue_installed_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
            target_link_libraries(ue_installed_probe PRIVATE Psapi)
        endif()
        list(APPEND ue_package_dependencies ue_capacity_host ue_capacity_native
            ue_capacity_external ue_installed_probe)
    endif()

    if(UE_BUILD_APP)
        list(APPEND ue_package_dependencies ue_app)
        if(UE_BUILD_HOST)
            list(APPEND ue_package_dependencies ue_host)
            set(ue_package_host_name "$<TARGET_FILE_NAME:ue_host>")
        endif()
        set(ue_package_app_name "$<TARGET_FILE_NAME:ue_app>")
    endif()

    set(ue_package_targets ue_package)
    if(UE_BUILD_APP AND "$ENV{GITHUB_ACTIONS}" STREQUAL "true"
       AND "$ENV{RUNNER_ENVIRONMENT}" STREQUAL "github-hosted")
        list(APPEND ue_package_targets ue_ci_stage_package)
    endif()

    foreach(ue_package_target IN LISTS ue_package_targets)
        set(ue_ci_stage_only OFF)
        if(ue_package_target STREQUAL "ue_ci_stage_package")
            set(ue_ci_stage_only ON)
        endif()
        add_custom_target(
        ${ue_package_target}
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DUE_BUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            "-DUE_CONFIG=$<CONFIG>"
            "-DUE_COMPILER=${CMAKE_CXX_COMPILER}"
            "-DUE_EXPECTED_VERSION=${UE_RELEASE_VERSION}"
            "-DUE_PLATFORM=${ue_platform}"
            "-DUE_ARCHITECTURE=${ue_architecture}"
            "-DUE_TOOLCHAIN=${ue_toolchain}"
            "-DUE_ARCHIVE_FORMAT=${ue_archive_format}"
            "-DUE_BIN_DIR=${CMAKE_INSTALL_BINDIR}"
            "-DUE_LIB_DIR=${CMAKE_INSTALL_LIBDIR}"
            "-DUE_INCLUDE_DIR=${CMAKE_INSTALL_INCLUDEDIR}"
            "-DUE_PACKAGE_INSTALL_DIR=${ue_package_install_dir}"
            "-DUE_DATA_INSTALL_DIR=${ue_data_install_dir}"
            "-DUE_LIBRARY_NAME=$<TARGET_FILE_NAME:ue_core>"
            "-DUE_APP_NAME=${ue_package_app_name}"
            "-DUE_HOST_NAME=${ue_package_host_name}"
            "-DUE_CAPACITY_PACKAGE=${UE_BUILD_CAPACITY_PACKAGE}"
            "-DUE_NATIVE_NAME=${CMAKE_SHARED_LIBRARY_PREFIX}ue_capacity_native${CMAKE_SHARED_LIBRARY_SUFFIX}"
            "-DUE_NATIVE_PIN=${UE_CAPACITY_NATIVE_SHA256}"
            "-DUE_EXTERNAL_PIN=${UE_CAPACITY_EXTERNAL_SHA256}"
            "-DUE_EXECUTABLE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}"
            "-DUE_CI_STAGE_ONLY=${ue_ci_stage_only}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Package.cmake"
        DEPENDS ${ue_package_dependencies}
        VERBATIM
        USES_TERMINAL
        )
    endforeach()
endif()
