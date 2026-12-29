# Included only after the explicit Release exchange and worker qualification.
# The build owner must control this private directory and its dependencies.
set(examples "${CMAKE_CURRENT_LIST_DIR}/../examples/interop")
set(apps "${build}/applications")
find_program(python NAMES python3 python REQUIRED)
execute_process(COMMAND "${compiler}" --edition 2024 -D warnings --test --target "${triple}"
    "${examples}/parser.rs" -o "${stage}/parser-tests${suffix}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${stage}/parser-tests${suffix}" TIMEOUT 30 COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${compiler}" --edition 2024 -D warnings -O --target "${triple}"
    "${examples}/parser.rs" -o "${stage}/parser${suffix}" COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${stage}/parser${suffix}" parser_digest)
file(MAKE_DIRECTORY "${apps}")
file(COPY_FILE "${stage}/parser${suffix}" "${apps}/parser${suffix}")
file(COPY_FILE "${worker}" "${apps}/worker${suffix}")
function(check_application_files)
    file(SHA256 "${apps}/parser${suffix}" actual_parser)
    file(SHA256 "${apps}/worker${suffix}" actual_worker)
    file(SHA256 "${module}" actual_module)
    if(NOT actual_parser STREQUAL parser_digest OR NOT actual_worker STREQUAL worker_digest
       OR NOT actual_module STREQUAL module_digest)
        message(FATAL_ERROR "Application deployment changed")
    endif()
endfunction()
check_application_files()
file(WRITE "${apps}/pins" "${parser_digest}${worker_digest}${module_digest}")
message(STATUS "Application parser SHA-256: ${parser_digest}")
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --target
    ue_applications ue_application_review ue_application_timing ue_application_tracking COMMAND_ERROR_IS_FATAL ANY)
foreach(file IN ITEMS "${build}/ue_applications${suffix}" "${apps}/parser${suffix}" "${apps}/worker${suffix}" "${apps}/pins")
    cmake_path(GET file FILENAME name)
    file(SIZE "${file}" size)
    message(STATUS "Application stage ${name} bytes: ${size}")
endforeach()
execute_process(COMMAND "${python}" -I -B "${CMAKE_CURRENT_LIST_DIR}/../tests/interop/applications.py"
    "${build}/ue_applications${suffix}" "${build}/ue_application_review${suffix}"
    TIMEOUT 300 COMMAND_ERROR_IS_FATAL ANY)
foreach(role IN ITEMS timing tracking)
    execute_process(COMMAND "${build}/ue_application_${role}${suffix}"
        "${examples}/measurements-plan.json" "${examples}/logs-plan.json"
        TIMEOUT 180 COMMAND_ERROR_IS_FATAL ANY)
endforeach()
check_application_files()

if(UE_PACKAGE_APPLICATIONS)
    include("${CMAKE_CURRENT_LIST_DIR}/PackageApplications.cmake")
endif()
