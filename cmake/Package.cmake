cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS
    UE_SOURCE_DIR
    UE_BUILD_DIR
    UE_CONFIG
    UE_COMPILER
    UE_EXPECTED_VERSION
    UE_PLATFORM
    UE_ARCHITECTURE
    UE_TOOLCHAIN
    UE_ARCHIVE_FORMAT
    UE_BIN_DIR
    UE_LIB_DIR
    UE_INCLUDE_DIR
    UE_PACKAGE_INSTALL_DIR
    UE_DATA_INSTALL_DIR
    UE_LIBRARY_NAME
    UE_APP_NAME
    UE_HOST_NAME
    UE_EXECUTABLE_SUFFIX
)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR
            "Missing distribution configuration: ${variable}"
        )
    endif()
endforeach()

if(NOT UE_CONFIG STREQUAL "Release")
    message(FATAL_ERROR
        "The initial distribution target requires a Release build."
    )
endif()

if(NOT UE_ARCHIVE_FORMAT MATCHES "^(zip|tar[.]gz)$")
    message(FATAL_ERROR
        "Unsupported archive format."
    )
endif()

if(
    NOT IS_ABSOLUTE "${UE_BUILD_DIR}" OR
    NOT EXISTS "${UE_BUILD_DIR}/cmake_install.cmake" OR
    NOT EXISTS "${UE_BUILD_DIR}/CMakeCache.txt"
)
    message(FATAL_ERROR
        "Invalid distribution build directory."
    )
endif()

if(UE_CI_STAGE_ONLY AND
   (NOT ((CMAKE_HOST_WIN32 AND UE_PLATFORM STREQUAL "windows")
         OR (CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND UE_PLATFORM STREQUAL "linux"))
    OR UE_APP_NAME STREQUAL "" OR UE_HOST_NAME STREQUAL "" OR NOT UE_CAPACITY_PACKAGE
    OR NOT "$ENV{GITHUB_ACTIONS}" STREQUAL "true"
    OR NOT "$ENV{RUNNER_ENVIRONMENT}" STREQUAL "github-hosted"
    OR NOT "$ENV{UE_QUALIFY_REMOTE}" STREQUAL "ON"))
    message(FATAL_ERROR "CI-only staged distribution is not an ordinary package.")
endif()

unset(ENV{DESTDIR})
set(ENV{CMAKE_INSTALL_MODE} "COPY")

function(RunChecked directory)
    execute_process(
        COMMAND ${ARGN}
        WORKING_DIRECTORY "${directory}"
        RESULT_VARIABLE result
        TIMEOUT 600
    )

    if(NOT "${result}" STREQUAL "0")
        message(FATAL_ERROR
            "Distribution command failed.\n"
            "Command: ${ARGN}\n"
            "Result: ${result}"
        )
    endif()
endfunction()

function(CheckInventory root)
    set(expected)
    set(actual)

    foreach(relative IN LISTS ARGN)
        cmake_path(
            NORMAL_PATH relative
            OUTPUT_VARIABLE normalized
        )

        list(APPEND expected "${normalized}")
    endforeach()

    file(GLOB_RECURSE entries
        LIST_DIRECTORIES true
        RELATIVE "${root}"
        "${root}/*"
    )

    foreach(relative IN LISTS entries)
        set(entry "${root}/${relative}")

        if(IS_SYMLINK "${entry}")
            message(FATAL_ERROR
                "Unexpected symbolic link in distribution: ${entry}"
            )
        endif()

        if(NOT IS_DIRECTORY "${entry}")
            list(APPEND actual "${relative}")
        endif()
    endforeach()

    list(SORT expected)
    list(SORT actual)

    if(NOT "${actual}" STREQUAL "${expected}")
        message(FATAL_ERROR
            "Unexpected distribution inventory.\n"
            "Root: ${root}\n"
            "Expected: ${expected}\n"
            "Actual: ${actual}"
        )
    endif()
endfunction()

function(CheckExtractedContent staged extracted)
    file(GLOB_RECURSE files
        LIST_DIRECTORIES false
        RELATIVE "${staged}"
        "${staged}/*"
    )

    foreach(relative IN LISTS files)
        file(SHA256 "${staged}/${relative}" staged_hash)
        file(SHA256 "${extracted}/${relative}" extracted_hash)

        if(NOT staged_hash STREQUAL extracted_hash)
            message(FATAL_ERROR
                "Extracted file content mismatch: ${relative}"
            )
        endif()
    endforeach()
