# Qualification-only module copied into the independent installed SDK consumer.
# Script mode: inspect only the actual independently built fixture's exports.
if(DEFINED UE_SDK_EXPORT_FILE)
    cmake_minimum_required(VERSION 3.25)
    set(expected
        ue_extension_query
        ue_extension_activation_query
        ue_extension_activation_initialize
        ue_extension_activation_cleanup
        ue_extension_contribution_query
        ue_extension_contribution_describe
        ue_extension_contribution_invoke)
    if(NOT UE_SDK_EXPORT_LEGACY)
        list(APPEND expected
            ue_extension_lifetime_query
            ue_extension_lifetime_deactivate
            ue_extension_lifetime_release)
    endif()
    if(UE_SDK_EXPORT_FORMAT STREQUAL "elf")
        execute_process(COMMAND "${UE_SDK_EXPORT_TOOL}" -D --defined-only -j
            "${UE_SDK_EXPORT_FILE}" RESULT_VARIABLE result OUTPUT_VARIABLE output
            ERROR_VARIABLE diagnostics TIMEOUT 20)
        string(STRIP "${output}" output)
        string(REPLACE "\n" ";" actual "${output}")
    elseif(UE_SDK_EXPORT_FORMAT STREQUAL "pe")
        execute_process(COMMAND "${UE_SDK_EXPORT_TOOL}" /DUMP /EXPORTS
            "${UE_SDK_EXPORT_FILE}" RESULT_VARIABLE result OUTPUT_VARIABLE output
            ERROR_VARIABLE diagnostics TIMEOUT 20)
        string(REPLACE "\r\n" "\n" output "${output}")
        string(REPLACE "\n" ";" lines "${output}")
        set(actual)
        set(in_exports OFF)
        set(found_table OFF)
        foreach(line IN LISTS lines)
            string(STRIP "${line}" line)
            if(line MATCHES "^ordinal[ \t]+hint[ \t]+RVA[ \t]+name$")
                if(found_table)
                    message(FATAL_ERROR "Duplicate PE export table")
                endif()
                set(found_table ON)
                set(in_exports ON)
            elseif(in_exports AND line STREQUAL "Summary")
                set(in_exports OFF)
            elseif(in_exports AND NOT line STREQUAL "")
                if(NOT line MATCHES "^[0-9]+[ \t]+[0-9A-Fa-f]+[ \t]+[0-9A-Fa-f]+[ \t]+([A-Za-z_][A-Za-z_0-9]*)([ \t]+=[ \t]+.*)?$")
                    message(FATAL_ERROR "Unexpected PE export row: ${line}")
                endif()
                list(APPEND actual "${CMAKE_MATCH_1}")
            endif()
        endforeach()
        if(NOT found_table)
            message(FATAL_ERROR "Missing PE export table")
        endif()
    else()
        message(FATAL_ERROR "Unknown SDK export format")
    endif()
    if(NOT "${result}" STREQUAL "0")
        message(FATAL_ERROR "Native export inspection failed: ${result}\n${diagnostics}")
    endif()
    list(SORT actual)
    list(SORT expected)
    if(NOT "${actual}" STREQUAL "${expected}")
        message(FATAL_ERROR "Native ABI export inventory mismatch\nExpected: ${expected}\nActual: ${actual}")
    endif()
    list(LENGTH actual count)
    message(STATUS "Installed SDK native ABI export inventory: ${count}/${count} (${UE_SDK_EXPORT_FORMAT})")
    return()
endif()

# Each applicable installed header is the first and only include of its TU.
get_target_property(ue_header_root ue::core INTERFACE_INCLUDE_DIRECTORIES)
list(LENGTH ue_header_root ue_header_root_count)
if(NOT ue_header_root_count EQUAL 1 OR NOT IS_ABSOLUTE "${ue_header_root}")
    message(FATAL_ERROR "Expected one absolute installed SDK include directory")
