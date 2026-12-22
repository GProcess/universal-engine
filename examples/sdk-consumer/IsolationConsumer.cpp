#include "IsolationFixture.hpp"

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <source_location>
#include <type_traits>

namespace
{
    using namespace ue::isolation;
    using namespace isolation_fixture;
    using enum EAdmissionReason;

    static_assert(!std::is_copy_constructible_v<isolation_fixture::Preparation>);
    static_assert(std::is_nothrow_move_constructible_v<isolation_fixture::Preparation>);
    static_assert(SIsolationRequest{}.Subject.Trust == ESubjectTrust::Untrusted);
    static_assert(SAccessPolicy{}.Mediated == 0);

    template <typename ValueType>
    void Check(const ValueType& value, std::source_location where = std::source_location::current())
    {
        if (!value)
        {
            std::cerr << "Isolation admission check failed at line " << where.line() << '\n';
            std::abort();
        }
    }

    void Refused(SFixture& fixture, const SIsolationRequest& request, EAdmissionPhase phase,
                 EAdmissionReason reason, unsigned int cleanup, GuaranteeMask missing = 0,
                 std::source_location where = std::source_location::current())
    {
        Backend backend{fixture};
        const auto result = SimulateAdmission(request, {&Authorize, &fixture}, backend);
        if (!result)
        {
            if (result.error().Phase != phase || result.error().Reason != reason)
            {
                std::cerr << "Expected phase: " << static_cast<int>(phase) << '\n';
                std::cerr << "Expected reason: " << static_cast<int>(reason) << '\n';
                std::cerr << "Actual phase: " << static_cast<int>(result.error().Phase) << '\n';
                std::cerr << "Actual reason: " << static_cast<int>(result.error().Reason) << '\n';
            }
        }
        else
        {
            std::cerr << "Unexpected simulated admission at line " << where.line() << '\n';
        }
        Check(!result && result.error().Phase == phase && result.error().Reason == reason, where);
        Check(result.error().Missing == missing, where);
        Check(fixture.CleanupCalls == cleanup, where);
    }

    void Requests()
    {
        SFixture fixture;
        Refused(fixture, {}, EAdmissionPhase::Request, InvalidRequest, 0);
        auto request = isolation_fixture::Request();
        request.Profile.Version.Major = 2;
        Refused(fixture, request, EAdmissionPhase::Request, UnsupportedProfile, 0);
        request = isolation_fixture::Request();
        request.Subject.Trust = static_cast<ESubjectTrust>(255);
        Refused(fixture, request, EAdmissionPhase::Request, InvalidRequest, 0);
        request = isolation_fixture::Request();
        request.Subject.LaunchPlan.fill(std::byte{0});
        Check(request.Subject.LaunchPlan == SubjectIdentity{});
        Refused(fixture, request, EAdmissionPhase::Request, InvalidRequest, 0);
        request = isolation_fixture::Request();
        request.Profile.Access.Mediated = 1U << 31;
        Refused(fixture, request, EAdmissionPhase::Request, InvalidRequest, 0);
        request = isolation_fixture::Request();
        request.Profile.Required |= 1U << 31;
        Refused(fixture, request, EAdmissionPhase::Request, InvalidRequest, 0);
        request = isolation_fixture::Request();
        request.Profile.Limits.CpuTimeMilliseconds = 0;
        Refused(fixture, request, EAdmissionPhase::Request, InvalidRequest, 0);
        Check(fixture.AuthorizationCalls == 0 && fixture.CapabilityCalls == 0);
        for (GuaranteeMask bit = 1; bit <= RequiredV1; bit <<= 1)
        {
            request = isolation_fixture::Request();
            request.Profile.Required &= ~bit;
            Refused(fixture, request, EAdmissionPhase::Request, MissingGuarantees, 0, bit);
            request.Subject.Trust = ESubjectTrust::Trusted;
            Refused(fixture, request, EAdmissionPhase::Request, MissingGuarantees, 0, bit);
        }
    }

    void Identities()
    {
        const auto valid = isolation_fixture::Request();
        SFixture fixture;
        // Construct independently with one missing identity and otherwise
        // identical request data. Neither missing identity may reach authority.
        const SIsolationSubject noArtifact{valid.Subject.Trust, {}, valid.Subject.LaunchPlan};
        const SIsolationSubject noPlan{valid.Subject.Trust, valid.Subject.Artifact, {}};
        Refused(fixture, {noArtifact, valid.Profile}, EAdmissionPhase::Request, InvalidRequest, 0);
        Refused(fixture, {noPlan, valid.Profile}, EAdmissionPhase::Request, InvalidRequest, 0);
        Check(fixture.AuthorizationCalls == 0 && fixture.CapabilityCalls == 0);

        SubjectIdentity identity{};
        Check(!ue::isolation::detail::HasIdentity(identity));
        for (std::size_t index = 0; index < identity.size(); ++index)
        {
            identity.fill(std::byte{0});
            identity[index] = std::byte{0x80};
            Check(ue::isolation::detail::HasIdentity(identity));
            const SIsolationSubject subject{valid.Subject.Trust, identity, identity};
            const SIsolationRequest request{subject, valid.Profile};
            SFixture accepted;
            Backend backend{accepted};
            const auto result = SimulateAdmission(request, {&Authorize, &accepted}, backend);
            Check(result && result->Evidence.BoundRequest == request);
            Check(accepted.AuthorizationCalls == 2 && accepted.CleanupCalls == 1);
        }
    }