endfunction()

set(work_dir
    "${UE_BUILD_DIR}/ue-package-work/${UE_CONFIG}"
)

set(distribution_dir
    "${UE_BUILD_DIR}/distribution/${UE_CONFIG}"
)

if(UE_CI_STAGE_ONLY)
    set(distribution_dir "${UE_BUILD_DIR}/ue-distribution-staged/${UE_CONFIG}")
endif()

set(artifact_dir "${work_dir}/artifacts")

file(REMOVE_RECURSE
    "${work_dir}"
    "${distribution_dir}"
)

file(MAKE_DIRECTORY "${artifact_dir}")

string(TOLOWER "${UE_CONFIG}" config_name)

string(CONCAT artifact_base
    "universal-engine-${UE_EXPECTED_VERSION}"
    "-${UE_PLATFORM}-${UE_ARCHITECTURE}"
    "-${UE_TOOLCHAIN}-${config_name}"
)

set(common_files
    "${UE_DATA_INSTALL_DIR}/LICENSE"
    "${UE_DATA_INSTALL_DIR}/build-info.txt"
    "${UE_DATA_INSTALL_DIR}/docs/distribution-compatibility.md"
)

set(runtime_files
    "${UE_BIN_DIR}/${UE_APP_NAME}"
    "${UE_DATA_INSTALL_DIR}/docs/user-guide.md"
)

set(host_files
    "${UE_BIN_DIR}/${UE_HOST_NAME}"
    "${UE_DATA_INSTALL_DIR}/licenses/nlohmann-json-3.12.0.txt"
    "${UE_DATA_INSTALL_DIR}/examples/host/config.json"
    "${UE_DATA_INSTALL_DIR}/examples/host/block-count.json"
    "${UE_DATA_INSTALL_DIR}/examples/host/capacity-plan.json"
    "${UE_DATA_INSTALL_DIR}/examples/host/capacity-request.json"
)

set(capacity_files
    "${UE_DATA_INSTALL_DIR}/capacity/universal-engine-capacity-host${UE_EXECUTABLE_SUFFIX}"
    "${UE_DATA_INSTALL_DIR}/capacity/ue_capacity_external${UE_EXECUTABLE_SUFFIX}"
    "${UE_DATA_INSTALL_DIR}/capacity/${UE_NATIVE_NAME}"
    "${UE_DATA_INSTALL_DIR}/examples/host/receipt-plan.json"
    "${UE_DATA_INSTALL_DIR}/examples/host/receipt-request.json"
)

