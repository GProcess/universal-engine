# Controlled independent Windows child: no CRT or sanitizer runtime.
if(MSVC)
    string(REPLACE "/fsanitize=address" "" CMAKE_CXX_FLAGS_RELWITHDEBINFO
        "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
    string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()
add_executable(ue_resource_windows_fixture Main.cpp)
add_executable(ue_resource_windows_replay_fixture Main.cpp)
add_executable(ue_resource_windows_stall_fixture Main.cpp)
target_compile_definitions(ue_resource_windows_replay_fixture PRIVATE UE_RESOURCE_REPLAY_FIXTURE=1)
target_compile_definitions(ue_resource_windows_stall_fixture PRIVATE UE_RESOURCE_STALL_FIXTURE=1)
foreach(program IN ITEMS ue_resource_windows_fixture ue_resource_windows_replay_fixture
                         ue_resource_windows_stall_fixture)
    target_compile_features(${program} PRIVATE cxx_std_23)
    set_target_properties(${program} PROPERTIES
        COMPILE_WARNING_AS_ERROR ON
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(MSVC)
        target_compile_options(${program} PRIVATE /W4 /permissive- /Zl /JMC-)
        target_link_libraries(${program} PRIVATE kernel32)
        set_target_properties(${program} PROPERTIES WIN32_EXECUTABLE ON)
        target_link_options(${program} PRIVATE /NODEFAULTLIB /ENTRY:FixtureEntry)
    else()
        target_compile_options(${program} PRIVATE -Wall -Wextra -Wpedantic -fno-sanitize=all)
        target_link_options(${program} PRIVATE -nostdlib -Wl,-e,FixtureEntry)
        target_link_libraries(${program} PRIVATE kernel32)
    endif()
endforeach()
