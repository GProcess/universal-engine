# Independent static C++ loader extension and separately built C target.
function(ue_add_extension_loading_example target source_dir include_dirs strict test_name)
    add_executable(${target} "${source_dir}/ExtensionLoadingConsumer.cpp"
        "${source_dir}/EnvelopeLoader.cpp"
        "${source_dir}/M07Integrated.cpp"
        "${source_dir}/DeferredProvider.cpp" "${source_dir}/DeferredTarget.cpp"
        "${source_dir}/FramedCodec.cpp" "${source_dir}/FramedParticipant.cpp"
        "${source_dir}/RestrictivePolicy.cpp" "${source_dir}/RestrictiveTarget.cpp")
    target_include_directories(${target} PRIVATE "${include_dirs}")
    target_compile_features(${target} PRIVATE cxx_std_23)
    find_package(Threads REQUIRED)
    target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
    set_target_properties(${target} PROPERTIES
        COMPILE_WARNING_AS_ERROR "${strict}"
        INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    if(WIN32)
        target_link_libraries(${target} PRIVATE bcrypt)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(OpenSSL REQUIRED COMPONENTS Crypto)
        target_link_libraries(${target} PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
    else()
        message(FATAL_ERROR "Extension loading example requires Windows or Linux")
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    foreach(kind IN ITEMS good bad)
        add_library(${target}-${kind} SHARED "${source_dir}/NativePublicationProducer.c")
        target_include_directories(${target}-${kind} PRIVATE "${include_dirs}")
        target_compile_definitions(${target}-${kind} PRIVATE
            UE_ABI_EXPORT_EXTENSION UE_TEST_LIFETIME UE_TEST_LOADING_TARGET)
        if(kind STREQUAL "bad")
            target_compile_definitions(${target}-${kind} PRIVATE UE_TEST_LOADING_BAD_ABI)
        endif()
        set_target_properties(${target}-${kind} PROPERTIES C_VISIBILITY_PRESET hidden)
        ue_configure_abi_c(${target}-${kind} "${strict}")
        add_dependencies(${target} ${target}-${kind})
    endforeach()
    set(command "${CMAKE_COMMAND}"
        "-DUE_LOADING_EXE=$<TARGET_FILE:${target}>"
        "-DUE_LOADING_GOOD=$<TARGET_FILE:${target}-good>"
        "-DUE_LOADING_BAD=$<TARGET_FILE:${target}-bad>"
        "-DUE_LOADING_DIRECTORY=$<TARGET_FILE_DIR:${target}>/${target}-staging"
        -P "${source_dir}/ExtensionLoadingRun.cmake")
    add_custom_target(${target}-run COMMAND ${command}
        DEPENDS ${target} VERBATIM USES_TERMINAL)
    if(NOT test_name STREQUAL "")
        add_test(NAME "${test_name}" COMMAND ${command})
    endif()
endfunction()
