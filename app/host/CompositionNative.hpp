#pragma once

#include "CompositionSession.hpp"

namespace ue::host
{
    struct SCompositionOutcome
    {
        SOutcome Status{ECode::Ok, EPhase::Complete};
        std::size_t CompletedInvocations = 0;
        std::size_t ProducerCalls = 0;
        std::size_t EffectsEntered = 0;
        std::size_t EffectsCompleted = 0;
        std::array<std::size_t, MaximumExpansionDepth + 2> FailurePath{};
        std::size_t FailurePathSize = 0;
    };

    // The caller supplies parsed, owned documents and one work deadline.
    // All live associations and scopes remain within one discovery visitor.
    [[nodiscard]] SCompositionOutcome
    ComposeRequest(Environment& environment, const SProfile& profile, const SCompositionPlan& plan,
                   const SCompositionRequest& request, SDeadline deadline) noexcept;
} // namespace ue::host
