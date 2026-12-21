#pragma once

#include <ue/extension/Metadata.hpp>

#include <string_view>
#include <utility>

namespace ue::extension
{
    enum class ETrustDecision
    {
        Approved,
        Denied,
        Undetermined
    };

    enum class ETrustReason
    {
        PolicyDecision,
        InvalidCandidate,
        MissingEvidence,
        MetadataMismatch,
        ArtifactMismatch,
        MissingPolicy,
        InvalidPolicyDecision
    };

    // Supplied by trusted host code, not inferred from a declaration.
    // The host is responsible for independently establishing the observations.
    // Both views must remain valid and unchanged throughout evaluation.
    struct SHostEvidence
    {
        const ExtensionMetadata* ObservedMetadata = nullptr;
        std::string_view ObservedSha256;
    };

    using TrustPolicyOperation = ETrustDecision (*)(const ExtensionMetadata&,
                                                    const SHostEvidence&, void*) noexcept;

    struct STrustPolicy
    {
        TrustPolicyOperation Evaluate = nullptr;
        void* Context = nullptr;
    };

    // An owned, exact candidate snapshot with the policy outcome. Not a loader
    // permit, a cryptographic proof, an authority grant or a confinement token.
    class TrustAssessment final
    {
    public:
        TrustAssessment(const TrustAssessment&) = delete;
        TrustAssessment& operator=(const TrustAssessment&) = delete;
        TrustAssessment(TrustAssessment&&) noexcept = default;
        TrustAssessment& operator=(TrustAssessment&&) noexcept = default;

        [[nodiscard]] static TrustAssessment Evaluate(ExtensionMetadata candidate,
                                                       const SHostEvidence& evidence,
                                                       STrustPolicy policy = {}) noexcept
        {
            using enum ETrustDecision;
            using enum ETrustReason;

            if (!candidate.HasValue())
            {
                return {std::move(candidate), Undetermined, InvalidCandidate};
            }
            if (evidence.ObservedMetadata == nullptr || evidence.ObservedSha256.empty())
            {
                return {std::move(candidate), Undetermined, MissingEvidence};
            }
            if (!candidate.Matches(*evidence.ObservedMetadata))
            {
                return {std::move(candidate), Denied, MetadataMismatch};
            }
            if (!IsSha256Hex(evidence.ObservedSha256) ||
                evidence.ObservedSha256 != candidate.DeclaredSha256())
            {
                return {std::move(candidate), Denied, ArtifactMismatch};
            }
            if (policy.Evaluate == nullptr)
            {
                return {std::move(candidate), Undetermined, MissingPolicy};
            }

            const auto decision = policy.Evaluate(candidate, evidence, policy.Context);
            switch (decision)
            {
            case Approved:
            case Denied:
            case Undetermined:
                return {std::move(candidate), decision, PolicyDecision};
            }
            return {std::move(candidate), Undetermined, InvalidPolicyDecision};
        }

        [[nodiscard]] const ExtensionMetadata& Candidate() const& noexcept
        {
            return Candidate_;
        }
        const ExtensionMetadata& Candidate() const&& = delete;

        [[nodiscard]] ETrustDecision Decision() const noexcept
        {
            return Candidate_.HasValue() ? Decision_ : ETrustDecision::Undetermined;
        }

        [[nodiscard]] ETrustReason Reason() const noexcept
        {
            return Candidate_.HasValue() ? Reason_ : ETrustReason::InvalidCandidate;
        }

        [[nodiscard]] bool IsApproved() const noexcept
        {
            return Decision() == ETrustDecision::Approved;
        }

    private:
        TrustAssessment(ExtensionMetadata candidate, ETrustDecision decision,
                        ETrustReason reason) noexcept
            : Candidate_(std::move(candidate)), Decision_(decision), Reason_(reason)
        {
        }

        ExtensionMetadata Candidate_;
        ETrustDecision Decision_;
        ETrustReason Reason_;
    };
} // namespace ue::extension
