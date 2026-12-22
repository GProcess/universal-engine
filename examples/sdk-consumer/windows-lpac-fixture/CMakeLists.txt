# Independent, headless controlled child; only the host SDK consumer is
# instrumented. The MSVC fixture uses a raw native entry without CRT startup.
if(MSVC)
    string(REPLACE "/fsanitize=address" "" CMAKE_CXX_FLAGS_RELWITHDEBINFO
        "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
    string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()
add_executable(ue_windows_lpac_fixture Main.cpp)
add_executable(ue_windows_lpac_wait_fixture Main.cpp)
target_compile_definitions(ue_windows_lpac_wait_fixture PRIVATE UE_LPAC_WAIT_FIXTURE=1)
foreach(program IN ITEMS ue_windows_lpac_fixture ue_windows_lpac_wait_fixture)
    target_compile_features(${program} PRIVATE cxx_std_23)
    set_target_properties(${program} PROPERTIES
        COMPILE_WARNING_AS_ERROR ON
        INTERPROCEDURAL_OPTIMIZATION OFF
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(MSVC)
        target_compile_options(${program} PRIVATE /W4 /permissive- /Zl /JMC-)
        target_compile_definitions(${program} PRIVATE UE_LPAC_RAW_ENTRY=1)
        target_link_libraries(${program} PRIVATE kernel32)
        # Avoid implicit console initialization in the independent headless child.
        set_target_properties(${program} PROPERTIES WIN32_EXECUTABLE ON)
        target_link_options(${program} PRIVATE /NODEFAULTLIB /ENTRY:FixtureEntry)
        add_custom_command(TARGET ${program} POST_BUILD
            COMMAND "${CMAKE_LINKER}" /dump /headers /imports "$<TARGET_FILE:${program}>"
            VERBATIM)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${program} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()
