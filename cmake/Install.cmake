include(CMakePackageConfigHelpers)

foreach(directory IN ITEMS
    CMAKE_INSTALL_BINDIR
    CMAKE_INSTALL_LIBDIR
    CMAKE_INSTALL_INCLUDEDIR
    CMAKE_INSTALL_DATADIR
)
    if(
        IS_ABSOLUTE "${${directory}}" OR
        "${${directory}}" MATCHES "(^|/)\\.\\.(/|$)"
    )
        message(FATAL_ERROR
            "${directory} must remain relative to the installation prefix."
        )
    endif()
endforeach()

set(ue_package_install_dir
    "${CMAKE_INSTALL_LIBDIR}/cmake/UniversalEngine"
)

set(ue_data_install_dir
    "${CMAKE_INSTALL_DATADIR}/UniversalEngine"
)

install(
    TARGETS ue_core
    EXPORT UniversalEngineTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    COMPONENT SDK
)

install(
    DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    COMPONENT SDK
)

install(
    EXPORT UniversalEngineTargets
    FILE UniversalEngineTargets.cmake
    NAMESPACE ue::
    DESTINATION "${ue_package_install_dir}"
    COMPONENT SDK
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/UniversalEngineConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/UniversalEngineConfig.cmake"
    INSTALL_DESTINATION "${ue_package_install_dir}"
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/UniversalEngineConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY ExactVersion
)

# Prepend the identity check so it also runs before an early return in the
# generated numeric/architecture compatibility file.
string(CONFIGURE [=[
if((DEFINED UniversalEngine_REQUIRED_RELEASE_VERSION AND
    NOT UniversalEngine_REQUIRED_RELEASE_VERSION STREQUAL "@UE_RELEASE_VERSION@") OR
   (NOT DEFINED UniversalEngine_REQUIRED_RELEASE_VERSION AND
    NOT "@UE_RELEASE_SUFFIX@" STREQUAL ""))
    set(PACKAGE_VERSION "@UE_RELEASE_VERSION@")
    set(PACKAGE_VERSION_EXACT FALSE)
    set(PACKAGE_VERSION_COMPATIBLE FALSE)
    set(PACKAGE_VERSION_UNSUITABLE TRUE)
    return()
endif()
]=] ue_release_version_guard @ONLY)
file(READ "${CMAKE_CURRENT_BINARY_DIR}/UniversalEngineConfigVersion.cmake" ue_numeric_version_file)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/UniversalEngineConfigVersion.cmake"
    "${ue_release_version_guard}\n${ue_numeric_version_file}")

install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/UniversalEngineConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/UniversalEngineConfigVersion.cmake"
    DESTINATION "${ue_package_install_dir}"
    COMPONENT SDK
)

if(UE_BUILD_APP)
    if(UE_BUILD_CAPACITY_PACKAGE)
        install(PROGRAMS "$<TARGET_FILE:ue_capacity_host>" "$<TARGET_FILE:ue_capacity_external>"
            DESTINATION "${ue_data_install_dir}/capacity" COMPONENT Capacity)
        install(FILES "$<TARGET_FILE:ue_capacity_native>"
            DESTINATION "${ue_data_install_dir}/capacity" COMPONENT Capacity)
        install(FILES
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/host/receipt-plan.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/host/receipt-request.json"
            DESTINATION "${ue_data_install_dir}/examples/host" COMPONENT Capacity)
    endif()
    if(UE_BUILD_HOST)
        install(
            TARGETS ue_host
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
            COMPONENT Runtime
        )
        install(
            FILES "${CMAKE_CURRENT_SOURCE_DIR}/licenses/nlohmann-json-3.12.0.txt"
            DESTINATION "${ue_data_install_dir}/licenses"
            COMPONENT Runtime
        )
        install(
            FILES
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/host/config.json"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/host/block-count.json"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/host/capacity-plan.json"
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/host/capacity-request.json"
            DESTINATION "${ue_data_install_dir}/examples/host"
            COMPONENT Runtime
        )
    endif()

    install(
        TARGETS ue_app
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        COMPONENT Runtime
    )

    install(
        FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/user-guide.md"
        DESTINATION "${ue_data_install_dir}/docs"
        COMPONENT Runtime
    )
