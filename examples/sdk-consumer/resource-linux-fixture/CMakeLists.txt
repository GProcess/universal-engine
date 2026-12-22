# Independent static subjects, no runtime or sanitizer instrumentation.
add_executable(ue_resource_linux_fixture Main.cpp)
add_executable(ue_resource_linux_replay_fixture Main.cpp)
add_executable(ue_resource_linux_stall_fixture Main.cpp)
target_compile_definitions(ue_resource_linux_replay_fixture PRIVATE UE_RESOURCE_REPLAY_FIXTURE=1)
target_compile_definitions(ue_resource_linux_stall_fixture PRIVATE UE_RESOURCE_STALL_FIXTURE=1)
foreach(program IN ITEMS ue_resource_linux_fixture ue_resource_linux_replay_fixture
                         ue_resource_linux_stall_fixture)
    target_compile_features(${program} PRIVATE cxx_std_23)
    set_target_properties(${program} PROPERTIES
        COMPILE_WARNING_AS_ERROR ON
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
    target_compile_options(${program} PRIVATE
        -Wall -Wextra -Wpedantic -fno-sanitize=all -fno-pie)
    target_link_options(${program} PRIVATE
        -fno-sanitize=all -nostdlib -static -Wl,-no-pie -Wl,-e,_start -Wl,-z,noexecstack)
endforeach()
