if(UE_BUILD_BENCHMARKS)
    if(BUILD_TESTING)
        add_executable(ue_invocation_allocation_failure_tests
            tests/InvocationAllocationTests.cpp
            benchmarks/AllocationTracking.cpp
        )

        target_include_directories(
            ue_invocation_allocation_failure_tests PRIVATE
            benchmarks
        )

        target_compile_definitions(
            ue_invocation_allocation_failure_tests PRIVATE
            UE_ALLOCATION_FAILURE_INJECTION=1
        )

        target_link_libraries(
            ue_invocation_allocation_failure_tests PRIVATE
            ue::core
        )

        ue_enable_warnings(ue_invocation_allocation_failure_tests)

        set_target_properties(
            ue_invocation_allocation_failure_tests PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        add_test(
            NAME ue.invocation_allocation_failure
            COMMAND ue_invocation_allocation_failure_tests
            CONFIGURATIONS Release
        )
    endif()

    add_executable(ue_deferred_benchmarks
        benchmarks/DeferredBenchmarks.cpp
        benchmarks/DeferredBenchmarkOperations.cpp
        examples/sdk-consumer/DeferredProvider.cpp
        examples/sdk-consumer/DeferredTarget.cpp
    )
    add_executable(ue_deferred_allocation_benchmarks
        benchmarks/DeferredBenchmarks.cpp
        benchmarks/DeferredBenchmarkOperations.cpp
        examples/sdk-consumer/DeferredProvider.cpp
        examples/sdk-consumer/DeferredTarget.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_deferred_allocation_benchmarks PRIVATE
        UE_DEFERRED_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_deferred_benchmarks ue_deferred_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_framed_benchmarks
        benchmarks/FramedBenchmarks.cpp
        benchmarks/FramedBenchmarkOperations.cpp
        examples/sdk-consumer/FramedCodec.cpp
        examples/sdk-consumer/FramedParticipant.cpp
    )
    add_executable(ue_framed_allocation_benchmarks
        benchmarks/FramedBenchmarks.cpp
        benchmarks/FramedBenchmarkOperations.cpp
        examples/sdk-consumer/FramedCodec.cpp
        examples/sdk-consumer/FramedParticipant.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_framed_allocation_benchmarks PRIVATE
        UE_FRAMED_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_framed_benchmarks ue_framed_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_restrictive_benchmarks
        benchmarks/RestrictiveBenchmarks.cpp
        benchmarks/RestrictiveBenchmarkOperations.cpp
        examples/sdk-consumer/RestrictivePolicy.cpp
        examples/sdk-consumer/RestrictiveTarget.cpp
    )
    add_executable(ue_restrictive_allocation_benchmarks
        benchmarks/RestrictiveBenchmarks.cpp
        benchmarks/RestrictiveBenchmarkOperations.cpp
        examples/sdk-consumer/RestrictivePolicy.cpp
        examples/sdk-consumer/RestrictiveTarget.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_restrictive_allocation_benchmarks PRIVATE
        UE_RESTRICTIVE_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_restrictive_benchmarks ue_restrictive_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_points_benchmarks
        benchmarks/PointBenchmarks.cpp
        benchmarks/PointBenchmarkOperations.cpp
    )
    add_executable(ue_points_allocation_benchmarks
        benchmarks/PointBenchmarks.cpp
        benchmarks/PointBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_points_allocation_benchmarks PRIVATE
        UE_POINTS_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_points_benchmarks ue_points_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_recursive_benchmarks
        benchmarks/RecursiveBenchmarks.cpp
        benchmarks/RecursiveBenchmarkOperations.cpp
    )
    add_executable(ue_recursive_allocation_benchmarks
        benchmarks/RecursiveBenchmarks.cpp
        benchmarks/RecursiveBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_recursive_allocation_benchmarks PRIVATE
        UE_RECURSIVE_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_recursive_benchmarks ue_recursive_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_control_benchmarks
        benchmarks/ControlBenchmarks.cpp
        benchmarks/ControlBenchmarkOperations.cpp
    )
    add_executable(ue_control_allocation_benchmarks
        benchmarks/ControlBenchmarks.cpp
        benchmarks/ControlBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_control_allocation_benchmarks PRIVATE
        UE_CONTROL_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_control_benchmarks ue_control_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_sequence_benchmarks
        benchmarks/SequenceBenchmarks.cpp
        benchmarks/SequenceBenchmarkOperations.cpp
    )
    add_executable(ue_sequence_allocation_benchmarks
        benchmarks/SequenceBenchmarks.cpp
        benchmarks/SequenceBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_sequence_allocation_benchmarks PRIVATE
        UE_SEQUENCE_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_sequence_benchmarks ue_sequence_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_composition_benchmarks
        benchmarks/CompositionBenchmarks.cpp
        benchmarks/CompositionBenchmarkOperations.cpp
    )
    add_executable(ue_composition_allocation_benchmarks
        benchmarks/CompositionBenchmarks.cpp
        benchmarks/CompositionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )
    target_compile_definitions(ue_composition_allocation_benchmarks PRIVATE
        UE_COMPOSITION_ALLOCATION_BENCHMARK=1
    )
    foreach(target IN ITEMS ue_composition_benchmarks ue_composition_allocation_benchmarks)
        target_link_libraries(${target} PRIVATE ue::core)
        ue_enable_warnings(${target})
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")
        add_custom_target(ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_invocation_benchmarks
        benchmarks/InvocationBenchmarks.cpp
        benchmarks/InvocationBenchmarkOperations.cpp
    )

    add_executable(ue_invocation_allocation_benchmarks
        benchmarks/InvocationBenchmarks.cpp
        benchmarks/InvocationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_invocation_allocation_benchmarks PRIVATE
        UE_INVOCATION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_invocation_benchmarks
        ue_invocation_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_dynamic_foundation_benchmarks
        benchmarks/DynamicFoundationBenchmarks.cpp
        benchmarks/DynamicFoundationBenchmarkOperations.cpp
    )

    add_executable(ue_dynamic_foundation_allocation_benchmarks
        benchmarks/DynamicFoundationBenchmarks.cpp
        benchmarks/DynamicFoundationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_dynamic_foundation_allocation_benchmarks PRIVATE
        UE_DYNAMIC_FOUNDATION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_dynamic_foundation_benchmarks
        ue_dynamic_foundation_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_execution_lifecycle_benchmarks
        benchmarks/ExecutionLifecycleBenchmarks.cpp
        benchmarks/ExecutionLifecycleBenchmarkOperations.cpp
    )

    add_executable(ue_execution_lifecycle_allocation_benchmarks
        benchmarks/ExecutionLifecycleBenchmarks.cpp
        benchmarks/ExecutionLifecycleBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_execution_lifecycle_allocation_benchmarks PRIVATE
        UE_EXECUTION_LIFECYCLE_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_execution_lifecycle_benchmarks
        ue_execution_lifecycle_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_execution_context_benchmarks
        benchmarks/ExecutionContextBenchmarks.cpp
        benchmarks/ExecutionContextBenchmarkOperations.cpp
    )

    add_executable(ue_execution_context_allocation_benchmarks
        benchmarks/ExecutionContextBenchmarks.cpp
        benchmarks/ExecutionContextBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_execution_context_allocation_benchmarks PRIVATE
        UE_EXECUTION_CONTEXT_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_execution_context_benchmarks
        ue_execution_context_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_completion_benchmarks
        benchmarks/CompletionBenchmarks.cpp
        benchmarks/CompletionBenchmarkOperations.cpp
    )

    add_executable(ue_completion_allocation_benchmarks
        benchmarks/CompletionBenchmarks.cpp
        benchmarks/CompletionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_completion_allocation_benchmarks PRIVATE
        UE_COMPLETION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_completion_benchmarks
        ue_completion_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_cancellation_temporal_benchmarks
        benchmarks/CancellationTemporalBenchmarks.cpp
        benchmarks/CancellationTemporalBenchmarkOperations.cpp
    )

    add_executable(ue_cancellation_temporal_allocation_benchmarks
        benchmarks/CancellationTemporalBenchmarks.cpp
        benchmarks/CancellationTemporalBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_cancellation_temporal_allocation_benchmarks PRIVATE
        UE_CANCELLATION_TEMPORAL_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_cancellation_temporal_benchmarks
        ue_cancellation_temporal_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_concurrent_execution_benchmarks
        benchmarks/ConcurrentExecutionBenchmarks.cpp
        benchmarks/ConcurrentExecutionBenchmarkOperations.cpp
    )

    add_executable(ue_concurrent_execution_allocation_benchmarks
        benchmarks/ConcurrentExecutionBenchmarks.cpp
        benchmarks/ConcurrentExecutionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_concurrent_execution_allocation_benchmarks PRIVATE
        UE_CONCURRENT_EXECUTION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_concurrent_execution_benchmarks
        ue_concurrent_execution_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_messages_benchmarks
        benchmarks/MessageBenchmarks.cpp
        benchmarks/MessageBenchmarkOperations.cpp
    )

    add_executable(ue_messages_allocation_benchmarks
        benchmarks/MessageBenchmarks.cpp
        benchmarks/MessageBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_messages_allocation_benchmarks PRIVATE
        UE_MESSAGES_ALLOCATION_BENCHMARK=1
        UE_ALLOCATION_FAILURE_INJECTION=1
    )

    foreach(target IN ITEMS
        ue_messages_benchmarks
        ue_messages_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_events_benchmarks
        benchmarks/EventBenchmarks.cpp
        benchmarks/EventBenchmarkOperations.cpp
    )

    add_executable(ue_events_allocation_benchmarks
        benchmarks/EventBenchmarks.cpp
        benchmarks/EventBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_events_allocation_benchmarks PRIVATE
        UE_EVENTS_ALLOCATION_BENCHMARK=1
        UE_ALLOCATION_FAILURE_INJECTION=1
    )

    foreach(target IN ITEMS
        ue_events_benchmarks
        ue_events_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_streams_benchmarks
        benchmarks/StreamBenchmarks.cpp
        benchmarks/StreamBenchmarkOperations.cpp
    )

    add_executable(ue_streams_allocation_benchmarks
        benchmarks/StreamBenchmarks.cpp
        benchmarks/StreamBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_streams_allocation_benchmarks PRIVATE
        UE_STREAMS_ALLOCATION_BENCHMARK=1
        UE_ALLOCATION_FAILURE_INJECTION=1
    )

    foreach(target IN ITEMS
        ue_streams_benchmarks
        ue_streams_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_flow_control_benchmarks
        benchmarks/FlowControlBenchmarks.cpp
    )

    add_executable(ue_flow_control_allocation_benchmarks
        benchmarks/FlowControlBenchmarks.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_flow_control_allocation_benchmarks PRIVATE
        UE_FLOW_CONTROL_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_flow_control_benchmarks
        ue_flow_control_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core Threads::Threads)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_authority_benchmarks
        benchmarks/AuthorityBenchmarks.cpp
        benchmarks/AuthorityBenchmarkOperations.cpp
    )

    add_executable(ue_authority_allocation_benchmarks
        benchmarks/AuthorityBenchmarks.cpp
        benchmarks/AuthorityBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_authority_allocation_benchmarks PRIVATE
        UE_AUTHORITY_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_authority_benchmarks
        ue_authority_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_resolution_benchmarks
        benchmarks/ResolutionBenchmarks.cpp
        benchmarks/ResolutionBenchmarkOperations.cpp
    )

    add_executable(ue_resolution_allocation_benchmarks
        benchmarks/ResolutionBenchmarks.cpp
        benchmarks/ResolutionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_resolution_allocation_benchmarks PRIVATE
        UE_RESOLUTION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_resolution_benchmarks
        ue_resolution_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_contribution_benchmarks
        benchmarks/ContributionBenchmarks.cpp
        benchmarks/ContributionBenchmarkOperations.cpp
    )

    add_executable(ue_contribution_allocation_benchmarks
        benchmarks/ContributionBenchmarks.cpp
        benchmarks/ContributionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_contribution_allocation_benchmarks PRIVATE
        UE_CONTRIBUTION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_contribution_benchmarks
        ue_contribution_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_contract_benchmarks
        benchmarks/ContractBenchmarks.cpp
        benchmarks/ContractBenchmarkOperations.cpp
    )

    add_executable(ue_contract_allocation_benchmarks
        benchmarks/ContractBenchmarks.cpp
        benchmarks/ContractBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_contract_allocation_benchmarks PRIVATE
        UE_CONTRACT_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_contract_benchmarks
        ue_contract_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_conversion_benchmarks
        benchmarks/ConversionBenchmarks.cpp
        benchmarks/ConversionBenchmarkOperations.cpp
    )

    add_executable(ue_conversion_allocation_benchmarks
        benchmarks/ConversionBenchmarks.cpp
        benchmarks/ConversionBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_conversion_allocation_benchmarks PRIVATE
        UE_CONVERSION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_conversion_benchmarks
        ue_conversion_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_representation_benchmarks
        benchmarks/RepresentationBenchmarks.cpp
        benchmarks/RepresentationBenchmarkOperations.cpp
    )

    add_executable(ue_representation_allocation_benchmarks
        benchmarks/RepresentationBenchmarks.cpp
        benchmarks/RepresentationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_compile_definitions(
        ue_representation_allocation_benchmarks PRIVATE
        UE_REPRESENTATION_ALLOCATION_BENCHMARK=1
    )

    foreach(target IN ITEMS
        ue_representation_benchmarks
        ue_representation_allocation_benchmarks
    )
        target_link_libraries(${target} PRIVATE ue::core)

        ue_enable_warnings(${target})

        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        string(REGEX REPLACE "^ue_" "" benchmark_name "${target}")

        add_custom_target(
            ue_run_${benchmark_name}
            COMMAND "$<TARGET_FILE:${target}>"
            DEPENDS ${target}
            VERBATIM
            USES_TERMINAL
        )
    endforeach()

    add_executable(ue_information_benchmarks
        benchmarks/InformationBenchmarks.cpp
        benchmarks/InformationBenchmarkOperations.cpp
    )

    target_link_libraries(ue_information_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_information_benchmarks)

    set_target_properties(ue_information_benchmarks PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
    )

    add_custom_target(
        ue_run_information_benchmarks
        COMMAND "$<TARGET_FILE:ue_information_benchmarks>"
        DEPENDS ue_information_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    add_executable(ue_information_allocation_benchmarks
        benchmarks/InformationAllocationBenchmarks.cpp
        benchmarks/InformationBenchmarkOperations.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_link_libraries(ue_information_allocation_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_information_allocation_benchmarks)

    set_target_properties(ue_information_allocation_benchmarks PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
    )

    add_custom_target(
        ue_run_information_allocation_benchmarks
        COMMAND "$<TARGET_FILE:ue_information_allocation_benchmarks>"
        DEPENDS ue_information_allocation_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    add_executable(ue_native_benchmarks
        benchmarks/NativeBenchmarks.cpp
    )

    target_link_libraries(ue_native_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_native_benchmarks)

    add_custom_target(
        ue_run_native_benchmarks
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_BENCHMARK_DIR=${CMAKE_CURRENT_BINARY_DIR}/ue-benchmark-data"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/PrepareFixture.cmake"
        COMMAND "${CMAKE_COMMAND}" -E chdir
            "${CMAKE_CURRENT_BINARY_DIR}/ue-benchmark-data"
            "$<TARGET_FILE:ue_native_benchmarks>"
        DEPENDS ue_native_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    add_executable(ue_allocation_benchmarks
        benchmarks/AllocationBenchmarks.cpp
        benchmarks/AllocationTracking.cpp
    )

    target_link_libraries(ue_allocation_benchmarks PRIVATE
        ue::core
    )

    ue_enable_warnings(ue_allocation_benchmarks)

    set(ue_allocation_data_dir
        "${CMAKE_CURRENT_BINARY_DIR}/ue-allocation-benchmark-data"
    )

    add_custom_target(
        ue_run_allocation_benchmarks
        COMMAND "${CMAKE_COMMAND}"
            "-DUE_BENCHMARK_DIR=${ue_allocation_data_dir}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/PrepareFixture.cmake"
        COMMAND "${CMAKE_COMMAND}" -E chdir
            "${ue_allocation_data_dir}"
            "$<TARGET_FILE:ue_allocation_benchmarks>"
        DEPENDS ue_allocation_benchmarks
        VERBATIM
        USES_TERMINAL
    )

    if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(ue_idle_benchmarks
            benchmarks/IdleBenchmarks.cpp
        )

        target_link_libraries(ue_idle_benchmarks PRIVATE
            ue::core Threads::Threads
        )

        ue_enable_warnings(ue_idle_benchmarks)

        set_target_properties(ue_idle_benchmarks PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )

        if(WIN32)
            target_compile_definitions(ue_idle_benchmarks PRIVATE
                WIN32_LEAN_AND_MEAN
                NOMINMAX
            )

            target_link_libraries(ue_idle_benchmarks PRIVATE Psapi)
        endif()

        add_custom_target(
            ue_run_idle_benchmarks
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" reference_idle
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" engine_inactive
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" standard_worker
            COMMAND "$<TARGET_FILE:ue_idle_benchmarks>" engine_worker
            DEPENDS ue_idle_benchmarks
            VERBATIM
            USES_TERMINAL
        )
    endif()

    if(UE_BUILD_APP AND (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
        add_executable(ue_process_benchmarks
            benchmarks/ProcessBenchmarks.cpp
        )

        ue_enable_warnings(ue_process_benchmarks)

        if(WIN32)
            target_compile_definitions(ue_process_benchmarks PRIVATE
                WIN32_LEAN_AND_MEAN
                NOMINMAX
            )

            target_link_libraries(ue_process_benchmarks PRIVATE Psapi)
        endif()

        set(ue_process_data_dir
            "${CMAKE_CURRENT_BINARY_DIR}/ue-process-benchmark-data"
        )

        add_custom_target(
            ue_run_process_benchmarks
            COMMAND "${CMAKE_COMMAND}"
                "-DUE_BENCHMARK_DIR=${ue_process_data_dir}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/PrepareFixture.cmake"
            COMMAND "$<TARGET_FILE:ue_process_benchmarks>"
                "$<TARGET_FILE:ue_app>"
                "${ue_process_data_dir}/ue-benchmark-fixture.bin"
            DEPENDS ue_process_benchmarks ue_app
            VERBATIM
            USES_TERMINAL
        )
    endif()
endif()