endif()

set(ue_sdk_consumer_dir
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/sdk-consumer"
)

install(
    FILES
        "${ue_sdk_consumer_dir}/CMakeLists.txt"
        "${ue_sdk_consumer_dir}/Main.cpp"
        "${ue_sdk_consumer_dir}/CompositionFixture.hpp"
        "${ue_sdk_consumer_dir}/CompositionConsumer.cpp"
        "${ue_sdk_consumer_dir}/SequenceFixture.hpp"
        "${ue_sdk_consumer_dir}/SequenceConsumer.cpp"
        "${ue_sdk_consumer_dir}/ControlFixture.hpp"
        "${ue_sdk_consumer_dir}/ControlConsumer.cpp"
        "${ue_sdk_consumer_dir}/RecursiveFixture.hpp"
        "${ue_sdk_consumer_dir}/RecursiveConsumer.cpp"
        "${ue_sdk_consumer_dir}/PointFixture.hpp"
        "${ue_sdk_consumer_dir}/PointConsumer.cpp"
        "${ue_sdk_consumer_dir}/DeferredProvider.hpp"
        "${ue_sdk_consumer_dir}/DeferredProvider.cpp"
        "${ue_sdk_consumer_dir}/DeferredFixture.hpp"
        "${ue_sdk_consumer_dir}/DeferredTarget.cpp"
        "${ue_sdk_consumer_dir}/DeferredConsumer.cpp"
        "${ue_sdk_consumer_dir}/FramedCodec.hpp"
        "${ue_sdk_consumer_dir}/FramedCodec.cpp"
        "${ue_sdk_consumer_dir}/FramedFixture.hpp"
        "${ue_sdk_consumer_dir}/FramedParticipant.cpp"
        "${ue_sdk_consumer_dir}/FramedConsumer.cpp"
        "${ue_sdk_consumer_dir}/RestrictivePolicy.hpp"
        "${ue_sdk_consumer_dir}/RestrictivePolicy.cpp"
        "${ue_sdk_consumer_dir}/RestrictiveFixture.hpp"
        "${ue_sdk_consumer_dir}/RestrictiveTarget.cpp"
        "${ue_sdk_consumer_dir}/RestrictiveConsumer.cpp"
        "${ue_sdk_consumer_dir}/DynamicFoundation.hpp"
        "${ue_sdk_consumer_dir}/DynamicFoundation.cpp"
        "${ue_sdk_consumer_dir}/ExecutionInteraction.hpp"
        "${ue_sdk_consumer_dir}/ExecutionInteraction.cpp"
        "${ue_sdk_consumer_dir}/NativeAbi.cmake"
        "${ue_sdk_consumer_dir}/NativeAbiProducer.c"
        "${ue_sdk_consumer_dir}/NativeAbiConsumer.cpp"
        "${ue_sdk_consumer_dir}/AbiNegotiationConsumer.cpp"
        "${ue_sdk_consumer_dir}/ExtensionDiscoveryConsumer.cpp"
        "${ue_sdk_consumer_dir}/ExtensionDependenciesConsumer.cpp"
        "${ue_sdk_consumer_dir}/NativeLoaderConsumer.cpp"
        "${ue_sdk_consumer_dir}/NativeLoaderProducer.c"
        "${ue_sdk_consumer_dir}/NativeLoaderRun.cmake"
        "${ue_sdk_consumer_dir}/NativeLoader.cmake"
        "${ue_sdk_consumer_dir}/NativeActivation.cmake"
        "${ue_sdk_consumer_dir}/NativeActivationConsumer.cpp"
        "${ue_sdk_consumer_dir}/NativeActivationProducer.c"
        "${ue_sdk_consumer_dir}/NativeActivationRun.cmake"
        "${ue_sdk_consumer_dir}/NativePublication.cmake"
        "${ue_sdk_consumer_dir}/NativePublicationConsumer.cpp"
        "${ue_sdk_consumer_dir}/NativePublicationProducer.c"
        "${ue_sdk_consumer_dir}/NativePublicationRun.cmake"
        "${ue_sdk_consumer_dir}/NativePublicationFixture.hpp"
        "${ue_sdk_consumer_dir}/NativeLifetime.cmake"
        "${ue_sdk_consumer_dir}/NativeLifetimeConsumer.cpp"
        "${ue_sdk_consumer_dir}/NativeLifetimeRun.cmake"
        "${ue_sdk_consumer_dir}/EnvelopeLoader.hpp"
        "${ue_sdk_consumer_dir}/EnvelopeLoader.cpp"
        "${ue_sdk_consumer_dir}/ExtensionLoadingConsumer.cpp"
        "${ue_sdk_consumer_dir}/M07Integrated.hpp"
        "${ue_sdk_consumer_dir}/M07Integrated.cpp"
        "${ue_sdk_consumer_dir}/ExtensionLoading.cmake"
        "${ue_sdk_consumer_dir}/ExtensionLoadingRun.cmake"
        "${ue_sdk_consumer_dir}/NativeReplacement.cmake"
        "${ue_sdk_consumer_dir}/NativeReplacementConsumer.cpp"
        "${ue_sdk_consumer_dir}/NativeReplacementRun.cmake"
        "${ue_sdk_consumer_dir}/ExternalProcess.cmake"
        "${ue_sdk_consumer_dir}/ExternalProcessConsumer.cpp"
        "${ue_sdk_consumer_dir}/ExternalProcessFixture.cpp"
        "${ue_sdk_consumer_dir}/BoundaryFrameConsumer.cpp"
        "${ue_sdk_consumer_dir}/LocalTransport.cmake"
        "${ue_sdk_consumer_dir}/LocalTransportConsumer.cpp"
        "${ue_sdk_consumer_dir}/ExternalSession.cmake"
        "${ue_sdk_consumer_dir}/ExternalSessionConsumer.cpp"
        "${ue_sdk_consumer_dir}/ExternalSessionFixture.hpp"
        "${ue_sdk_consumer_dir}/ExternalSessionProducer.cpp"
        "${ue_sdk_consumer_dir}/IsolationConsumer.cpp"
        "${ue_sdk_consumer_dir}/IsolationFixture.hpp"
        "${ue_sdk_consumer_dir}/LinuxNativeConsumer.cpp"
        "${ue_sdk_consumer_dir}/LinuxNative.cmake"
        "${ue_sdk_consumer_dir}/ResourceControl.cmake"
        "${ue_sdk_consumer_dir}/ResourceControlConsumer.cpp"
        "${ue_sdk_consumer_dir}/LocalInstance.cmake"
        "${ue_sdk_consumer_dir}/LocalInstanceRun.cmake"
        "${ue_sdk_consumer_dir}/LocalInstanceConsumer.cpp"
        "${ue_sdk_consumer_dir}/RemoteInstance.cmake"
        "${ue_sdk_consumer_dir}/RemoteInstanceRun.cmake"
        "${ue_sdk_consumer_dir}/RemoteInstanceConsumer.cpp"
        "${ue_sdk_consumer_dir}/M06IntegratedEffect.hpp"
        "${ue_sdk_consumer_dir}/M06IntegratedEffect.cpp"
        "${ue_sdk_consumer_dir}/WindowsJobConsumer.cpp"
        "${ue_sdk_consumer_dir}/WindowsLpac.cmake"
    DESTINATION "${ue_data_install_dir}/examples/sdk-consumer"
    COMPONENT SDK
)