    void CapabilitiesAndAuthority()
    {
        const auto request = isolation_fixture::Request();
        SFixture fixture;
        Backend backend{fixture};
        const auto denied = SimulateAdmission(request, {}, backend);
        Check(!denied && denied.error().Phase == EAdmissionPhase::InitialAuthority);
        fixture.DenyInitial = true;
        Refused(fixture, request, EAdmissionPhase::InitialAuthority, AuthorityDenied, 0);
        Check(fixture.CapabilityCalls == 0);
        fixture = {};
        fixture.Scenario = EScenario::CapabilityFailure;
        Refused(fixture, request, EAdmissionPhase::Capability, BackendFailure, 0);
        fixture = {};
        fixture.Available.Version = {1, 1, 0};
        Refused(fixture, request, EAdmissionPhase::Capability, UnsupportedProfile, 0);
        fixture = {};
        fixture.Available.Supported |= 1U << 31;
        Refused(fixture, request, EAdmissionPhase::Capability, UnsupportedProfile, 0);
        fixture = {};
        fixture.Available.SupportedMediation |= 1U << 31;
        Refused(fixture, request, EAdmissionPhase::Capability, UnsupportedProfile, 0);
        for (GuaranteeMask bit = 1; bit <= RequiredV1; bit <<= 1)
        {
            fixture = {};
            fixture.Available.Supported &= ~bit;
            Refused(fixture, request, EAdmissionPhase::Capability, MissingGuarantees, 0, bit);
            Check(fixture.PreparationCalls == 0);
            fixture = {};
            fixture.Missing = bit;
            Refused(fixture, request, EAdmissionPhase::Verification, MissingGuarantees, 1, bit);
        }
        auto mediated = request;
        mediated.Profile.Access.Mediated = Mask(EResource::Filesystem);
        fixture = {};
        fixture.Available.SupportedMediation = 0;
        Refused(fixture, mediated, EAdmissionPhase::Capability, UnsupportedMediation, 0);
        fixture = {};
        fixture.DenyFinal = true;
        Refused(fixture, request, EAdmissionPhase::FinalAuthority, AuthorityDenied, 1);
        Check(fixture.VerificationCalls == 1 && fixture.AuthorizationCalls == 2);
    }

    void RejectMismatch(const SIsolationRequest& request, EScenario scenario)
    {
        SFixture fixture;
        fixture.Scenario = scenario;
        Refused(fixture, request, EAdmissionPhase::Verification, EvidenceMismatch, 1);
        Check(fixture.VerificationCalls == 1 && fixture.AuthorizationCalls == 1);
    }

    void Evidence()
    {
        const auto request = isolation_fixture::Request();
        SFixture fixture;
        fixture.Scenario = EScenario::PrepareFailure;
        Refused(fixture, request, EAdmissionPhase::Preparation, BackendFailure, 0);
        constexpr auto First = EScenario::FirstVerifyFailure;
        constexpr auto Wrong = EScenario::WrongRequest;
        constexpr auto Unpinned = EScenario::Unpinned;
        for (const auto scenario : {First, Wrong, Unpinned})
        {
            fixture = {};
            fixture.Scenario = scenario;
            const auto reason = scenario == First ? BackendFailure : EvidenceMismatch;
            Refused(fixture, request, EAdmissionPhase::Verification, reason, 1);
            Check(fixture.AuthorizationCalls == 1);
        }
        RejectMismatch(request, EScenario::WrongLimit);
        RejectMismatch(request, EScenario::WrongAccess);
        RejectMismatch(request, EScenario::WrongLaunchPlan);
        RejectMismatch(request, EScenario::WrongTrust);
        RejectMismatch(request, EScenario::MissingPreparation);
        RejectMismatch(request, EScenario::MissingRevision);
        RejectMismatch(request, EScenario::UnknownGuarantee);
        fixture = {};
        fixture.Scenario = EScenario::FinalVerifyFailure;
        Refused(fixture, request, EAdmissionPhase::FinalVerification, BackendFailure, 1);
        for (const auto scenario : {EScenario::ChangedEnvironment, EScenario::ChangedPreparation})
        {
            fixture = {};
            fixture.Scenario = scenario;
            Refused(fixture, request, EAdmissionPhase::FinalVerification, ChangedPreparation, 1);
        }
        fixture = {};
        fixture.Scenario = EScenario::FinalMissing;
        Refused(fixture, request, EAdmissionPhase::FinalVerification, MissingGuarantees, 1,
                Mask(EGuarantee::PinnedLaunch));
        fixture = {};
        Backend backend{fixture};
        auto mediated = request;
        mediated.Profile.Access.Mediated = KnownResources;
        const auto result = SimulateAdmission(mediated, {&Authorize, &fixture}, backend);
        Check(result && result->Evidence.BoundRequest == mediated);
        Check(result->Evidence.Established == RequiredV1);
        Check(fixture.AuthorizationCalls == 2 && fixture.CapabilityCalls == 1 &&
              fixture.PreparationCalls == 1 && fixture.VerificationCalls == 2 &&
              fixture.CleanupCalls == 1);
        fixture = {};
        mediated.Subject.Trust = ESubjectTrust::Trusted;
        Check(SimulateAdmission(mediated, {&Authorize, &fixture}, backend));
        Check(fixture.CleanupCalls == 1);
    }
} // namespace

int main()
{
    Requests();
    Identities();
    CapabilitiesAndAuthority();
    Evidence();
    std::cout << "Isolation admission simulation: OK\n";
}
