#pragma once

#include "CompositionSession.hpp"

namespace ue::host
{
    struct SCompositionOutcome
    {
        SOutcome Status{ECode::Ok, EPhase::Complete};
        bool StructurallyValid = false;
        std::size_t CompletedInvocations = 0;
        std::size_t CompletedLeaves = 0;
        std::size_t CompletedIterations = 0;
        std::size_t ProducerCalls = 0;
        std::size_t EffectsEntered = 0;
        std::size_t EffectsCompleted = 0;
        std::array<std::size_t, MaximumExpansionDepth + 2> FailurePath{};
        std::size_t FailurePathSize = 0;
    };

    // Structural validation against declared inventory only: no load, admission,
    // permission grant or claim of current producer availability.
    [[nodiscard]] SCompositionOutcome ValidateComposition(const SProfile& profile,
                                                          const SCompositionPlan& plan,
                                                          std::size_t maxContributions) noexcept;

    // The caller supplies parsed, owned documents and one work deadline.
    // All live associations and scopes remain within one discovery visitor.
    [[nodiscard]] SCompositionOutcome
    ComposeRequest(Environment& environment, const SProfile& profile, const SCompositionPlan& plan,
                   const SCompositionRequest& request, SDeadline deadline,
                   EOutcomeSchema schema = EOutcomeSchema::Native) noexcept;
} // namespace ue::host
