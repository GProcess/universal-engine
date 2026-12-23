function(ue_add_local_instance_example target source_dir strict test_name mode)
    add_executable(${target} "${source_dir}/LocalInstanceConsumer.cpp")
    target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
    target_compile_features(${target} PRIVATE cxx_std_23)
    set_target_properties(${target} PROPERTIES COMPILE_WARNING_AS_ERROR "${strict}"
        INTERPROCEDURAL_OPTIMIZATION OFF INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(WIN32)
        target_link_libraries(${target} PRIVATE advapi32 bcrypt)
    endif()
    set(command "${CMAKE_COMMAND}" "-DUE_EXECUTABLE=$<TARGET_FILE:${target}>"
        "-DUE_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}"
        "-DUE_MODE=${mode}" -P "${source_dir}/LocalInstanceRun.cmake")
    add_custom_target(${target}-run COMMAND ${command}
        DEPENDS ${target} VERBATIM USES_TERMINAL)
    if(NOT test_name STREQUAL "")
        add_test(NAME "${test_name}" COMMAND ${command})
        set_tests_properties("${test_name}" PROPERTIES TIMEOUT 120)
    endif()
endfunction()
