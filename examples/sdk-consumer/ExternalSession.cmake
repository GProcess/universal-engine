# The wire producer is independent of the SDK and the core.
function(ue_add_external_session_example target source_dir strict test_name)
    add_executable(${target} "${source_dir}/ExternalSessionConsumer.cpp")
    add_executable(${target}-fixture "${source_dir}/ExternalSessionProducer.cpp")
    target_link_libraries(${target} PRIVATE ue::core)
    if(WIN32)
        target_link_libraries(${target} PRIVATE advapi32)
    endif()
    foreach(program IN ITEMS ${target} ${target}-fixture)
        target_compile_features(${program} PRIVATE cxx_std_23)
        set_target_properties(${program} PROPERTIES
            COMPILE_WARNING_AS_ERROR "${strict}"
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
        if(MSVC)
            target_compile_options(${program} PRIVATE /W4 /permissive-)
        elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
            target_compile_options(${program} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endforeach()
    add_dependencies(${target} ${target}-fixture)
    set(command "$<TARGET_FILE:${target}>"
        "$<TARGET_FILE:${target}-fixture>"
        "$<TARGET_FILE_DIR:${target}>/${target}.marker")
    add_custom_target(${target}-run COMMAND ${command} DEPENDS ${target} VERBATIM USES_TERMINAL)
    if(NOT test_name STREQUAL "")
        add_test(NAME "${test_name}" COMMAND ${command})
        set_tests_properties("${test_name}" PROPERTIES TIMEOUT 120)
    endif()
endfunction()
