# Saved plan reuse in separate processes with exact records and independent
# native entry/release markers. No fixture path is supplied by the plan.
file(SHA256 "${UE_BASE}" base_hash)
file(SHA256 "${original_child}" child_hash)
set(plan_path "${marker}.plan.json")
set(run_path "${marker}.run.json")

function(composition_run mode reason phase valid value leaves iterations calls entered completed
         effect cleanup path events)
    file(REMOVE "${marker}")
    set(base "${UE_BASE}")
    if(cleanup STREQUAL "unconfirmed")
        set(base "${UE_FAILURE}")
        file(SHA256 "${base}" base_hash)
    endif()
    execute_process(COMMAND "${UE_EXE}" "${mode}" "${base}" "${base_hash}"
        "${original_child}" "${child_hash}" "${marker}"
        RESULT_VARIABLE code OUTPUT_FILE "${marker}.out" ERROR_VARIABLE err TIMEOUT 20)
    file(READ "${marker}.out" data HEX)
    set(actual_events "")
    if(EXISTS "${marker}")
        file(READ "${marker}" actual_events)
    endif()
    if(reason STREQUAL "ok")
        set(ok true)
        set(status 0)
    else()
        set(ok false)
        set(status 1)
    endif()
    if(value STREQUAL "null")
        set(outputs null)
    else()
        set(outputs "{\"output\":{\"type\":\"uint64\",\"value\":\"${value}\"}}")
    endif()
    if(calls EQUAL 0)
        set(producer false)
    else()
        set(producer true)
    endif()
    if(events STREQUAL "")
        set(native false)
    else()
        set(native true)
    endif()
    if(mode STREQUAL "validate_cli")
        set(command validate)
    else()
        set(command compose)
    endif()
    set(expected "{\"schema\":1,\"ok\":${ok},\"code\":\"${reason}\",\"phase\":\"${phase}\",\"deadline_expired\":false,\"native_code_may_have_run\":${native},\"producer_called\":${producer},\"managed_effect\":\"${effect}\",\"cleanup\":\"${cleanup}\",\"outputs\":${outputs},\"command\":\"${command}\",\"structurally_valid\":${valid},\"completed_leaves\":${leaves},\"completed_iterations\":${iterations},\"producer_calls\":${calls},\"effects_entered\":${entered},\"effects_completed\":${completed},\"failure_path\":[${path}]}\n")
    string(HEX "${expected}" reference)
    if(NOT data STREQUAL reference OR NOT code STREQUAL status OR NOT err STREQUAL "" OR
       NOT actual_events STREQUAL events)
        file(READ "${marker}.out" actual)
        message(FATAL_ERROR "Unexpected ${mode} ${reason}: ${code}, ${actual}, ${err}, ${actual_events}\nExpected: ${expected}\nEvents: ${events}")
    endif()
endfunction()

function(run_data value)
    file(WRITE "${run_path}" "{\"schema\":1,\"plan\":{\"id\":\"demo.plan\",\"version\":\"1.0.0\"},\"inputs\":{\"input\":{\"type\":\"uint64\",\"value\":\"${value}\"}},\"timeout_ms\":60000}")
endfunction()