install(
    FILES
        "${ue_sdk_consumer_dir}/resource-windows-fixture/CMakeLists.txt"
        "${ue_sdk_consumer_dir}/resource-windows-fixture/Main.cpp"
    DESTINATION "${ue_data_install_dir}/examples/sdk-consumer/resource-windows-fixture"
    COMPONENT SDK
)

install(
    FILES
        "${ue_sdk_consumer_dir}/resource-linux-fixture/CMakeLists.txt"
        "${ue_sdk_consumer_dir}/resource-linux-fixture/Main.cpp"
    DESTINATION "${ue_data_install_dir}/examples/sdk-consumer/resource-linux-fixture"
    COMPONENT SDK
)

install(
    FILES
        "${ue_sdk_consumer_dir}/linux-native-fixture/CMakeLists.txt"
        "${ue_sdk_consumer_dir}/linux-native-fixture/Main.cpp"
    DESTINATION "${ue_data_install_dir}/examples/sdk-consumer/linux-native-fixture"
    COMPONENT SDK
)

install(
    FILES
        "${ue_sdk_consumer_dir}/windows-lpac-fixture/CMakeLists.txt"
        "${ue_sdk_consumer_dir}/windows-lpac-fixture/Main.cpp"
    DESTINATION "${ue_data_install_dir}/examples/sdk-consumer/windows-lpac-fixture"
    COMPONENT SDK
)

