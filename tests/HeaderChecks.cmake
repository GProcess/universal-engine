# Qualification-only module copied into the independent installed SDK consumer.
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
