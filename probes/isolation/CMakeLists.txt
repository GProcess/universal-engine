cmake_minimum_required(VERSION 3.25)

project(UniversalEngineIsolationProbe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(ue_isolation_probe Main.cpp)

if(WIN32)
    target_compile_definitions(ue_isolation_probe PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )

    target_compile_options(ue_isolation_probe PRIVATE
        /W4 /WX /permissive-
    )

    target_link_libraries(ue_isolation_probe PRIVATE
        Advapi32
        Userenv
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_options(ue_isolation_probe PRIVATE
        -Wall -Wextra -Wpedantic -Werror
    )
else()
    message(FATAL_ERROR "Unsupported isolation probe environment.")
endif()

file(WRITE
    "${CMAKE_CURRENT_BINARY_DIR}/ue-isolation-fixture.txt"
    "Universal Engine"
)