endif()
set(ue_expected_headers
    ue/Version.hpp
    ue/abi/Activation.h
    ue/abi/Compatibility.hpp
    ue/abi/Contribution.h
    ue/abi/Extension.h
    ue/abi/Lifetime.h
    ue/authority/AuthorityGrant.hpp
    ue/authority/EffectBindings.hpp
    ue/authority/FileReadAccess.hpp
    ue/authority/ProtectedOperation.hpp
    ue/boundary/Frame.hpp
    ue/boundary/FramedEndpoint.hpp
    ue/boundary/LocalEndpoint.hpp
    ue/composition/CompositionDefinition.hpp
    ue/composition/ControlPlan.hpp
    ue/composition/RecursiveExecution.hpp
    ue/composition/SequencePlan.hpp
    ue/contract/ArgumentValidation.hpp
    ue/contract/ContractCompatibility.hpp
    ue/contract/ContractConditions.hpp
    ue/contract/ContractDeclarations.hpp
    ue/contract/ContractDescriptor.hpp
    ue/contract/ContractSignature.hpp
    ue/contract/ContractView.hpp
    ue/contract/InformationRequirement.hpp
    ue/contract/detail/ScalarProfile.hpp
    ue/contributions/ContributionBinding.hpp
    ue/contributions/ContributionCatalog.hpp
    ue/contributions/ContributionDescriptor.hpp
    ue/contributions/ContributionQuery.hpp
    ue/contributions/ContributionResolution.hpp
    ue/contributions/ContributionView.hpp
    ue/execution/ByteStream.hpp
    ue/execution/Cancellation.hpp
    ue/execution/Completion.hpp
    ue/execution/ConditionWait.hpp
    ue/execution/EventSource.hpp
    ue/execution/ExecutionContextView.hpp
    ue/execution/ExecutionLifecycle.hpp
    ue/execution/ExecutionWorker.hpp
    ue/execution/FlowControl.hpp
    ue/execution/MessageChannel.hpp
    ue/execution/Temporal.hpp
    ue/extension/Activation.hpp
    ue/extension/Dependencies.hpp
    ue/extension/ExtensionAuthority.hpp
    ue/extension/ExtensionExecution.hpp
    ue/extension/ExtensionInteraction.hpp
    ue/extension/ExtensionLoading.hpp
    ue/extension/ExtensionPoints.hpp
    ue/extension/Metadata.hpp
    ue/extension/NativeLifetime.hpp
    ue/extension/NativeLoadTypes.hpp
    ue/extension/NativeLoader.hpp
    ue/extension/NativePublication.hpp
    ue/extension/NativeReplacement.hpp
    ue/extension/Trust.hpp
    ue/extension/detail/NativeLoaderLinux.hpp
    ue/extension/detail/NativeLoaderWindows.hpp
    ue/foundation/Error.hpp
    ue/foundation/Result.hpp
    ue/information/Compatibility.hpp
    ue/information/ConversionChain.hpp
    ue/information/ConversionDescriptor.hpp
    ue/information/ConversionPolicy.hpp
    ue/information/Descriptor.hpp
    ue/information/Identity.hpp
    ue/information/MutableValueView.hpp
    ue/information/NativeConversion.hpp
    ue/information/NativeRepresentation.hpp
    ue/information/SemanticValue.hpp
    ue/information/Value.hpp
    ue/information/ValueView.hpp
    ue/instance/LocalInstance.hpp
    ue/instance/LocalSession.hpp
    ue/instance/RemoteEndpoint.hpp
    ue/instance/RemoteSession.hpp
    ue/instance/detail/RemoteTls.hpp
    ue/instance/detail/SessionMessage.hpp
    ue/invocation/Invocation.hpp
    ue/invocation/InvocationEndpoint.hpp
    ue/invocation/InvocationOutputs.hpp
    ue/invocation/ProtectedInvocation.hpp
    ue/isolation/Admission.hpp
    ue/isolation/LinuxNative.hpp
    ue/isolation/WindowsLpac.hpp
    ue/isolation/detail/LinuxImage.hpp
    ue/isolation/detail/LinuxPreparation.hpp
    ue/isolation/detail/WindowsAdmission.hpp
    ue/isolation/detail/WindowsJob.hpp
    ue/isolation/detail/WindowsToken.hpp
    ue/process/ExternalProcess.hpp
    ue/process/ExternalProtocol.hpp
    ue/process/ExternalSession.hpp
    ue/resource/LinuxRead.hpp
    ue/resource/ReadProtocol.hpp
    ue/resource/ReadSession.hpp
    ue/resource/WindowsRead.hpp
)
file(GLOB_RECURSE ue_actual_headers LIST_DIRECTORIES FALSE
    RELATIVE "${ue_header_root}"
    "${ue_header_root}/ue/*.h" "${ue_header_root}/ue/*.hpp")
