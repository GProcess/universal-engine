execute_process(
    COMMAND "${CLI}" ${CLI_ARGUMENT}
    RESULT_VARIABLE cli_result
    OUTPUT_VARIABLE cli_output
    ERROR_VARIABLE cli_error
)

if(NOT cli_result STREQUAL "0")
    message(FATAL_ERROR "Expected CLI exit code 0, got ${cli_result}\n${cli_error}")
endif()

string(REPLACE "\r\n" "\n" cli_output "${cli_output}")
set(expected_usage "Usage: universal [--help | --version]\n")
if(NOT cli_output STREQUAL expected_usage)
    message(FATAL_ERROR "Expected stdout:\n${expected_usage}Actual stdout:\n${cli_output}")
endif()
