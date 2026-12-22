function(ue_add_linux_native_example target source_dir strict test_name)
    add_executable(${target} "${source_dir}/LinuxNativeConsumer.cpp")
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
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
        if(NOT TARGET ue_linux_native_fixture)
            add_subdirectory("${source_dir}/linux-native-fixture"
                "${CMAKE_CURRENT_BINARY_DIR}/linux-native-fixture")
        endif()
        foreach(fixture IN ITEMS ue_linux_native_fixture ue_linux_native_wait_fixture
                                 ue_linux_native_cpu_fixture ue_linux_native_memory_fixture)
            add_dependencies(${target} ${fixture})
            list(APPEND command "$<TARGET_FILE:${fixture}>")
        endforeach()
    endif()
    add_custom_target(${target}-run COMMAND ${command} DEPENDS ${target}
        VERBATIM USES_TERMINAL)
    if(NOT test_name STREQUAL "")
        add_test(NAME "${test_name}" COMMAND ${command})
        set_tests_properties("${test_name}" PROPERTIES TIMEOUT 90)
    endif()
endfunction()