set(sdk_files
    "${UE_LIB_DIR}/${UE_LIBRARY_NAME}"
    "${UE_INCLUDE_DIR}/ue/Version.hpp"
    "${UE_INCLUDE_DIR}/ue/abi/Extension.h"
    "${UE_INCLUDE_DIR}/ue/abi/Activation.h"
    "${UE_INCLUDE_DIR}/ue/extension/Activation.hpp"
    "${UE_INCLUDE_DIR}/ue/abi/Contribution.h"
    "${UE_INCLUDE_DIR}/ue/extension/NativePublication.hpp"
    "${UE_INCLUDE_DIR}/ue/abi/Lifetime.h"
    "${UE_INCLUDE_DIR}/ue/extension/NativeLifetime.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/ExtensionLoading.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/NativeReplacement.hpp"
    "${UE_INCLUDE_DIR}/ue/process/ExternalProcess.hpp"
    "${UE_INCLUDE_DIR}/ue/process/ExternalProtocol.hpp"
    "${UE_INCLUDE_DIR}/ue/process/ExternalSession.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/Admission.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/WindowsLpac.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/LinuxNative.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/detail/LinuxImage.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/detail/LinuxPreparation.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/detail/WindowsAdmission.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/detail/WindowsJob.hpp"
    "${UE_INCLUDE_DIR}/ue/isolation/detail/WindowsToken.hpp"
    "${UE_INCLUDE_DIR}/ue/boundary/Frame.hpp"
    "${UE_INCLUDE_DIR}/ue/boundary/LocalEndpoint.hpp"
    "${UE_INCLUDE_DIR}/ue/boundary/FramedEndpoint.hpp"
    "${UE_INCLUDE_DIR}/ue/resource/ReadProtocol.hpp"
    "${UE_INCLUDE_DIR}/ue/resource/ReadSession.hpp"
    "${UE_INCLUDE_DIR}/ue/instance/LocalInstance.hpp"
    "${UE_INCLUDE_DIR}/ue/instance/LocalSession.hpp"
    "${UE_INCLUDE_DIR}/ue/instance/detail/RemoteTls.hpp"
    "${UE_INCLUDE_DIR}/ue/instance/detail/SessionMessage.hpp"
    "${UE_INCLUDE_DIR}/ue/instance/RemoteEndpoint.hpp"
    "${UE_INCLUDE_DIR}/ue/instance/RemoteSession.hpp"
    "${UE_INCLUDE_DIR}/ue/resource/LinuxRead.hpp"
    "${UE_INCLUDE_DIR}/ue/resource/WindowsRead.hpp"
    "${UE_INCLUDE_DIR}/ue/abi/Compatibility.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/Metadata.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/Trust.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/Dependencies.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/detail/NativeLoaderLinux.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/detail/NativeLoaderWindows.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/NativeLoadTypes.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/NativeLoader.hpp"
    "${UE_INCLUDE_DIR}/ue/foundation/Error.hpp"
    "${UE_INCLUDE_DIR}/ue/foundation/Result.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/ByteStream.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/Cancellation.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/Completion.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/ConditionWait.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/EventSource.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/ExecutionWorker.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/FlowControl.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/MessageChannel.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/Temporal.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/ExecutionLifecycle.hpp"
    "${UE_INCLUDE_DIR}/ue/execution/ExecutionContextView.hpp"
    "${UE_INCLUDE_DIR}/ue/authority/FileReadAccess.hpp"
    "${UE_INCLUDE_DIR}/ue/authority/AuthorityGrant.hpp"
    "${UE_INCLUDE_DIR}/ue/authority/ProtectedOperation.hpp"
    "${UE_INCLUDE_DIR}/ue/authority/EffectBindings.hpp"
    "${UE_INCLUDE_DIR}/ue/information/ValueView.hpp"
    "${UE_INCLUDE_DIR}/ue/information/MutableValueView.hpp"
    "${UE_INCLUDE_DIR}/ue/information/Value.hpp"
    "${UE_INCLUDE_DIR}/ue/information/Identity.hpp"
    "${UE_INCLUDE_DIR}/ue/information/Descriptor.hpp"
    "${UE_INCLUDE_DIR}/ue/information/NativeRepresentation.hpp"
    "${UE_INCLUDE_DIR}/ue/information/SemanticValue.hpp"
    "${UE_INCLUDE_DIR}/ue/information/Compatibility.hpp"
    "${UE_INCLUDE_DIR}/ue/information/ConversionDescriptor.hpp"
    "${UE_INCLUDE_DIR}/ue/information/NativeConversion.hpp"
    "${UE_INCLUDE_DIR}/ue/information/ConversionPolicy.hpp"
    "${UE_INCLUDE_DIR}/ue/information/ConversionChain.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/ContractDescriptor.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/InformationRequirement.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/ContractSignature.hpp"
    "${UE_INCLUDE_DIR}/ue/composition/CompositionDefinition.hpp"
    "${UE_INCLUDE_DIR}/ue/composition/SequencePlan.hpp"
    "${UE_INCLUDE_DIR}/ue/composition/ControlPlan.hpp"
    "${UE_INCLUDE_DIR}/ue/composition/RecursiveExecution.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/ExtensionPoints.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/ExtensionExecution.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/ExtensionInteraction.hpp"
    "${UE_INCLUDE_DIR}/ue/extension/ExtensionAuthority.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/ArgumentValidation.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/ContractConditions.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/ContractDeclarations.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/ContractView.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/ContractCompatibility.hpp"
    "${UE_INCLUDE_DIR}/ue/contract/detail/ScalarProfile.hpp"
    "${UE_INCLUDE_DIR}/ue/contributions/ContributionBinding.hpp"
    "${UE_INCLUDE_DIR}/ue/invocation/Invocation.hpp"
    "${UE_INCLUDE_DIR}/ue/invocation/InvocationEndpoint.hpp"
    "${UE_INCLUDE_DIR}/ue/invocation/InvocationOutputs.hpp"
    "${UE_INCLUDE_DIR}/ue/invocation/ProtectedInvocation.hpp"
    "${UE_INCLUDE_DIR}/ue/contributions/ContributionDescriptor.hpp"
    "${UE_INCLUDE_DIR}/ue/contributions/ContributionView.hpp"
    "${UE_INCLUDE_DIR}/ue/contributions/ContributionCatalog.hpp"
    "${UE_INCLUDE_DIR}/ue/contributions/ContributionQuery.hpp"
    "${UE_INCLUDE_DIR}/ue/contributions/ContributionResolution.hpp"
    "${UE_PACKAGE_INSTALL_DIR}/UniversalEngineConfig.cmake"
    "${UE_PACKAGE_INSTALL_DIR}/UniversalEngineConfigVersion.cmake"
    "${UE_PACKAGE_INSTALL_DIR}/UniversalEngineTargets.cmake"
    "${UE_PACKAGE_INSTALL_DIR}/UniversalEngineTargets-${config_name}.cmake"
    "${UE_DATA_INSTALL_DIR}/docs/abi-compatibility.md"
    "${UE_DATA_INSTALL_DIR}/docs/asynchronous-completion.md"
    "${UE_DATA_INSTALL_DIR}/docs/authority-enforcement.md"
    "${UE_DATA_INSTALL_DIR}/docs/bootstrap-qualification.md"
    "${UE_DATA_INSTALL_DIR}/docs/boundary-representation.md"
    "${UE_DATA_INSTALL_DIR}/docs/cancellation-temporal-semantics.md"
    "${UE_DATA_INSTALL_DIR}/docs/coding-standards.md"
    "${UE_DATA_INSTALL_DIR}/docs/composition-contracts.md"
    "${UE_DATA_INSTALL_DIR}/docs/composition-recursive-qualification.md"
    "${UE_DATA_INSTALL_DIR}/docs/concurrent-execution.md"
    "${UE_DATA_INSTALL_DIR}/docs/contribution-discovery.md"
    "${UE_DATA_INSTALL_DIR}/docs/conversion-compatibility.md"
    "${UE_DATA_INSTALL_DIR}/docs/custom-extension-points.md"
    "${UE_DATA_INSTALL_DIR}/docs/delegation-restriction-revocation.md"
    "${UE_DATA_INSTALL_DIR}/docs/dynamic-contracts.md"
    "${UE_DATA_INSTALL_DIR}/docs/dynamic-foundation-qualification.md"
    "${UE_DATA_INSTALL_DIR}/docs/dynamic-information.md"
    "${UE_DATA_INSTALL_DIR}/docs/dynamic-invocation.md"
    "${UE_DATA_INSTALL_DIR}/docs/error-semantics.md"
    "${UE_DATA_INSTALL_DIR}/docs/events.md"
    "${UE_DATA_INSTALL_DIR}/docs/execution-context.md"
    "${UE_DATA_INSTALL_DIR}/docs/execution-interaction-qualification.md"
    "${UE_DATA_INSTALL_DIR}/docs/execution-lifecycle.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-activation.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-dependencies.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-discovery.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-lifetime.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-provided-authority.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-provided-execution.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-provided-interaction.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-provided-loading.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-publication.md"
    "${UE_DATA_INSTALL_DIR}/docs/extension-replacement.md"
    "${UE_DATA_INSTALL_DIR}/docs/external-process.md"
    "${UE_DATA_INSTALL_DIR}/docs/external-session.md"
    "${UE_DATA_INSTALL_DIR}/docs/flow-control.md"
    "${UE_DATA_INSTALL_DIR}/docs/foundation-decisions.md"
    "${UE_DATA_INSTALL_DIR}/docs/fundamental-model.md"
    "${UE_DATA_INSTALL_DIR}/docs/implementation-architecture.md"
    "${UE_DATA_INSTALL_DIR}/docs/initial-authority.md"
    "${UE_DATA_INSTALL_DIR}/docs/initial-cli.md"
    "${UE_DATA_INSTALL_DIR}/docs/isolation-admission.md"
    "${UE_DATA_INSTALL_DIR}/docs/isolation-distributed-qualification.md"
    "${UE_DATA_INSTALL_DIR}/docs/linux-native-isolation.md"
    "${UE_DATA_INSTALL_DIR}/docs/local-multi-instance.md"
    "${UE_DATA_INSTALL_DIR}/docs/messages.md"
    "${UE_DATA_INSTALL_DIR}/docs/native-behavior.md"
    "${UE_DATA_INSTALL_DIR}/docs/native-c-abi.md"
    "${UE_DATA_INSTALL_DIR}/docs/native-extension-integration-qualification.md"
    "${UE_DATA_INSTALL_DIR}/docs/native-extension-loading.md"
    "${UE_DATA_INSTALL_DIR}/docs/native-foundation-qualification.md"
    "${UE_DATA_INSTALL_DIR}/docs/native-resources.md"
    "${UE_DATA_INSTALL_DIR}/docs/native-results.md"
    "${UE_DATA_INSTALL_DIR}/docs/operational-architecture.md"
    "${UE_DATA_INSTALL_DIR}/docs/recursive-composition.md"
    "${UE_DATA_INSTALL_DIR}/docs/remote-distributed-interaction.md"
    "${UE_DATA_INSTALL_DIR}/docs/representation-extension.md"
    "${UE_DATA_INSTALL_DIR}/docs/resolution-binding.md"
    "${UE_DATA_INSTALL_DIR}/docs/resource-control.md"
    "${UE_DATA_INSTALL_DIR}/docs/roadmap.md"
    "${UE_DATA_INSTALL_DIR}/docs/sdk-distribution.md"
    "${UE_DATA_INSTALL_DIR}/docs/sdk-integration.md"
    "${UE_DATA_INSTALL_DIR}/docs/sequence-composition.md"
    "${UE_DATA_INSTALL_DIR}/docs/standalone-application.md"
    "${UE_DATA_INSTALL_DIR}/docs/streams.md"
    "${UE_DATA_INSTALL_DIR}/docs/structured-control.md"
    "${UE_DATA_INSTALL_DIR}/docs/windows-lpac.md"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/CMakeLists.txt"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/Main.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/CompositionFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/CompositionConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/SequenceFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/SequenceConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ControlFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ControlConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RecursiveFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RecursiveConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/PointFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/PointConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/DeferredProvider.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/DeferredProvider.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/DeferredFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/DeferredTarget.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/DeferredConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/FramedCodec.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/FramedCodec.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/FramedFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/FramedParticipant.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/FramedConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RestrictivePolicy.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RestrictivePolicy.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RestrictiveFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RestrictiveTarget.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RestrictiveConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/DynamicFoundation.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/DynamicFoundation.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExecutionInteraction.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExecutionInteraction.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeAbi.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeAbiProducer.c"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeAbiConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/AbiNegotiationConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExtensionDiscoveryConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExtensionDependenciesConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeLoaderConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeLoaderProducer.c"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeLoaderRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeLoader.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeActivation.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeActivationConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeActivationProducer.c"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeActivationRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativePublication.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativePublicationConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativePublicationProducer.c"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativePublicationRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativePublicationFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeLifetime.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeLifetimeConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeLifetimeRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/EnvelopeLoader.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/EnvelopeLoader.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExtensionLoadingConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/M07Integrated.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/M07Integrated.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExtensionLoading.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExtensionLoadingRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeReplacement.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeReplacementConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/NativeReplacementRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExternalProcess.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExternalProcessConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExternalProcessFixture.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/BoundaryFrameConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/LocalTransport.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/LocalTransportConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExternalSession.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExternalSessionConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExternalSessionFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ExternalSessionProducer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/IsolationConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/IsolationFixture.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/LinuxNativeConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/LinuxNative.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ResourceControl.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/ResourceControlConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/LocalInstance.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/LocalInstanceRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/LocalInstanceConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RemoteInstance.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RemoteInstanceRun.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/RemoteInstanceConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/M06IntegratedEffect.hpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/M06IntegratedEffect.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/resource-linux-fixture/CMakeLists.txt"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/resource-linux-fixture/Main.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/resource-windows-fixture/CMakeLists.txt"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/resource-windows-fixture/Main.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/linux-native-fixture/CMakeLists.txt"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/linux-native-fixture/Main.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/WindowsJobConsumer.cpp"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/WindowsLpac.cmake"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/windows-lpac-fixture/CMakeLists.txt"
    "${UE_DATA_INSTALL_DIR}/examples/sdk-consumer/windows-lpac-fixture/Main.cpp"
)

