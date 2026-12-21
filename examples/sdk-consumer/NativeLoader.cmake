# Optional host loader qualification. Core does not link these dependencies.
function(ue_add_native_loader_example target source_dir include_dirs strict)
    add_executable(${target} "${source_dir}/NativeLoaderConsumer.cpp")
    target_include_directories(${target} PRIVATE "${include_dirs}")
    target_compile_features(${target} PRIVATE cxx_std_23)
    set_target_properties(${target} PROPERTIES
        COMPILE_WARNING_AS_ERROR "${strict}"
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
    )
    if(WIN32)
        target_link_libraries(${target} PRIVATE bcrypt)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(OpenSSL REQUIRED COMPONENTS Crypto)
        target_link_libraries(${target} PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
    else()
        message(FATAL_ERROR "Native loader example requires Windows or Linux")
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    foreach(kind IN ITEMS good missing malformed)
        add_library(${target}-${kind} SHARED "${source_dir}/NativeLoaderProducer.c")
        target_include_directories(${target}-${kind} PRIVATE "${include_dirs}")
        if(NOT kind STREQUAL "missing")
            target_compile_definitions(${target}-${kind} PRIVATE UE_ABI_EXPORT_EXTENSION)
        endif()
        set_target_properties(${target}-${kind} PROPERTIES C_VISIBILITY_PRESET hidden)
        ue_configure_abi_c(${target}-${kind} "${strict}")
    endforeach()
    target_compile_definitions(${target}-missing PRIVATE UE_LOADER_MISSING_SYMBOL)
    target_compile_definitions(${target}-malformed PRIVATE UE_LOADER_BAD_ABI)
    add_dependencies(${target} ${target}-good ${target}-missing ${target}-malformed)

    add_custom_target(${target}-run
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_LOADER_EXE=$<TARGET_FILE:${target}>"
            "-DUE_LOADER_GOOD=$<TARGET_FILE:${target}-good>"
            "-DUE_LOADER_MISSING=$<TARGET_FILE:${target}-missing>"
            "-DUE_LOADER_MALFORMED=$<TARGET_FILE:${target}-malformed>"
            "-DUE_LOADER_MARKER=$<TARGET_FILE_DIR:${target}>/${target}.marker"
            -P "${source_dir}/NativeLoaderRun.cmake"
        DEPENDS ${target}
        VERBATIM USES_TERMINAL
    )
endfunction()
