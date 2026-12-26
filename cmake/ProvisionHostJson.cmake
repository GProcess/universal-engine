cmake_minimum_required(VERSION 3.25)
include("${CMAKE_CURRENT_LIST_DIR}/HostJson.cmake")

if(NOT DEFINED UE_HOST_JSON_HEADER OR UE_HOST_JSON_HEADER STREQUAL "")
    message(FATAL_ERROR "Specify UE_HOST_JSON_HEADER explicitly")
endif()
get_filename_component(header "${UE_HOST_JSON_HEADER}" ABSOLUTE)
get_filename_component(directory "${header}" DIRECTORY)
file(MAKE_DIRECTORY "${directory}")
file(DOWNLOAD
    "https://github.com/nlohmann/json/releases/download/v${UE_HOST_JSON_VERSION}/json.hpp"
    "${header}.download"
    EXPECTED_HASH "SHA256=${UE_HOST_JSON_SHA256}"
    TLS_VERIFY ON
    TIMEOUT 120
    INACTIVITY_TIMEOUT 30
)
file(RENAME "${header}.download" "${header}")
message(STATUS "Verified nlohmann/json ${UE_HOST_JSON_VERSION}: ${UE_HOST_JSON_SHA256}")