file(GLOB_RECURSE documentation
    LIST_DIRECTORIES false
    RELATIVE "${UE_SOURCE_DIR}/docs"
    "${UE_SOURCE_DIR}/docs/*.md"
)

set(documentation_files)

foreach(relative IN LISTS documentation)
    set(installed "${UE_DATA_INSTALL_DIR}/docs/${relative}")
    if(NOT installed IN_LIST common_files AND
       NOT installed IN_LIST runtime_files AND
       NOT installed IN_LIST sdk_files)
        list(APPEND documentation_files "${installed}")
    endif()
endforeach()

set(profiles sdk)

if(NOT UE_APP_NAME STREQUAL "")
    set(profiles runtime sdk complete)
endif()

foreach(profile IN LISTS profiles)
    message(STATUS "=== Distribution profile: ${profile} ===")

    set(stage "${work_dir}/${profile}/stage")
    set(extracted "${work_dir}/${profile}/extracted")
    set(probe_dir "${work_dir}/${profile}/probe")

    file(MAKE_DIRECTORY
        "${stage}"
        "${extracted}"
        "${probe_dir}"
    )

    set(components Common)
    set(expected_files ${common_files})

    if(profile STREQUAL "runtime" OR profile STREQUAL "complete")
        list(APPEND components Runtime)
        list(APPEND expected_files ${runtime_files})
        if(NOT UE_HOST_NAME STREQUAL "")
            list(APPEND expected_files ${host_files})
        endif()
    endif()

    if(profile STREQUAL "sdk" OR profile STREQUAL "complete")
        list(APPEND components SDK)
        list(APPEND expected_files ${sdk_files})
    endif()

    if(profile STREQUAL "complete")
        if(UE_CAPACITY_PACKAGE)
            list(APPEND components Capacity)
            list(APPEND expected_files ${capacity_files})
        endif()
        list(APPEND components Documentation)
        list(APPEND expected_files ${documentation_files})
    endif()

    foreach(component IN LISTS components)
        RunChecked(
            "${UE_BUILD_DIR}"
            "${CMAKE_COMMAND}"
            --install "${UE_BUILD_DIR}"
            --config "${UE_CONFIG}"
            --prefix "${stage}"
            --component "${component}"
        )
    endforeach()

    CheckInventory("${stage}" ${expected_files})

    set(archive_name
        "${artifact_base}-${profile}.${UE_ARCHIVE_FORMAT}"
    )

    set(archive "${artifact_dir}/${archive_name}")
    set(checksum "${archive}.sha256")

    if(UE_ARCHIVE_FORMAT STREQUAL "zip")
        RunChecked(
            "${stage}"
            "${CMAKE_COMMAND}"
            -E tar cf "${archive}" --format=zip .
        )
    else()
        RunChecked(
            "${stage}"
            "${CMAKE_COMMAND}"
            -E tar czf "${archive}" --format=gnutar .
        )
    endif()

    file(SHA256 "${archive}" archive_hash)

    file(CONFIGURE
        OUTPUT "${checksum}"
        CONTENT "${archive_hash}  ${archive_name}\n"
        @ONLY
        NEWLINE_STYLE LF
    )

    file(ARCHIVE_EXTRACT
        INPUT "${archive}"
        DESTINATION "${extracted}"
    )

    file(READ "${checksum}" checksum_content)
    file(SHA256 "${archive}" actual_hash)

    if(NOT "${checksum_content}" STREQUAL
        "${actual_hash}  ${archive_name}\n"
    )
        message(FATAL_ERROR
            "Archive integrity verification failed."
        )
    endif()

    CheckInventory("${extracted}" ${expected_files})
    CheckExtractedContent("${stage}" "${extracted}")
    if(profile STREQUAL "complete" AND UE_CAPACITY_PACKAGE)
        set(bundle "${extracted}/${UE_DATA_INSTALL_DIR}/capacity")
        file(SHA256 "${bundle}/${UE_NATIVE_NAME}" native)
        file(SHA256 "${bundle}/ue_capacity_external${UE_EXECUTABLE_SUFFIX}" external)
        if(NOT native STREQUAL UE_NATIVE_PIN OR NOT external STREQUAL UE_EXTERNAL_PIN)
            message(FATAL_ERROR "Extracted producer pair differs from qualification")
        endif()
        RunChecked(
            "${probe_dir}"
            "${CMAKE_COMMAND}"
            "-DUE_HOST_PATH=${bundle}/universal-engine-capacity-host${UE_EXECUTABLE_SUFFIX}"
            "-DUE_EXAMPLES=${extracted}/${UE_DATA_INSTALL_DIR}/examples/host"
            "-DUE_EXPECTED_VERSION=${UE_EXPECTED_VERSION}"
            -P "${UE_SOURCE_DIR}/tests/InstalledHost.cmake"
        )
    endif()

    if(profile STREQUAL "runtime" OR profile STREQUAL "complete")
        if(NOT UE_HOST_NAME STREQUAL "")
            RunChecked(
                "${probe_dir}"
                "${CMAKE_COMMAND}"
                "-DUE_HOST_PATH=${extracted}/${UE_BIN_DIR}/${UE_HOST_NAME}"
                "-DUE_EXAMPLES=${extracted}/${UE_DATA_INSTALL_DIR}/examples/host"
                "-DUE_EXPECTED_VERSION=${UE_EXPECTED_VERSION}"
                -P "${UE_SOURCE_DIR}/tests/InstalledHost.cmake"
            )
        endif()
        foreach(scenario IN ITEMS
            identity
            help
            version
            read_binary
        )
            RunChecked(
                "${probe_dir}"
                "${CMAKE_COMMAND}"
                "-DUE_APP_PATH=${extracted}/${UE_BIN_DIR}/${UE_APP_NAME}"
                "-DUE_EXPECTED_VERSION=${UE_EXPECTED_VERSION}"
                "-DUE_SCENARIO=${scenario}"
                -P "${UE_SOURCE_DIR}/tests/StandaloneTests.cmake"
            )
        endforeach()
    endif()

    if((profile STREQUAL "sdk" OR profile STREQUAL "complete") AND NOT UE_CI_STAGE_ONLY)
        RunChecked(
            "${probe_dir}"
            "${CMAKE_COMMAND}"
            "-DUE_BUILD_DIR=${UE_BUILD_DIR}"
            "-DUE_CONFIG=${UE_CONFIG}"
            "-DUE_COMPILER=${UE_COMPILER}"
            "-DUE_EXPECTED_VERSION=${UE_EXPECTED_VERSION}"
            "-DUE_PACKAGE_INSTALL_DIR=${UE_PACKAGE_INSTALL_DIR}"
            "-DUE_DATA_INSTALL_DIR=${UE_DATA_INSTALL_DIR}"
            "-DUE_EXECUTABLE_SUFFIX=${UE_EXECUTABLE_SUFFIX}"
            "-DUE_SDK_PREFIX=${extracted}"
            "-DUE_SDK_PROFILE=${profile}"
            -P "${UE_SOURCE_DIR}/tests/SdkTests.cmake"
        )
    endif()

    list(LENGTH expected_files file_count)
    file(SIZE "${archive}" archive_size)

    message(STATUS "Archive: ${archive_name}")
    message(STATUS "Archive size: ${archive_size} bytes")
    message(STATUS "Installed files: ${file_count}")
    message(STATUS "SHA-256: ${archive_hash}")
    if(UE_CI_STAGE_ONLY)
        message(STATUS "Profile ${profile}: staged; full consumer qualification pending")
    else()
        message(STATUS "Profile ${profile}: OK")
    endif()
endforeach()

get_filename_component(
    distribution_parent
    "${distribution_dir}"
    DIRECTORY
)

file(MAKE_DIRECTORY "${distribution_parent}")

file(RENAME
    "${artifact_dir}"
    "${distribution_dir}"
)

message(STATUS "Distribution directory: ${distribution_dir}")
if(UE_CI_STAGE_ONLY)
    message(STATUS "Distribution staged only: NOT QUALIFIED")
else()
    message(STATUS "Distribution qualification: OK")
endif()
