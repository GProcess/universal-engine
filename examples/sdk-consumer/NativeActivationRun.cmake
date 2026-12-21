cmake_minimum_required(VERSION 3.25)
set(arguments)
foreach(kind IN ITEMS GOOD LOAD_ONLY BAD_INTERFACE PARTIAL DIRTY BAD_VERSION NULL_INSTANCE BAD_STATUS CHANGED_FAILURE NO_STATE)
    file(SHA256 "${UE_ACTIVATION_${kind}}" digest)
    list(APPEND arguments "${UE_ACTIVATION_${kind}}" "${digest}")
endforeach()
file(REMOVE "${UE_ACTIVATION_MARKER}")
set(ENV{UE_NATIVE_ACTIVATION_MARKER} "${UE_ACTIVATION_MARKER}")
execute_process(
    COMMAND "${UE_ACTIVATION_EXE}" ${arguments} "${UE_ACTIVATION_MARKER}"
    RESULT_VARIABLE result
    TIMEOUT 60)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Native activation example failed: ${result}")
endif()
