function(ue_add_windows_lpac_example target source_dir strict test_name)
    add_executable(${target} "${source_dir}/WindowsJobConsumer.cpp")
    target_link_libraries(${target} PRIVATE ue::core)
    target_compile_features(${target} PRIVATE cxx_std_23)
    set_target_properties(${target} PROPERTIES
        COMPILE_WARNING_AS_ERROR "${strict}"
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set(command "$<TARGET_FILE:${target}>")
    if(WIN32)
        target_link_libraries(${target} PRIVATE advapi32 bcrypt userenv ole32)
        if(NOT TARGET ue_windows_lpac_fixture)
            add_subdirectory("${source_dir}/windows-lpac-fixture"
                "${CMAKE_CURRENT_BINARY_DIR}/windows-lpac-fixture")
        endif()
        add_dependencies(${target} ue_windows_lpac_fixture ue_windows_lpac_wait_fixture)
        list(APPEND command "$<TARGET_FILE:ue_windows_lpac_fixture>"
            "$<TARGET_FILE:ue_windows_lpac_wait_fixture>")
    endif()
    add_custom_target(${target}-run COMMAND ${command} DEPENDS ${target}
        VERBATIM USES_TERMINAL)
    if(NOT test_name STREQUAL "")
        add_test(NAME "${test_name}" COMMAND ${command})
        set_tests_properties("${test_name}" PROPERTIES TIMEOUT 90)
    endif()
endfunction()