list(SORT ue_actual_headers)
list(SORT ue_expected_headers)
if(NOT "${ue_actual_headers}" STREQUAL "${ue_expected_headers}")
    message(FATAL_ERROR "Standalone SDK header inventory mismatch")
endif()

set(ue_header_cpp_sources)
set(ue_header_c_sources)
set(ue_header_remote_sources)
set(ue_header_excluded)
set(ue_remote_headers
    ue/instance/RemoteEndpoint.hpp
    ue/instance/RemoteSession.hpp
    ue/instance/detail/RemoteTls.hpp
)
set(ue_header_dir "${CMAKE_CURRENT_BINARY_DIR}/standalone-headers")
file(MAKE_DIRECTORY "${ue_header_dir}")
foreach(header IN LISTS ue_expected_headers)
    # Native loader implementation headers directly include native OS APIs.
    # Other platform-specific detail headers have their own guarded fallbacks.
    if((WIN32 AND header STREQUAL "ue/extension/detail/NativeLoaderLinux.hpp") OR
       (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
        header STREQUAL "ue/extension/detail/NativeLoaderWindows.hpp"))
        list(APPEND ue_header_excluded "${header}")
        continue()
    endif()
    if(header IN_LIST ue_remote_headers AND NOT UE_BUILD_REMOTE_EXAMPLE)
        list(APPEND ue_header_excluded "${header}")
        continue()
    endif()
    string(REPLACE "/" "_" stem "${header}")
    set(source "${ue_header_dir}/${stem}.cpp")
    file(WRITE "${source}" "#include <${header}>\nstatic_assert(true);\n")
    if(header IN_LIST ue_remote_headers)
        list(APPEND ue_header_remote_sources "${source}")
    else()
        list(APPEND ue_header_cpp_sources "${source}")
    endif()
    if(header MATCHES "[.]h$")
        set(source "${ue_header_dir}/${stem}.c")
        file(WRITE "${source}" "#include <${header}>\n_Static_assert(1, \"C11 header\");\n")
        list(APPEND ue_header_c_sources "${source}")
    endif()
endforeach()

function(ue_configure_header_cpp target)
    target_include_directories(${target} PRIVATE "${ue_header_root}")
    target_compile_features(${target} PRIVATE cxx_std_23)
    set_target_properties(${target} PROPERTIES
        COMPILE_WARNING_AS_ERROR ON
        CXX_EXTENSIONS OFF
        UNITY_BUILD OFF
        DISABLE_PRECOMPILE_HEADERS ON)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(ue-sdk-headers-cxx OBJECT ${ue_header_cpp_sources})
ue_configure_header_cpp(ue-sdk-headers-cxx)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The existing optional native loader needs Crypto on Linux, not ue::core.
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_link_libraries(ue-sdk-headers-cxx PRIVATE OpenSSL::Crypto)
elseif(NOT WIN32)
    message(FATAL_ERROR "Unsupported standalone header qualification platform")
endif()

add_library(ue-sdk-headers-c OBJECT ${ue_header_c_sources})
target_include_directories(ue-sdk-headers-c PRIVATE "${ue_header_root}")
ue_configure_abi_c(ue-sdk-headers-c ON)
set_target_properties(ue-sdk-headers-c PROPERTIES UNITY_BUILD OFF DISABLE_PRECOMPILE_HEADERS ON)
if(UE_BUILD_REMOTE_EXAMPLE)
    add_library(ue-sdk-headers-remote OBJECT ${ue_header_remote_sources})
    ue_configure_header_cpp(ue-sdk-headers-remote)
    target_link_libraries(ue-sdk-headers-remote PRIVATE ue::remote)
endif()

list(LENGTH ue_header_cpp_sources ue_header_cpp_count)
list(LENGTH ue_header_remote_sources ue_header_remote_count)
list(LENGTH ue_header_c_sources ue_header_c_count)
list(LENGTH ue_header_excluded ue_header_excluded_count)
math(EXPR ue_header_total "${ue_header_cpp_count} + ${ue_header_remote_count} + ${ue_header_excluded_count}")
list(LENGTH ue_expected_headers ue_header_expected_count)
if(NOT ue_header_total EQUAL ue_header_expected_count OR NOT ue_header_c_count EQUAL 4)
    message(FATAL_ERROR "Incomplete standalone header applicability inventory")
