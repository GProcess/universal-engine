cmake_minimum_required(VERSION 3.25)

if(NOT DEFINED UE_BENCHMARK_DIR)
    message(FATAL_ERROR "Missing benchmark directory.")
endif()

file(MAKE_DIRECTORY "${UE_BENCHMARK_DIR}")

set(fixture
    "${UE_BENCHMARK_DIR}/ue-benchmark-fixture.bin"
)

string(REPEAT "0123456789abcdef" 65536 block)

file(WRITE "${fixture}" "${block}")

foreach(index RANGE 1 63)
    file(APPEND "${fixture}" "${block}")
endforeach()

file(SIZE "${fixture}" fixture_size)

if(NOT fixture_size EQUAL 67108864)
    message(FATAL_ERROR "Unexpected benchmark fixture size.")
endif()

message(STATUS "Benchmark fixture: ${fixture_size} bytes")
