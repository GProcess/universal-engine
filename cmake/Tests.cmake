# Register standalone core-only SDK consumer tests without additional fixtures.
function(ue_add_core_consumer_test name source)
    add_executable(ue_${name}_tests ${source})
    target_link_libraries(ue_${name}_tests PRIVATE ue::core)
    ue_enable_warnings(ue_${name}_tests)
    add_test(NAME ue.${name} COMMAND ue_${name}_tests)
endfunction()

if(BUILD_TESTING)
    add_executable(ue_bounded_data_tests tests/BoundedDataTests.cpp)
    target_link_libraries(ue_bounded_data_tests PRIVATE ue::core)
    target_include_directories(ue_bounded_data_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    ue_enable_warnings(ue_bounded_data_tests)
    add_test(NAME ue.bounded_data COMMAND ue_bounded_data_tests)

    add_executable(ue_version_tests
        tests/VersionTests.cpp
    )

    target_link_libraries(ue_version_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_version_tests)

    add_test(
        NAME ue.version
        COMMAND ue_version_tests "${PROJECT_VERSION}" "${UE_RELEASE_VERSION}"
    )

    add_executable(ue_error_tests
        tests/ErrorTests.cpp
    )

    target_link_libraries(ue_error_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_error_tests)

    add_test(
        NAME ue.error
        COMMAND ue_error_tests
    )

    add_executable(ue_result_tests
        tests/ResultTests.cpp
    )

    target_link_libraries(ue_result_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_result_tests)

    add_test(
        NAME ue.result
        COMMAND ue_result_tests
    )

    file(GENERATE
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ue-resource-fixture.txt"
        CONTENT "Universal Engine"
    )

    file(GENERATE
        OUTPUT
            "${CMAKE_CURRENT_BINARY_DIR}/ue-authority-replacement-fixture.txt"
        CONTENT "Replacement resource"
    )

    add_executable(ue_information_tests
        tests/InformationTests.cpp
    )

    target_link_libraries(ue_information_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_information_tests)

    add_test(
        NAME ue.information
        COMMAND ue_information_tests
    )

    add_executable(ue_identity_tests
        tests/IdentityTests.cpp
    )

    target_link_libraries(ue_identity_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_identity_tests)

    add_test(
        NAME ue.identity
        COMMAND ue_identity_tests
    )

    add_executable(ue_descriptor_tests
        tests/DescriptorTests.cpp
    )

    target_link_libraries(ue_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_descriptor_tests)

    add_test(
        NAME ue.descriptor
        COMMAND ue_descriptor_tests
    )

    add_executable(ue_native_representation_tests
        tests/NativeRepresentationTests.cpp
    )

    target_link_libraries(ue_native_representation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_native_representation_tests)

    add_test(
        NAME ue.native_representation
        COMMAND ue_native_representation_tests
    )

    add_executable(ue_semantic_value_tests
        tests/SemanticValueTests.cpp
    )

    target_link_libraries(ue_semantic_value_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_semantic_value_tests)

    add_test(
        NAME ue.semantic_value
        COMMAND ue_semantic_value_tests
    )

    add_executable(ue_representation_extension_tests
        tests/RepresentationExtensionTests.cpp
    )

    target_link_libraries(ue_representation_extension_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_representation_extension_tests)

    add_test(
        NAME ue.representation_extension
        COMMAND ue_representation_extension_tests
    )

    add_executable(ue_compatibility_tests
        tests/CompatibilityTests.cpp
    )

    target_link_libraries(ue_compatibility_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_compatibility_tests)

    add_test(
        NAME ue.compatibility
        COMMAND ue_compatibility_tests
    )

    add_executable(ue_conversion_descriptor_tests
        tests/ConversionDescriptorTests.cpp
    )

    target_link_libraries(ue_conversion_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_conversion_descriptor_tests)

    add_test(
        NAME ue.conversion_descriptor
        COMMAND ue_conversion_descriptor_tests
    )

    add_executable(ue_native_conversion_tests
        tests/NativeConversionTests.cpp
    )

    target_link_libraries(ue_native_conversion_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_native_conversion_tests)

    add_test(
        NAME ue.native_conversion
        COMMAND ue_native_conversion_tests
    )

    add_executable(ue_conversion_policy_tests
        tests/ConversionPolicyTests.cpp
    )

    target_link_libraries(ue_conversion_policy_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_conversion_policy_tests)

    add_test(
        NAME ue.conversion_policy
        COMMAND ue_conversion_policy_tests
    )

    add_executable(ue_conversion_chain_tests
        tests/ConversionChainTests.cpp
    )

    target_link_libraries(ue_conversion_chain_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_conversion_chain_tests)

    add_test(
        NAME ue.conversion_chain
        COMMAND ue_conversion_chain_tests
    )

    add_executable(ue_contract_descriptor_tests
        tests/ContractDescriptorTests.cpp
    )

    target_link_libraries(ue_contract_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_descriptor_tests)

    add_test(
        NAME ue.contract_descriptor
        COMMAND ue_contract_descriptor_tests
    )

    find_package(Threads REQUIRED)
    add_executable(ue_deferred_tests examples/sdk-consumer/DeferredConsumer.cpp
        examples/sdk-consumer/DeferredProvider.cpp examples/sdk-consumer/DeferredTarget.cpp)
    target_link_libraries(ue_deferred_tests PRIVATE ue::core Threads::Threads)
    ue_enable_warnings(ue_deferred_tests)
    add_test(NAME ue.deferred COMMAND ue_deferred_tests)

    add_executable(ue_framed_tests examples/sdk-consumer/FramedConsumer.cpp
        examples/sdk-consumer/FramedCodec.cpp examples/sdk-consumer/FramedParticipant.cpp)
    target_link_libraries(ue_framed_tests PRIVATE ue::core Threads::Threads)
    ue_enable_warnings(ue_framed_tests)
    add_test(NAME ue.framed COMMAND ue_framed_tests)

    add_executable(ue_restrictive_tests examples/sdk-consumer/RestrictiveConsumer.cpp
        examples/sdk-consumer/RestrictivePolicy.cpp examples/sdk-consumer/RestrictiveTarget.cpp)
    target_link_libraries(ue_restrictive_tests PRIVATE ue::core Threads::Threads)
    ue_enable_warnings(ue_restrictive_tests)
    add_test(NAME ue.restrictive COMMAND ue_restrictive_tests)

    add_executable(ue_points_tests examples/sdk-consumer/PointConsumer.cpp)
    target_link_libraries(ue_points_tests PRIVATE ue::core)
    ue_enable_warnings(ue_points_tests)
    add_test(NAME ue.points COMMAND ue_points_tests)

    add_executable(ue_recursive_tests examples/sdk-consumer/RecursiveConsumer.cpp)
    target_link_libraries(ue_recursive_tests PRIVATE ue::core)
    ue_enable_warnings(ue_recursive_tests)
    add_test(NAME ue.recursive COMMAND ue_recursive_tests)

    ue_add_core_consumer_test(control examples/sdk-consumer/ControlConsumer.cpp)

    ue_add_core_consumer_test(sequence examples/sdk-consumer/SequenceConsumer.cpp)

    ue_add_core_consumer_test(composition examples/sdk-consumer/CompositionConsumer.cpp)

    add_executable(ue_contract_signature_tests
        tests/ContractSignatureTests.cpp
    )

    target_link_libraries(ue_contract_signature_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_signature_tests)

    add_test(
        NAME ue.contract_signature
        COMMAND ue_contract_signature_tests
    )

    add_executable(ue_argument_validation_tests
        tests/ArgumentValidationTests.cpp
    )

    target_link_libraries(ue_argument_validation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_argument_validation_tests)

    add_test(
        NAME ue.argument_validation
        COMMAND ue_argument_validation_tests
    )

    add_executable(ue_contract_conditions_tests
        tests/ContractConditionsTests.cpp
    )

    target_link_libraries(ue_contract_conditions_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_conditions_tests)

    add_test(
        NAME ue.contract_conditions
        COMMAND ue_contract_conditions_tests
    )

    add_executable(ue_contract_declarations_tests
        tests/ContractDeclarationsTests.cpp
    )

    target_link_libraries(ue_contract_declarations_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_declarations_tests)

    add_test(
        NAME ue.contract_declarations
        COMMAND ue_contract_declarations_tests
    )

    add_executable(ue_contract_view_tests
        tests/ContractViewTests.cpp
    )

    target_link_libraries(ue_contract_view_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_view_tests)

    add_test(
        NAME ue.contract_view
        COMMAND ue_contract_view_tests
    )

    add_executable(ue_contribution_descriptor_tests
        tests/ContributionDescriptorTests.cpp
    )

    target_link_libraries(ue_contribution_descriptor_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_descriptor_tests)

    add_test(
        NAME ue.contribution_descriptor
        COMMAND ue_contribution_descriptor_tests
    )

    add_executable(ue_contribution_view_tests
        tests/ContributionViewTests.cpp
    )

    target_link_libraries(ue_contribution_view_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_view_tests)

    add_test(
        NAME ue.contribution_view
        COMMAND ue_contribution_view_tests
    )

    add_executable(ue_contribution_catalog_tests
        tests/ContributionCatalogTests.cpp
    )

    target_link_libraries(ue_contribution_catalog_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_catalog_tests)

    add_test(
        NAME ue.contribution_catalog
        COMMAND ue_contribution_catalog_tests
    )

    add_executable(ue_contribution_discovery_tests
        tests/ContributionDiscoveryTests.cpp
    )

    target_link_libraries(ue_contribution_discovery_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_discovery_tests)

    add_test(
        NAME ue.contribution_discovery
        COMMAND ue_contribution_discovery_tests
    )

    add_executable(ue_contribution_extension_tests
        tests/ContributionExtensionTests.cpp
    )

    target_link_libraries(ue_contribution_extension_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_extension_tests)

    add_test(
        NAME ue.contribution_extension
        COMMAND ue_contribution_extension_tests
    )

    add_executable(ue_contract_compatibility_tests
        tests/ContractCompatibilityTests.cpp
    )

    target_link_libraries(ue_contract_compatibility_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contract_compatibility_tests)

    add_test(
        NAME ue.contract_compatibility
        COMMAND ue_contract_compatibility_tests
    )

    add_executable(ue_contribution_resolution_tests
        tests/ContributionResolutionTests.cpp
    )

    target_link_libraries(ue_contribution_resolution_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_resolution_tests)

    add_test(
        NAME ue.contribution_resolution
        COMMAND ue_contribution_resolution_tests
    )

    add_executable(ue_contribution_binding_tests
        tests/ContributionBindingTests.cpp
    )

    target_link_libraries(ue_contribution_binding_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_contribution_binding_tests)

    add_test(
        NAME ue.contribution_binding
        COMMAND ue_contribution_binding_tests
    )

    add_executable(ue_invocation_endpoint_tests
        tests/InvocationEndpointTests.cpp
    )

    target_link_libraries(ue_invocation_endpoint_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_invocation_endpoint_tests)

    add_test(
        NAME ue.invocation_endpoint
        COMMAND ue_invocation_endpoint_tests
    )

    add_executable(ue_invocation_outputs_tests
        tests/InvocationOutputsTests.cpp
    )

    target_link_libraries(ue_invocation_outputs_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_invocation_outputs_tests)

    add_test(
        NAME ue.invocation_outputs
        COMMAND ue_invocation_outputs_tests
    )

    add_executable(ue_invocation_tests
        tests/InvocationTests.cpp
    )

    target_link_libraries(ue_invocation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_invocation_tests)

    add_test(
        NAME ue.invocation
        COMMAND ue_invocation_tests
    )

    add_executable(ue_resolved_invocation_tests
        tests/ResolvedInvocationTests.cpp
    )

    target_link_libraries(ue_resolved_invocation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_resolved_invocation_tests)

    add_test(
        NAME ue.resolved_invocation
        COMMAND ue_resolved_invocation_tests
    )

    add_executable(ue_protected_authority_tests
        tests/ProtectedAuthorityTests.cpp
    )

    target_link_libraries(ue_protected_authority_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_protected_authority_tests)

    add_test(
        NAME ue.protected_authority
        COMMAND ue_protected_authority_tests
    )

    add_executable(ue_effect_bindings_tests
        tests/EffectBindingsTests.cpp
    )

    target_link_libraries(ue_effect_bindings_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_effect_bindings_tests)

    add_test(
        NAME ue.effect_bindings
        COMMAND ue_effect_bindings_tests
    )

    add_executable(ue_protected_invocation_tests
        tests/ProtectedInvocationTests.cpp
    )

    target_link_libraries(ue_protected_invocation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_protected_invocation_tests)

    add_test(
        NAME ue.protected_invocation
        COMMAND ue_protected_invocation_tests
    )

    add_executable(ue_protected_resource_tests
        tests/ProtectedResourceTests.cpp
    )

    target_link_libraries(ue_protected_resource_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_protected_resource_tests)

    add_test(
        NAME ue.protected_resource
        COMMAND ue_protected_resource_tests
            "ue-resource-fixture.txt"
            "ue-authority-replacement-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    add_executable(ue_dynamic_foundation_tests
        tests/DynamicFoundationTests.cpp
        examples/sdk-consumer/DynamicFoundation.cpp
    )

    target_include_directories(ue_dynamic_foundation_tests PRIVATE
        examples/sdk-consumer
    )

    target_link_libraries(ue_dynamic_foundation_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_dynamic_foundation_tests)

    add_test(
        NAME ue.dynamic_foundation
        COMMAND ue_dynamic_foundation_tests
    )

    add_executable(ue_execution_lifecycle_tests
        tests/ExecutionLifecycleTests.cpp
    )

    target_link_libraries(ue_execution_lifecycle_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_execution_lifecycle_tests)

    add_test(
        NAME ue.execution_lifecycle
        COMMAND ue_execution_lifecycle_tests
    )

    add_executable(ue_execution_context_tests
        tests/ExecutionContextTests.cpp
    )

    target_link_libraries(ue_execution_context_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_execution_context_tests)

    add_test(
        NAME ue.execution_context
        COMMAND ue_execution_context_tests
    )

    add_executable(ue_completion_tests
        tests/CompletionTests.cpp
    )

    target_link_libraries(ue_completion_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_completion_tests)

    add_test(
        NAME ue.completion
        COMMAND ue_completion_tests
    )
    set_tests_properties(ue.completion PROPERTIES TIMEOUT 60)

    add_executable(ue_cancellation_temporal_tests
        tests/CancellationTemporalTests.cpp
    )

    target_link_libraries(ue_cancellation_temporal_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_cancellation_temporal_tests)

    add_test(
        NAME ue.cancellation_temporal
        COMMAND ue_cancellation_temporal_tests
    )
    set_tests_properties(ue.cancellation_temporal PROPERTIES TIMEOUT 60)

    add_executable(ue_concurrent_execution_tests
        tests/ConcurrentExecutionTests.cpp
    )

    target_link_libraries(ue_concurrent_execution_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_concurrent_execution_tests)

    add_test(
        NAME ue.concurrent_execution
        COMMAND ue_concurrent_execution_tests
    )
    set_tests_properties(ue.concurrent_execution PROPERTIES TIMEOUT 60)

    add_executable(ue_messages_tests
        tests/MessageChannelTests.cpp
    )

    target_link_libraries(ue_messages_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_messages_tests)

    add_test(
        NAME ue.messages
        COMMAND ue_messages_tests
    )
    set_tests_properties(ue.messages PROPERTIES TIMEOUT 60)

    add_executable(ue_events_tests
        tests/EventSourceTests.cpp
    )

    target_link_libraries(ue_events_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_events_tests)

    add_test(
        NAME ue.events
        COMMAND ue_events_tests
    )
    set_tests_properties(ue.events PROPERTIES TIMEOUT 60)

    add_executable(ue_streams_tests
        tests/ByteStreamTests.cpp
    )

    target_link_libraries(ue_streams_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_streams_tests)

    add_test(
        NAME ue.streams
        COMMAND ue_streams_tests
    )
    set_tests_properties(ue.streams PROPERTIES TIMEOUT 60)

    add_executable(ue_flow_control_tests
        tests/FlowControlTests.cpp
    )

    target_link_libraries(ue_flow_control_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_flow_control_tests)

    add_test(
        NAME ue.flow_control
        COMMAND ue_flow_control_tests
    )
    set_tests_properties(ue.flow_control PROPERTIES TIMEOUT 60)

    add_executable(ue_execution_interaction_tests
        tests/ExecutionInteractionTests.cpp
        examples/sdk-consumer/ExecutionInteraction.cpp
    )

    target_include_directories(ue_execution_interaction_tests PRIVATE
        examples/sdk-consumer
    )

    target_link_libraries(ue_execution_interaction_tests PRIVATE
        ue::core
        Threads::Threads
    )

    ue_enable_warnings(ue_execution_interaction_tests)

    add_test(
        NAME ue.execution_interaction
        COMMAND ue_execution_interaction_tests
    )
    set_tests_properties(ue.execution_interaction PROPERTIES TIMEOUT 60)

    add_executable(ue_resource_tests
        tests/ResourceTests.cpp
    )

    target_link_libraries(ue_resource_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_resource_tests)

    add_test(
        NAME ue.resource
        COMMAND ue_resource_tests "ue-resource-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    add_executable(ue_behavior_tests
        tests/BehaviorTests.cpp
    )

    target_link_libraries(ue_behavior_tests PRIVATE
        ue::core
    )

    target_include_directories(ue_behavior_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )

    ue_enable_warnings(ue_behavior_tests)

    add_test(
        NAME ue.behavior
        COMMAND ue_behavior_tests "ue-resource-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    add_executable(ue_authority_tests
        tests/AuthorityTests.cpp
    )

    target_link_libraries(ue_authority_tests PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_authority_tests)

    add_test(
        NAME ue.authority
        COMMAND ue_authority_tests
            "ue-resource-fixture.txt"
            "ue-authority-replacement-fixture.txt"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )

    if(UE_BUILD_APP)
        set(ue_cli_scenarios
            identity
            help
            version
            unsupported_arguments
            missing_path
            extra_path
            empty_path
            extra_help
            extra_version
            read_missing
            read_empty
            read_text
            read_binary
            read_large
            read_space
            read_unicode
        )

        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            list(APPEND ue_cli_scenarios
                read_native_bytes
                read_output_failure
            )
        endif()

        foreach(scenario IN LISTS ue_cli_scenarios)
            add_test(
                NAME ue.standalone.${scenario}
                COMMAND "${CMAKE_COMMAND}"
                    "-DUE_APP_PATH=$<TARGET_FILE:ue_app>"
                    "-DUE_EXPECTED_VERSION=${UE_RELEASE_VERSION}"
                    "-DUE_SCENARIO=${scenario}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/StandaloneTests.cmake"
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            )
        endforeach()
    endif()
endif()
