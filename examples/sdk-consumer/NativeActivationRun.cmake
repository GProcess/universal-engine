cmake_minimum_required(VERSION 3.25)
set(arguments)
foreach(kind IN ITEMS GOOD LOAD_ONLY BAD_INTERFACE PARTIAL DIRTY BAD_VERSION NULL_INSTANCE)
    file(SHA256 "${UE_ACTIVATION_${kind}}" digest)
    list(APPEND arguments "${UE_ACTIVATION_${kind}}" "${digest}")
endforeach()
execute_process(
    COMMAND "${UE_ACTIVATION_EXE}" ${arguments}
    RESULT_VARIABLE result
    TIMEOUT 60)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Native activation example failed: ${result}")
endif()
