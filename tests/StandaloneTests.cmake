cmake_minimum_required(VERSION 3.25)

if(
    NOT DEFINED UE_APP_PATH OR
    NOT DEFINED UE_EXPECTED_VERSION OR
    NOT DEFINED UE_SCENARIO
)
    message(FATAL_ERROR "Missing standalone test configuration.")
endif()

if(UE_SCENARIO STREQUAL "identity")
    set(arguments)
    set(expected_exit "0")
    set(expected_stdout "Universal Engine ${UE_EXPECTED_VERSION}\n")
    set(expected_stderr "")
elseif(UE_SCENARIO STREQUAL "unsupported_arguments")
    set(arguments "--unsupported")
    set(expected_exit "1")
    set(expected_stdout "")
    set(expected_stderr "Error: command-line arguments are not supported.\n")
else()
    message(FATAL_ERROR "Unknown standalone test scenario: ${UE_SCENARIO}")
endif()

execute_process(
    COMMAND "${UE_APP_PATH}" ${arguments}
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE actual_stdout
    ERROR_VARIABLE actual_stderr
    TIMEOUT 10
)

string(REPLACE "\r\n" "\n" actual_stdout "${actual_stdout}")
string(REPLACE "\r\n" "\n" actual_stderr "${actual_stderr}")

if(NOT "${actual_exit}" STREQUAL "${expected_exit}")
    message(FATAL_ERROR
        "Unexpected process exit result.\n"
        "Expected: ${expected_exit}\n"
        "Actual: ${actual_exit}\n"
        "Standard error: ${actual_stderr}"
    )
endif()

if(NOT "${actual_stdout}" STREQUAL "${expected_stdout}")
    message(FATAL_ERROR
        "Unexpected standard output.\n"
        "Expected: [${expected_stdout}]\n"
        "Actual: [${actual_stdout}]"
    )
endif()

if(NOT "${actual_stderr}" STREQUAL "${expected_stderr}")
    message(FATAL_ERROR
        "Unexpected standard error.\n"
        "Expected: [${expected_stderr}]\n"
        "Actual: [${actual_stderr}]"
    )
endif()

message(STATUS "Standalone scenario passed: ${UE_SCENARIO}")
