# Independent controlled child; only the host SDK consumer is instrumented.
# The static fixture must not load a developer-machine ASan runtime DLL.
if(MSVC)
    string(REPLACE "/fsanitize=address" "" CMAKE_CXX_FLAGS_RELWITHDEBINFO
        "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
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
        target_compile_options(${program} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${program} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()