endif()
message(STATUS "Standalone SDK headers: C++ ${ue_header_cpp_count}, remote C++ ${ue_header_remote_count}, C11 ${ue_header_c_count}; excluded: ${ue_header_excluded}")

# Combined layout/signature checks supplement (not replace) standalone headers.
set(ue_abi_layout_source [=[
#include <ue/abi/Activation.h>
#include <ue/abi/Contribution.h>
#include <ue/abi/Extension.h>
#include <ue/abi/Lifetime.h>
#include <stddef.h>

#ifdef __cplusplus
#include <type_traits>
#define UE_CHECK(...) static_assert(__VA_ARGS__)
#define UE_ALIGN(T) alignof(T)
#define UE_SIGNATURE(F, T) static_assert(std::is_same_v<decltype(&(F)), T>)
#else
#define UE_CHECK(...) _Static_assert((__VA_ARGS__), #__VA_ARGS__)
#define UE_ALIGN(T) _Alignof(T)
#define UE_SIGNATURE(F, T) _Static_assert(_Generic(&(F), T: 1, default: 0), #F)
#endif
#define UE_LAYOUT(T, S, A) UE_CHECK(sizeof(T) == (S) && UE_ALIGN(T) == (A))
#define UE_OFFSET(T, F, V) UE_CHECK(offsetof(T, F) == (V))
#define UE_DESCRIPTOR(T) UE_OFFSET(T, struct_size, 0); UE_OFFSET(T, abi_major, 4); UE_OFFSET(T, abi_minor, 8)

UE_LAYOUT(ue_abi_status, 4, 4);
UE_LAYOUT(ue_abi_extension_descriptor, 12, 4);
UE_DESCRIPTOR(ue_abi_extension_descriptor);
UE_LAYOUT(ue_activation_descriptor, 12, 4);
UE_DESCRIPTOR(ue_activation_descriptor);
UE_LAYOUT(ue_contribution_query_result, 16, 4);
UE_DESCRIPTOR(ue_contribution_query_result);
UE_OFFSET(ue_contribution_query_result, count, 12);
UE_LAYOUT(ue_contribution_description, 416, 4);
UE_OFFSET(ue_contribution_description, struct_size, 0);
UE_OFFSET(ue_contribution_description, profile, 4);
UE_OFFSET(ue_contribution_description, version_major, 8);
UE_OFFSET(ue_contribution_description, version_minor, 12);
UE_OFFSET(ue_contribution_description, version_patch, 16);
UE_OFFSET(ue_contribution_description, contract_major, 20);
UE_OFFSET(ue_contribution_description, contract_minor, 24);
UE_OFFSET(ue_contribution_description, contract_patch, 28);
UE_OFFSET(ue_contribution_description, id, 32);
UE_OFFSET(ue_contribution_description, kind, 160);
UE_OFFSET(ue_contribution_description, contract_id, 288);
#if UINTPTR_MAX == UINT64_MAX
UE_LAYOUT(ue_contribution_effect_bridge, 16, 8);
UE_OFFSET(ue_contribution_effect_bridge, context, 0);
UE_OFFSET(ue_contribution_effect_bridge, perform, 8);
#endif
UE_LAYOUT(ue_lifetime_descriptor, 16, 4);
UE_DESCRIPTOR(ue_lifetime_descriptor);
UE_OFFSET(ue_lifetime_descriptor, flags, 12);
UE_CHECK(UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE == 12);
UE_CHECK(UE_ACTIVATION_DESCRIPTOR_V1_SIZE == 12);
UE_CHECK(UE_CONTRIBUTION_QUERY_V1_SIZE == 16);
UE_CHECK(UE_CONTRIBUTION_DESCRIPTION_V1_SIZE == 416);
UE_CHECK(UE_LIFETIME_DESCRIPTOR_V1_SIZE == 16);
UE_CHECK(UE_ABI_MAJOR == 1 && UE_ABI_MINOR == 0);
UE_CHECK(UE_ACTIVATION_ABI_MAJOR == 1 && UE_ACTIVATION_ABI_MINOR == 0);
UE_CHECK(UE_CONTRIBUTION_ABI_MAJOR == 1 && UE_CONTRIBUTION_ABI_MINOR == 0);
UE_CHECK(UE_LIFETIME_ABI_MAJOR == 1 && UE_LIFETIME_ABI_MINOR == 0);
UE_CHECK(UE_ABI_OK == 0 && UE_ABI_INVALID_ARGUMENT == 1 &&
         UE_ABI_INCOMPATIBLE_VERSION == 2 && UE_ABI_INSUFFICIENT_CAPACITY == 3 &&
         UE_ABI_RESOURCE_EXHAUSTED == 4 && UE_ABI_INTERNAL_ERROR == 5);
UE_CHECK(UE_CONTRIBUTION_MAX_COUNT == 64 && UE_CONTRIBUTION_ID_CAPACITY == 128 &&
         UE_CONTRIBUTION_SCALAR_SIZE == 8 && UE_CONTRIBUTION_SCALAR == 1 &&
         UE_CONTRIBUTION_PROTECTED_SCALAR == 2 && UE_LIFETIME_MODULE_RELEASE_ELIGIBLE == 1);
UE_SIGNATURE(ue_extension_query, ue_abi_extension_query_fn);
UE_SIGNATURE(ue_extension_activation_query, ue_activation_query_fn);
UE_SIGNATURE(ue_extension_activation_initialize, ue_activation_initialize_fn);
UE_SIGNATURE(ue_extension_activation_cleanup, ue_activation_cleanup_fn);
UE_SIGNATURE(ue_extension_contribution_query, ue_contribution_query_fn);
UE_SIGNATURE(ue_extension_contribution_describe, ue_contribution_describe_fn);
UE_SIGNATURE(ue_extension_contribution_invoke, ue_contribution_invoke_fn);
UE_SIGNATURE(ue_extension_lifetime_query, ue_lifetime_query_fn);
UE_SIGNATURE(ue_extension_lifetime_deactivate, ue_lifetime_deactivate_fn);
UE_SIGNATURE(ue_extension_lifetime_release, ue_lifetime_release_fn);

typedef ue_abi_status (UE_ABI_CALL *ue_expected_effect_fn)(
    void*, uint32_t, uint64_t, uint32_t, uint64_t*) UE_ABI_NOEXCEPT;
#ifdef __cplusplus
static_assert(std::is_same_v<ue_contribution_effect_fn, ue_expected_effect_fn>);
#else
_Static_assert(_Generic((ue_contribution_effect_fn)0, ue_expected_effect_fn: 1, default: 0),
               "Effect bridge signature");
#endif
]=])
file(WRITE "${ue_header_dir}/abi-layout.c" "${ue_abi_layout_source}")
file(WRITE "${ue_header_dir}/abi-layout.cpp" "${ue_abi_layout_source}")
target_sources(ue-sdk-headers-c PRIVATE "${ue_header_dir}/abi-layout.c")
target_sources(ue-sdk-headers-cxx PRIVATE "${ue_header_dir}/abi-layout.cpp")

