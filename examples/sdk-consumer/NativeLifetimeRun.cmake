cmake_minimum_required(VERSION 3.25)
set(arguments)
foreach(kind IN ITEMS GOOD LEGACY BAD_FLAGS BAD_VERSION BAD_STATUS BAD_DEACTIVATE BAD_RELEASE RETAIN)
    file(SHA256 "${UE_LIFETIME_${kind}}" digest)
    list(APPEND arguments "${UE_LIFETIME_${kind}}" "${digest}")
endforeach()
file(REMOVE "${UE_LIFETIME_MARKER}")
set(ENV{UE_NATIVE_PUBLICATION_MARKER} "${UE_LIFETIME_MARKER}")
execute_process(
    COMMAND "${UE_LIFETIME_EXE}" ${arguments} "${UE_LIFETIME_MARKER}"
    RESULT_VARIABLE result
    TIMEOUT 60)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Native lifetime example failed: ${result}")
endif()
