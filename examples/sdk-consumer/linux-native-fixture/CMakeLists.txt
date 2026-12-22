# Controlled static x86-64 subjects: no runtime, loader, or instrumentation.
add_executable(ue_linux_native_fixture Main.cpp)
add_executable(ue_linux_native_wait_fixture Main.cpp)
add_executable(ue_linux_native_cpu_fixture Main.cpp)
add_executable(ue_linux_native_memory_fixture Main.cpp)
target_compile_definitions(ue_linux_native_wait_fixture PRIVATE UE_LINUX_WAIT_FIXTURE=1)
target_compile_definitions(ue_linux_native_cpu_fixture PRIVATE UE_LINUX_CPU_FIXTURE=1)
target_compile_definitions(ue_linux_native_memory_fixture PRIVATE UE_LINUX_MEMORY_FIXTURE=1)
foreach(program IN ITEMS ue_linux_native_fixture ue_linux_native_wait_fixture
                         ue_linux_native_cpu_fixture ue_linux_native_memory_fixture)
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
