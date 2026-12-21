# Optional host activation qualification; independent C producers.
function(ue_add_native_activation_example target source_dir include_dirs strict)
    add_executable(${target} "${source_dir}/NativeActivationConsumer.cpp")
    target_include_directories(${target} PRIVATE "${include_dirs}")
    target_compile_features(${target} PRIVATE cxx_std_23)
    find_package(Threads REQUIRED)
    target_link_libraries(${target} PRIVATE Threads::Threads)
    set_target_properties(${target} PROPERTIES
        COMPILE_WARNING_AS_ERROR "${strict}"
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    if(WIN32)
        target_link_libraries(${target} PRIVATE bcrypt)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(OpenSSL REQUIRED COMPONENTS Crypto)
        target_link_libraries(${target} PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
    else()
        message(FATAL_ERROR "Native activation example requires Windows or Linux")
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    foreach(kind IN ITEMS good load_only bad_interface partial dirty bad_version null_instance bad_status changed_failure no_state)
        add_library(${target}-${kind} SHARED "${source_dir}/NativeActivationProducer.c")
        target_include_directories(${target}-${kind} PRIVATE "${include_dirs}")
        target_compile_definitions(${target}-${kind} PRIVATE UE_ABI_EXPORT_EXTENSION)
        set_target_properties(${target}-${kind} PROPERTIES C_VISIBILITY_PRESET hidden)
        ue_configure_abi_c(${target}-${kind} "${strict}")
        if(NOT kind STREQUAL "good")
            string(TOUPPER "${kind}" definition)
            target_compile_definitions(${target}-${kind} PRIVATE "UE_ACTIVATION_${definition}")
        endif()
        add_dependencies(${target} ${target}-${kind})
    endforeach()
    add_custom_target(${target}-run
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_ACTIVATION_EXE=$<TARGET_FILE:${target}>"
            "-DUE_ACTIVATION_GOOD=$<TARGET_FILE:${target}-good>"
            "-DUE_ACTIVATION_LOAD_ONLY=$<TARGET_FILE:${target}-load_only>"
            "-DUE_ACTIVATION_BAD_INTERFACE=$<TARGET_FILE:${target}-bad_interface>"
            "-DUE_ACTIVATION_PARTIAL=$<TARGET_FILE:${target}-partial>"
            "-DUE_ACTIVATION_DIRTY=$<TARGET_FILE:${target}-dirty>"
            "-DUE_ACTIVATION_BAD_VERSION=$<TARGET_FILE:${target}-bad_version>"
            "-DUE_ACTIVATION_NULL_INSTANCE=$<TARGET_FILE:${target}-null_instance>"
            "-DUE_ACTIVATION_BAD_STATUS=$<TARGET_FILE:${target}-bad_status>"
            "-DUE_ACTIVATION_CHANGED_FAILURE=$<TARGET_FILE:${target}-changed_failure>"
            "-DUE_ACTIVATION_NO_STATE=$<TARGET_FILE:${target}-no_state>"
            "-DUE_ACTIVATION_MARKER=$<TARGET_FILE_DIR:${target}>/${target}.marker"
            -P "${source_dir}/NativeActivationRun.cmake"
        DEPENDS ${target}
        VERBATIM USES_TERMINAL)
endfunction()
