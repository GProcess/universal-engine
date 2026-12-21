cmake_minimum_required(VERSION 3.25)
set(arguments)
foreach(kind IN ITEMS GOOD DUPLICATE BAD_COUNT BAD_DESC BAD_ID BAD_PROFILE MISSING BAD_VERSION BAD_STATUS)
    file(SHA256 "${UE_PUBLICATION_${kind}}" digest)
    list(APPEND arguments "${UE_PUBLICATION_${kind}}" "${digest}")
endforeach()
file(REMOVE "${UE_PUBLICATION_MARKER}")
set(ENV{UE_NATIVE_PUBLICATION_MARKER} "${UE_PUBLICATION_MARKER}")
execute_process(
    COMMAND "${UE_PUBLICATION_EXE}" ${arguments} "${UE_PUBLICATION_MARKER}"
    RESULT_VARIABLE result
    TIMEOUT 60)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Native publication example failed: ${result}")
endif()
