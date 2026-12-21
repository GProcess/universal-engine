# Enable C only for the explicit ABI fixtures, not the C++ core.
# Prefer the matching C driver when a versioned C++ driver was selected.
if(NOT CMAKE_C_COMPILER AND "$ENV{CC}" STREQUAL "")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        set(CMAKE_C_COMPILER "${CMAKE_CXX_COMPILER}")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        get_filename_component(ue_abi_driver "${CMAKE_CXX_COMPILER}" NAME)
        get_filename_component(ue_abi_driver_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            string(REPLACE "g++" "gcc" ue_abi_c_driver "${ue_abi_driver}")
        else()
            string(REPLACE "clang++" "clang" ue_abi_c_driver "${ue_abi_driver}")
        endif()
        if(NOT ue_abi_c_driver STREQUAL ue_abi_driver AND
           EXISTS "${ue_abi_driver_dir}/${ue_abi_c_driver}")
            set(CMAKE_C_COMPILER "${ue_abi_driver_dir}/${ue_abi_c_driver}")
        endif()
    endif()
endif()

enable_language(C)

function(ue_configure_abi_c target strict)
    set_target_properties(${target} PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
        COMPILE_WARNING_AS_ERROR "${strict}"
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
    )
    if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
        target_compile_options(${target} PRIVATE /W4)
    elseif(CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()