# One saved repetition, three independent executions, no rewrite of the plan.
file(WRITE "${plan_path}" [=[
{"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},"entry":"root","definitions":[
{"name":"inc","kind":"sequence","nodes":[{"name":"step","contribution":{"id":"demo.scalar","version":"1.0.0"},"contract":{"id":"demo.scalar_contract","version":"1.0.0"},"inputs":{"input":{"input":"input"}}}],"outputs":{"output":{"node":"step","output":"output"}}},
{"name":"root","kind":"repetition","max_iterations":2,"predicate":{"input":"input","op":"less_than","constant":{"type":"uint64","value":"42"}},"body":{"definition":"inc","inputs":{"input":"input"},"outputs":{"input":"output"}},"finalizer":{"definition":"inc","inputs":{"input":"input"},"outputs":{"output":"output"}}}]}
]=])
file(SHA256 "${plan_path}" plan_hash)
composition_run(validate_cli ok complete true null 0 0 0 0 0 none not_needed "" "")
run_data(40)
composition_run(compose_cli ok complete true 43 3 2 3 0 0 none complete "" "XBAQDDXBAQDDIIILDRLDR")
run_data(42)
composition_run(compose_cli ok complete true 43 1 0 1 0 0 none complete "" "XBAQDDXBAQDDILDRLDR")
run_data(39)
composition_run(compose_cli limit_exceeded execution true null 2 2 2 0 0 none complete "" "XBAQDDXBAQDDIILDRLDR")
file(SHA256 "${plan_path}" after_hash)
if(NOT plan_hash STREQUAL after_hash)
    message(FATAL_ERROR "Saved plan was changed during validation or execution")
endif()

# The finalizer is the first producer here. Reject malformed native output.
run_data(18446744073709551614)
composition_run(compose_cli invalid_output validation true null 0 0 1 0 0 none complete "2,0" "XBAQDDXBAQDDILDRLDR")

# Reuse one conditional twice. The true branch uses the base scalar
# producer; the false branch uses the child protected producer.
file(WRITE "${plan_path}" [=[
{"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},"entry":"root","definitions":[
{"name":"inc","kind":"sequence","nodes":[{"name":"step","contribution":{"id":"demo.scalar","version":"1.0.0"},"contract":{"id":"demo.scalar_contract","version":"1.0.0"},"inputs":{"input":{"input":"input"}}}],"outputs":{"output":{"node":"step","output":"output"}}},
{"name":"double","kind":"sequence","nodes":[{"name":"step","contribution":{"id":"demo.protected","version":"1.1.0"},"contract":{"id":"demo.protected_contract","version":"1.0.0"},"inputs":{"input":{"input":"input"}}}],"outputs":{"output":{"node":"step","output":"output"}}},
{"name":"choose","kind":"conditional","predicate":{"input":"input","op":"equal","constant":{"type":"uint64","value":"42"}},"when_true":{"definition":"inc","inputs":{"input":"input"},"outputs":{"output":"output"}},"when_false":{"definition":"double","inputs":{"input":"input"},"outputs":{"output":"output"}}},
{"name":"root","kind":"graph","nodes":[{"name":"first","definition":"choose","inputs":{"input":{"input":"input"}}},{"name":"second","definition":"choose","inputs":{"input":{"node":"first","output":"output"}}}],"outputs":{"output":{"node":"second","output":"output"}}}]}
]=])
composition_run(validate_cli ok complete true null 0 0 0 0 0 none not_needed "" "")
run_data(42)
composition_run(compose_cli ok complete true 87 2 0 2 1 1 completed complete "" "XBAQDDXBAQDDIILDRLDR")
run_data(41)
composition_run(compose_cli ok complete true 167 2 0 2 2 2 completed complete "" "XBAQDDXBAQDDIILDRLDR")
composition_run(compose_cli_missing_authority denied admission true null 0 0 0 0 0 none not_needed "" "")
composition_run(compose_cli_wrong_authority denied admission true null 0 0 0 0 0 none complete "" "XBAQDDXBAQDDLDRLDR")
composition_run(compose_cli_expired_authority denied admission true null 0 0 0 0 0 none complete "" "XBAQDDXBAQDDLDRLDR")
composition_run(compose_cli_node_denied denied admission true null 0 0 0 0 0 none complete "0,2,0" "XBAQDDXBAQDDLDRLDR")
composition_run(compose_cli_producer_denied denied admission true null 0 0 0 0 0 none complete "0,2,0" "XBAQDDXBAQDDLDRLDR")
composition_run(compose_cli_throw invocation_failed execution true null 0 0 1 1 0 unknown complete "0,2,0" "XBAQDDXBAQDDILDRLDR")

