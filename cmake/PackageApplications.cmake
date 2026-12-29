# Explicit qualification with the verified components from QualifyApplications.
check_application_files()
file(CONFIGURE OUTPUT "${build}/application-config/ApplicationPins.hpp"
    CONTENT "#define UE_APPLICATION_DIGESTS \"${parser_digest}${worker_digest}${module_digest}\"\n")
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --target ue_installed_applications
    COMMAND_ERROR_IS_FATAL ANY)
check_application_files()
execute_process(COMMAND "${python}" -I -B "${CMAKE_CURRENT_LIST_DIR}/../tests/interop/package.py"
    "${build}" "${stage}" "${triple}" "${version}" "${parser_digest}" "${worker_digest}" "${module_digest}"
    TIMEOUT 120 COMMAND_ERROR_IS_FATAL ANY)
