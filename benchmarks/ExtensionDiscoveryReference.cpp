#include <ue/extension/Trust.hpp>

namespace ue::benchmarks
{
    // Same discovery operation, manual independent evidence and policy checks.
    bool ReferenceDiscovery(std::string_view declaration, const extension::SHostEvidence& evidence,
                            extension::STrustPolicy policy, extension::ETrustDecision expected,
                            extension::ETrustReason reason) noexcept
    {
        using namespace extension;
        auto candidate = DiscoverExtension(declaration);
        if (!candidate)
        {
            return false;
        }

        const auto& actual = *candidate;
        const auto* observed = evidence.ObservedMetadata;
        ETrustDecision decision = ETrustDecision::Undetermined;
        ETrustReason actualReason = ETrustReason::MissingEvidence;

        if (observed != nullptr && !evidence.ObservedSha256.empty())
        {
            const auto left = actual.Version();
            const auto right = observed->Version();
            const bool same = observed->HasValue() && actual.Schema() == observed->Schema() &&
                              actual.Id() == observed->Id() && left.Major == right.Major &&
                              left.Minor == right.Minor && left.Patch == right.Patch &&
                              std::ranges::equal(actual.AbiVersions(), observed->AbiVersions()) &&
                              actual.DeclaredSha256() == observed->DeclaredSha256();
            if (!same)
            {
                decision = ETrustDecision::Denied;
                actualReason = ETrustReason::MetadataMismatch;
            }
            else if (!IsSha256Hex(evidence.ObservedSha256) ||
                     evidence.ObservedSha256 != actual.DeclaredSha256())
            {
                decision = ETrustDecision::Denied;
                actualReason = ETrustReason::ArtifactMismatch;
            }
            else if (policy.Evaluate == nullptr)
            {
                actualReason = ETrustReason::MissingPolicy;
            }
            else
            {
                decision = policy.Evaluate(actual, evidence, policy.Context);
                actualReason = ETrustReason::PolicyDecision;
                if (decision != ETrustDecision::Approved && decision != ETrustDecision::Denied &&
                    decision != ETrustDecision::Undetermined)
                {
                    decision = ETrustDecision::Undetermined;
                    actualReason = ETrustReason::InvalidPolicyDecision;
                }
            }
        }

        return actual.HasValue() && actual.Id().Text() == "demo.native_extension_benchmark" &&
               decision == expected && actualReason == reason;
    }

    extension::ETrustDecision ApproveDiscovery(const extension::ExtensionMetadata&,
                                                 const extension::SHostEvidence&, void*) noexcept
    {
        return extension::ETrustDecision::Approved;
    }
} // namespace ue::benchmarks