# Keep the SDK's technical references available offline. The profile uses
# the same canonical paths as Complete, with no second flat copy.
set(ue_sdk_documents
    "abi-compatibility.md"
    "asynchronous-completion.md"
    "authority-enforcement.md"
    "bootstrap-qualification.md"
    "boundary-representation.md"
    "cancellation-temporal-semantics.md"
    "coding-standards.md"
    "composition-contracts.md"
    "composition-recursive-qualification.md"
    "concurrent-execution.md"
    "contribution-discovery.md"
    "conversion-compatibility.md"
    "custom-extension-points.md"
    "delegation-restriction-revocation.md"
    "dynamic-contracts.md"
    "dynamic-foundation-qualification.md"
    "dynamic-information.md"
    "dynamic-invocation.md"
    "error-semantics.md"
    "events.md"
    "execution-context.md"
    "execution-interaction-qualification.md"
    "execution-lifecycle.md"
    "extension-activation.md"
    "extension-dependencies.md"
    "extension-discovery.md"
    "extension-lifetime.md"
    "extension-provided-authority.md"
    "extension-provided-execution.md"
    "extension-provided-interaction.md"
    "extension-provided-loading.md"
    "extension-publication.md"
    "extension-replacement.md"
    "external-process.md"
    "external-session.md"
    "flow-control.md"
    "foundation-decisions.md"
    "fundamental-model.md"
    "implementation-architecture.md"
    "initial-authority.md"
    "initial-cli.md"
    "isolation-admission.md"
    "isolation-distributed-qualification.md"
    "linux-native-isolation.md"
    "local-multi-instance.md"
    "messages.md"
    "native-behavior.md"
    "native-c-abi.md"
    "native-extension-integration-qualification.md"
    "native-extension-loading.md"
    "native-foundation-qualification.md"
    "native-resources.md"
    "native-results.md"
    "operational-architecture.md"
    "recursive-composition.md"
    "remote-distributed-interaction.md"
    "representation-extension.md"
    "resolution-binding.md"
    "resource-control.md"
    "roadmap.md"
    "sdk-distribution.md"
    "sdk-integration.md"
    "sequence-composition.md"
    "standalone-application.md"
    "streams.md"
    "structured-control.md"
    "windows-lpac.md"
)

foreach(relative IN LISTS ue_sdk_documents)
    get_filename_component(directory "${relative}" DIRECTORY)
    install(
        FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/${relative}"
        DESTINATION "${ue_data_install_dir}/docs/${directory}"
        COMPONENT SDK
    )
endforeach()

install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
    DESTINATION "${ue_data_install_dir}"
    COMPONENT Common
)

# Documentation contains only paths not owned by another component.
file(GLOB_RECURSE ue_complete_documents
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES false
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/docs"
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/*.md"
)
list(REMOVE_ITEM ue_complete_documents
    distribution-compatibility.md
    user-guide.md
    ${ue_sdk_documents}
)
foreach(relative IN LISTS ue_complete_documents)
    get_filename_component(directory "${relative}" DIRECTORY)
    install(
        FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/${relative}"
        DESTINATION "${ue_data_install_dir}/docs/${directory}"
        COMPONENT Documentation
    )
endforeach()