# Toolchain inspection is qualification-only; no engine or SDK dependency.
if(WIN32 AND MSVC)
    set(ue_export_format pe)
    set(ue_export_tool "${CMAKE_LINKER}")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(ue_export_format elf)
    set(ue_export_tool "${CMAKE_NM}")
else()
    message(FATAL_ERROR "Unsupported native ABI export qualification environment")
endif()
if(NOT EXISTS "${ue_export_tool}" OR NOT TARGET ue-native-lifetime-consumer-good
        OR NOT TARGET ue-native-lifetime-consumer-legacy)
    message(FATAL_ERROR "Native ABI export qualification inputs are missing")
endif()
add_custom_target(ue-sdk-abi-exports ALL
    COMMAND "${CMAKE_COMMAND}"
        "-DUE_SDK_EXPORT_FORMAT=${ue_export_format}"
        "-DUE_SDK_EXPORT_TOOL=${ue_export_tool}"
        "-DUE_SDK_EXPORT_FILE=$<TARGET_FILE:ue-native-lifetime-consumer-good>"
        -P "${CMAKE_CURRENT_LIST_FILE}"
    COMMAND "${CMAKE_COMMAND}"
        "-DUE_SDK_EXPORT_FORMAT=${ue_export_format}"
        "-DUE_SDK_EXPORT_TOOL=${ue_export_tool}"
        "-DUE_SDK_EXPORT_FILE=$<TARGET_FILE:ue-native-lifetime-consumer-legacy>"
        -DUE_SDK_EXPORT_LEGACY=ON
        -P "${CMAKE_CURRENT_LIST_FILE}"
    DEPENDS ue-native-lifetime-consumer-good ue-native-lifetime-consumer-legacy
    VERBATIM)
