cmake_minimum_required(VERSION 3.25)
set(arguments)
foreach(kind IN ITEMS ORIGINAL NEW MISSING_CONTRIBUTION INCOMPATIBLE BAD_ACTIVATE BAD_DESC BAD_RELEASE)
    file(SHA256 "${UE_REPLACEMENT_${kind}}" digest)
    list(APPEND arguments "${UE_REPLACEMENT_${kind}}" "${digest}")
endforeach()
file(REMOVE "${UE_REPLACEMENT_MARKER}")
set(ENV{UE_NATIVE_PUBLICATION_MARKER} "${UE_REPLACEMENT_MARKER}")
execute_process(
    COMMAND "${UE_REPLACEMENT_EXE}" ${arguments} "${UE_REPLACEMENT_MARKER}"
    RESULT_VARIABLE result TIMEOUT 60)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Native replacement example failed: ${result}")
endif()
