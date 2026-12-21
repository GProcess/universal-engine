cmake_minimum_required(VERSION 3.25)
foreach(kind IN ITEMS GOOD MISSING MALFORMED)
    file(SHA256 "${UE_LOADER_${kind}}" digest_${kind})
endforeach()
file(REMOVE "${UE_LOADER_MARKER}")
set(ENV{UE_NATIVE_LOADER_MARKER} "${UE_LOADER_MARKER}")
execute_process(
    COMMAND "${UE_LOADER_EXE}" "${UE_LOADER_GOOD}" "${digest_GOOD}"
        "${UE_LOADER_MISSING}" "${digest_MISSING}"
        "${UE_LOADER_MALFORMED}" "${digest_MALFORMED}" "${UE_LOADER_MARKER}"
    RESULT_VARIABLE result
    TIMEOUT 60
)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Native loader example failed: ${result}")
endif()
