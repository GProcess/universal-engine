cmake_minimum_required(VERSION 3.25)

# Probe the actual extracted executable outside its installation directory.
# Never include child output, request data or fixture paths in failure logs.
function(expect status stdout stderr)
    execute_process(
        COMMAND "${UE_HOST_PATH}" ${ARGN}
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 15
    )
    if(NOT "${code}" STREQUAL "${status}" OR
       NOT "${out}" STREQUAL "${stdout}" OR NOT "${err}" STREQUAL "${stderr}")
        message(FATAL_ERROR "Unexpected installed host result for ${ARGV3}")
    endif()
endfunction()

set(config "${UE_EXAMPLES}/config.json")
expect(0 "Universal Engine Host ${UE_EXPECTED_VERSION}\n" "" --version)
expect(0 "Host check: OK\n" "" check --config "${config}")
expect(0 "No declared profiles.\n" "" list --config "${config}")
expect(1 "" "Error: profile unavailable.\n" activate --profile ue.capacity)

set(private_config "private operator path.json")
file(WRITE "${private_config}" [=[{"schema":1,"secret":"operator-input-sentinel"}]=])
expect(1 "" "Error: configuration refused.\n" check --config "${private_config}")
file(REMOVE "${private_config}")

# These real requests must reach selection, without discovery or effect grants.
set(refusal [=[{"schema":2,"ok":false,"code":"not_found","phase":"selection","deadline_expired":false,"native_code_may_have_run":false,"producer_called":false,"managed_effect":"none","cleanup":"not_needed","outputs":null,"external_code_may_have_run":false,"external_cleanup_unconfirmed":false,"external":{"not_dispatched":0,"confirmed_failure":0,"confirmed_success":0,"indeterminate":0}]=])
set(composition [=[,"command":"compose","structurally_valid":false,"completed_leaves":0,"completed_iterations":0,"producer_calls":0,"effects_entered":0,"effects_completed":0,"failure_path":[]}]=])
expect(1 "${refusal}}\n" "" invoke --profile ue.capacity
    --request "${UE_EXAMPLES}/block-count.json" --outcome-schema 2)
expect(1 "${refusal}${composition}\n" "" compose --profile ue.capacity
    --plan "${UE_EXAMPLES}/capacity-plan.json"
    --request "${UE_EXAMPLES}/capacity-request.json" --outcome-schema 2)
message(STATUS "Installed passive host: configuration, empty catalog and redacted refusals verified")
