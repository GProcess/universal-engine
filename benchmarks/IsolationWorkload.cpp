#include "IsolationWorkload.hpp"

#include "IsolationFixture.hpp"

namespace ue::benchmarks::isolation_workload
{
    namespace
    {
        using namespace isolation_fixture;
        using namespace ue::isolation;

        bool Complete(const SFixture& fixture) noexcept
        {
            return fixture.AuthorizationCalls == 2 && fixture.CapabilityCalls == 1 &&
                   fixture.PreparationCalls == 1 && fixture.VerificationCalls == 2 &&
                   fixture.CleanupCalls == 1;
        }

        // Independent specialized composition for the exact valid fixture.
        // Check the same request, proof and sequencing; not a generic
        // alternative with all structured refusal diagnostics.
        bool Direct(const SIsolationRequest& request, SFixture& fixture,
                    Backend& backend) noexcept
        {
            if (request.Subject.Trust != ESubjectTrust::Untrusted ||
                !(request.Profile == isolation_fixture::Request().Profile) ||
                request.Subject.Artifact[0] != std::byte{1} ||
                request.Subject.LaunchPlan[0] != std::byte{2} ||
                !Authorize(request, EAdmissionPhase::InitialAuthority, &fixture))
            {
                return false;
            }
            const auto capabilities = backend.Capabilities(request);
            if (!capabilities || !SameVersion(capabilities->Version, ProfileV1) ||
                capabilities->Supported != RequiredV1 ||
                capabilities->SupportedMediation != KnownResources)
            {
                return false;
            }
            auto preparation = backend.Prepare(request);
            if (!preparation)
            {
                return false;
            }
            const SProtectionEvidence expected{request, RequiredV1, 1, 1, true};
            const auto first = preparation->Verify(request);
            if (!first || !(*first == expected) ||
                !Authorize(request, EAdmissionPhase::FinalAuthority, &fixture))
            {
                return false;
            }
            const auto final = preparation->Verify(request);
            return final && *final == expected;
        }
    } // namespace

    bool ReferenceAdmission(std::uint64_t seed) noexcept
    {
        const auto request = Request(seed);
        SFixture fixture;
        Backend backend{fixture};
        return Direct(request, fixture, backend) && Complete(fixture);
    }

    bool EngineAdmission(std::uint64_t seed) noexcept
    {
        const auto request = Request(seed);
        SFixture fixture;
        Backend backend{fixture};
        const auto result = SimulateAdmission(request, {&Authorize, &fixture}, backend);
        const SProtectionEvidence expected{request, RequiredV1, 1, 1, true};
        return result && result->Evidence == expected && Complete(fixture);
    }
} // namespace ue::benchmarks::isolation_workload
