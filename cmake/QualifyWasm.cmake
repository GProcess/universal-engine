# Included only by the explicit bounded exchange qualification command.
if(CMAKE_HOST_WIN32)
    set(cargo_hash 1b76b2463ca8f8f1635cbcc423ab392ae3177fa4c4adde185418fc6983b1d43a)
else()
    set(cargo_hash 3e345d27736d3fd84da125f6d9023c493bceaa3a8a6d5007cb3988a28fbca20e)
endif()
component(cargo "${cargo_hash}" "${triple}")
set(guest wasm32-unknown-unknown)
component(rust-std 1ab16d107993f17138ce172dcb414fa9d382b05e937e6467847008dff3bf801a "${guest}")
file(COPY "${stage}/rust-std-${version}-${guest}/rust-std-${guest}/lib" DESTINATION "${root}")

set(module "${stage}/group.wasm")
execute_process(COMMAND "${compiler}" --edition 2024 -D warnings --target "${guest}"
    --crate-type cdylib -C opt-level=3 -C lto=off -C codegen-units=1 -C panic=abort
    -C strip=symbols -C link-arg=-zstack-size=65536
    -C link-arg=--initial-memory=131072 -C link-arg=--max-memory=131072
    "${CMAKE_CURRENT_LIST_DIR}/../tests/interop/group.rs" -o "${module}"
    COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${module}" module_digest)
file(SIZE "${module}" module_size)
if(module_size GREATER 262144)
    message(FATAL_ERROR "Oversized WebAssembly module")
endif()
message(STATUS "Wasm guest ${module_size} bytes: ${module_digest}")

# Cargo verifies registry packages against the reviewed lock. Only fetch may
# use the registry. Dependency build scripts run solely during frozen builds.
set(cargo "${stage}/cargo-${version}-${triple}/cargo/bin/cargo${suffix}")
set(source "${CMAKE_CURRENT_LIST_DIR}/../src/interop/wasm")
set(ENV{CARGO_HOME} "${stage}/c")
set(ENV{CARGO_TARGET_DIR} "${stage}/t")
set(ENV{RUSTC} "${compiler}")
set(ENV{UE_MODULE} "${module}")
set(ENV{UE_MODULE_SHA256} "${module_digest}")
foreach(variable IN ITEMS RUSTC_WRAPPER RUSTC_WORKSPACE_WRAPPER RUSTFLAGS CARGO_ENCODED_RUSTFLAGS)
    unset(ENV{${variable}})
endforeach()
function(run_cargo)
    execute_process(COMMAND "${cargo}" ${ARGV} --manifest-path "${source}/Cargo.toml"
        WORKING_DIRECTORY "${stage}" TIMEOUT 300 COMMAND_ERROR_IS_FATAL ANY)
endfunction()
run_cargo(fetch --locked --target "${triple}")
set(ENV{CARGO_NET_OFFLINE} true)
run_cargo(tree --frozen --target "${triple}" --format "{p} {f}")
run_cargo(test --release --frozen --target "${triple}")
run_cargo(build --release --frozen --target "${triple}")
set(worker "${stage}/t/${triple}/release/ue-bounded-worker${suffix}")
file(SHA256 "${worker}" worker_digest)
file(SHA256 "${module}" observed)
if(NOT observed STREQUAL module_digest)
    message(FATAL_ERROR "Changed module")
endif()
file(SIZE "${worker}" worker_size)
message(STATUS "Wasm worker ${worker_size} bytes: ${worker_digest}")
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --target
    ue_wasm_tests ue_wasm_tracking COMMAND_ERROR_IS_FATAL ANY)
foreach(role IN ITEMS tests tracking)
    execute_process(COMMAND "${build}/ue_wasm_${role}${suffix}" "${worker}"
        "${worker_digest}" "${module_digest}" TIMEOUT 120 COMMAND_ERROR_IS_FATAL ANY)
endforeach()

# Task 104's combined host is a separate private qualification deployment.
# Host-disabled explicit exchange qualification remains usable.
file(STRINGS "${build}/CMakeCache.txt" host_enabled REGEX "^UE_BUILD_HOST:BOOL=ON$")
if(host_enabled)
    file(SHA256 "${producer}" producer_digest)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --target
        ue_bounded_host_tests ue_bounded_host_tracking COMMAND_ERROR_IS_FATAL ANY)
    foreach(role IN ITEMS tests tracking)
        execute_process(COMMAND "${build}/ue_bounded_host_${role}${suffix}" "${producer}"
            "${producer_digest}" "${worker}" "${worker_digest}" "${module_digest}"
            TIMEOUT 180 COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
    execute_process(COMMAND "${CMAKE_COMMAND}"
        "-DUE_FIXTURE=${build}/ue_bounded_host_tests${suffix}"
        "-DUE_PRODUCER=${producer}" "-DUE_PRODUCER_DIGEST=${producer_digest}"
        "-DUE_WORKER=${worker}" "-DUE_WORKER_DIGEST=${worker_digest}"
        "-DUE_MODULE_DIGEST=${module_digest}" "-DUE_FIXTURE_DIR=${stage}/host"
        -P "${CMAKE_CURRENT_LIST_DIR}/../tests/BoundedHostMixed.cmake"
        TIMEOUT 180 COMMAND_ERROR_IS_FATAL ANY)
    include("${CMAKE_CURRENT_LIST_DIR}/QualifyApplications.cmake")
endif()
