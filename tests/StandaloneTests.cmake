cmake_minimum_required(VERSION 3.25)

if(
    NOT DEFINED UE_APP_PATH OR
    NOT DEFINED UE_EXPECTED_VERSION OR
    NOT DEFINED UE_SCENARIO
)
    message(FATAL_ERROR "Missing standalone test configuration.")
endif()

function(CheckResult expected_exit expected_stdout expected_stderr)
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
endfunction()

function(RunText expected_exit expected_stdout expected_stderr)
    execute_process(
        COMMAND "${UE_APP_PATH}" ${ARGN}
        RESULT_VARIABLE actual_exit
        OUTPUT_VARIABLE actual_stdout
        ERROR_VARIABLE actual_stderr
        TIMEOUT 10
    )

    CheckResult(
        "${expected_exit}"
        "${expected_stdout}"
        "${expected_stderr}"
    )
endfunction()

set(identity "Universal Engine ${UE_EXPECTED_VERSION}\n")

string(CONCAT help
    "Usage:\n"
    "  universal-engine\n"
    "  universal-engine --help\n"
    "  universal-engine --version\n"
    "  universal-engine read <path>\n"
)

set(invalid_arguments "Error: invalid arguments.\n")

if(UE_SCENARIO STREQUAL "identity")
    RunText("0" "${identity}" "")

elseif(UE_SCENARIO STREQUAL "help")
    RunText("0" "${help}" "" --help)

elseif(UE_SCENARIO STREQUAL "version")
    RunText("0" "${identity}" "" --version)

elseif(UE_SCENARIO STREQUAL "unsupported_arguments")
    RunText("1" "" "Error: unknown command.\n" --unsupported)

elseif(UE_SCENARIO STREQUAL "missing_path")
    RunText("1" "" "${invalid_arguments}" read)

elseif(UE_SCENARIO STREQUAL "extra_path")
    RunText("1" "" "${invalid_arguments}" read unused extra)

elseif(UE_SCENARIO STREQUAL "extra_help")
    RunText("1" "" "${invalid_arguments}" --help extra)

elseif(UE_SCENARIO STREQUAL "extra_version")
    RunText("1" "" "${invalid_arguments}" --version extra)

elseif(UE_SCENARIO STREQUAL "empty_path")
    execute_process(
        COMMAND "${UE_APP_PATH}" read ""
        RESULT_VARIABLE actual_exit
        OUTPUT_VARIABLE actual_stdout
        ERROR_VARIABLE actual_stderr
        TIMEOUT 10
    )

    CheckResult("1" "" "Error: empty file path.\n")

elseif(UE_SCENARIO MATCHES "^read_")
    set(test_dir
        "${CMAKE_CURRENT_BINARY_DIR}/ue-cli-${UE_SCENARIO}"
    )

    file(MAKE_DIRECTORY "${test_dir}")

    set(input "${test_dir}/input.bin")
    set(output "${test_dir}/output.bin")

    if(UE_SCENARIO STREQUAL "read_missing")
        file(WRITE "${test_dir}/parent.txt" "Not a directory")

        execute_process(
            COMMAND "${UE_APP_PATH}"
                read "${test_dir}/parent.txt/missing"
            RESULT_VARIABLE actual_exit
            OUTPUT_VARIABLE actual_stdout
            ERROR_VARIABLE actual_stderr
            TIMEOUT 10
        )

        CheckResult(
            "1"
            ""
            "Error: failed to acquire file read access.\n"
        )

        message(STATUS "Standalone scenario passed: ${UE_SCENARIO}")

        return()
    endif()

    if(UE_SCENARIO STREQUAL "read_empty")
        file(WRITE "${input}" "")

    elseif(UE_SCENARIO STREQUAL "read_text")
        file(WRITE "${input}" "Universal Engine\r\nSecond line\n")

    elseif(UE_SCENARIO STREQUAL "read_binary")
        file(COPY_FILE "${UE_APP_PATH}" "${input}")

        string(ASCII 1 10 13 26 127 128 255 control_bytes)

        file(APPEND "${input}" "${control_bytes}")

    elseif(UE_SCENARIO STREQUAL "read_large")
        string(REPEAT "0123456789abcdef" 1024 content)

        file(WRITE "${input}" "${content}tail")

    elseif(UE_SCENARIO STREQUAL "read_space")
        set(input "${test_dir}/file with spaces.bin")

        file(WRITE "${input}" "Space-containing path")

    elseif(UE_SCENARIO STREQUAL "read_unicode")
        set(input "${test_dir}/é漢字😀.bin")

        file(WRITE "${input}" "Unicode path")

    elseif(UE_SCENARIO STREQUAL "read_native_bytes")
        string(ASCII 255 native_byte)

        set(input "${test_dir}/native-${native_byte}.bin")

        file(WRITE "${input}" "Native non-UTF-8 path")

    elseif(UE_SCENARIO STREQUAL "read_output_failure")
        if(NOT EXISTS "/dev/full")
            message(FATAL_ERROR "Required output failure device unavailable.")
        endif()

        file(WRITE "${input}" "Output failure probe")

        execute_process(
            COMMAND "${UE_APP_PATH}" read "${input}"
            RESULT_VARIABLE actual_exit
            OUTPUT_FILE "/dev/full"
            ERROR_VARIABLE actual_stderr
            TIMEOUT 10
        )

        if(NOT "${actual_exit}" STREQUAL "1")
            message(FATAL_ERROR
                "Unexpected output failure result: ${actual_exit}"
            )
        endif()

        if(NOT "${actual_stderr}" STREQUAL
            "Error: failed to write standard output.\n"
        )
            message(FATAL_ERROR
                "Unexpected output failure diagnostic: ${actual_stderr}"
            )
        endif()

        message(STATUS "Standalone scenario passed: ${UE_SCENARIO}")

        return()

    else()
        message(FATAL_ERROR
            "Unknown read scenario: ${UE_SCENARIO}"
        )
    endif()

    execute_process(
        COMMAND "${UE_APP_PATH}" read "${input}"
        RESULT_VARIABLE actual_exit
        OUTPUT_FILE "${output}"
        ERROR_VARIABLE actual_stderr
        TIMEOUT 10
    )

    if(NOT "${actual_exit}" STREQUAL "0")
        message(FATAL_ERROR
            "File transfer failed: ${actual_exit}\n"
            "${actual_stderr}"
        )
    endif()

    if(NOT "${actual_stderr}" STREQUAL "")
        message(FATAL_ERROR
            "Unexpected file transfer diagnostic: ${actual_stderr}"
        )
    endif()

    file(SIZE "${input}" input_size)
    file(SIZE "${output}" output_size)

    if(NOT input_size EQUAL output_size)
        message(FATAL_ERROR
            "Transferred file size mismatch.\n"
            "Expected: ${input_size}\n"
            "Actual: ${output_size}"
        )
    endif()

    file(SHA256 "${input}" input_hash)
    file(SHA256 "${output}" output_hash)

    if(NOT "${input_hash}" STREQUAL "${output_hash}")
        message(FATAL_ERROR
            "Transferred file content mismatch."
        )
    endif()

    message(STATUS "Verified transfer: ${output_size} bytes")

else()
    message(FATAL_ERROR
        "Unknown standalone test scenario: ${UE_SCENARIO}"
    )
endif()

message(STATUS "Standalone scenario passed: ${UE_SCENARIO}")