# The second protected call receives 99 and ignores a refused effect.
# Preserve the completed first call and identify the second occurrence.
run_data(49)
composition_run(compose_cli invocation_failed execution true null 1 0 2 1 1 completed complete "1,2,0" "XBAQDDXBAQDDIILDRLDR")

# An unavailable offer on the unselected true branch still blocks staging.
file(READ "${plan_path}" saved)
string(REPLACE "demo.scalar\"" "demo.absent\"" unavailable "${saved}")
file(WRITE "${plan_path}" "${unavailable}")
composition_run(validate_cli not_found selection false null 0 0 0 0 0 none not_needed "" "")
composition_run(compose_cli not_found selection false null 0 0 0 0 0 none not_needed "" "")
file(WRITE "${plan_path}" "${saved}")

# Identity mismatch does not stage any modules.
file(WRITE "${run_path}" [=[{"schema":1,"plan":{"id":"demo.plan","version":"2.0.0"},"inputs":{"input":{"type":"uint64","value":"41"}},"timeout_ms":60000}]=])
composition_run(compose_cli invalid_request request false null 0 0 0 0 0 none not_needed "" "")

# Native failure after a managed effect preserves the observation but
# cannot return partial output or retry the producer.
file(WRITE "${plan_path}" [=[
{"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},"entry":"run","definitions":[
{"name":"run","kind":"sequence","nodes":[{"name":"one","contribution":{"id":"demo.protected","version":"1.0.0"},"contract":{"id":"demo.protected_contract","version":"1.0.0"},"inputs":{"input":{"input":"input"}}}],"outputs":{"output":{"node":"one","output":"output"}}}]}
]=])
run_data(98)
composition_run(compose_cli invocation_failed execution true null 0 0 1 1 1 completed complete "0" "XBAQDDXBAQDDILDRLDR")
run_data(99)
composition_run(compose_cli invocation_failed execution true null 0 0 1 0 0 none complete "0" "XBAQDDXBAQDDILDRLDR")

# A failed base release suppresses the successful result without hiding
# earlier work or replacing a primary producer failure.
run_data(41)
composition_run(compose_cli cleanup_failed cleanup true null 1 0 1 1 1 completed unconfirmed "" "XBAQDDXBAQDDILDRLDR")
run_data(98)
composition_run(compose_cli invocation_failed execution true null 0 0 1 1 1 completed unconfirmed "0" "XBAQDDXBAQDDILDRLDR")

# A shallow JSON document can encode a deep chain of distinct definitions.
# Exercise the exact depth and the first rejected depth through both commands.
run_data(41)
set(chain [=[{"name":"level1","kind":"sequence","nodes":[{"name":"one","contribution":{"id":"demo.scalar","version":"1.0.0"},"contract":{"id":"demo.scalar_contract","version":"1.0.0"},"inputs":{"input":{"input":"input"}}}],"outputs":{"output":{"node":"one","output":"output"}}}]=])
foreach(depth RANGE 2 17)
    math(EXPR previous "${depth} - 1")
    string(CONFIGURE [=[,{"name":"level@depth@","kind":"graph","nodes":[{"name":"one","definition":"level@previous@","inputs":{"input":{"input":"input"}}}],"outputs":{"output":{"node":"one","output":"output"}}}]=] parent @ONLY)
    string(APPEND chain "${parent}")
    if(depth LESS 16)
        continue()
    endif()
    string(CONFIGURE [=[{"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},"entry":"level@depth@","definitions":[@chain@]}]=] document @ONLY)
    file(WRITE "${plan_path}" "${document}")
    if(depth EQUAL 16)
        composition_run(validate_cli ok complete true null 0 0 0 0 0 none not_needed "" "")
        composition_run(compose_cli ok complete true 42 1 0 1 0 0 none complete "" "XBAQDDXBAQDDILDRLDR")
    else()
        composition_run(validate_cli limit_exceeded request false null 0 0 0 0 0 none not_needed "" "")
        composition_run(compose_cli limit_exceeded request false null 0 0 0 0 0 none not_needed "" "")
    endif()
endforeach()
