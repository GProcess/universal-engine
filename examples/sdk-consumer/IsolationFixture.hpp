#pragma once

#include <ue/isolation/Admission.hpp>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace isolation_fixture
{
    using namespace ue::isolation;

    enum class EScenario
    {
        Valid,
        CapabilityFailure,
        PrepareFailure,
        FirstVerifyFailure,
        FinalVerifyFailure,
        WrongRequest,
        WrongLimit,
        WrongAccess,
        WrongLaunchPlan,
        WrongTrust,
        MissingPreparation,
        MissingRevision,
        UnknownGuarantee,
        Unpinned,
        ChangedEnvironment,
        ChangedPreparation,
        FinalMissing
    };

    struct SFixture
    {
        EScenario Scenario = EScenario::Valid;
        SIsolationCapabilities Available{ProfileV1, RequiredV1, KnownResources};
        bool DenyInitial = false;
        bool DenyFinal = false;
        GuaranteeMask Missing = 0;
        unsigned int AuthorizationCalls = 0;
        unsigned int CapabilityCalls = 0;
        unsigned int PreparationCalls = 0;
        unsigned int VerificationCalls = 0;
        unsigned int CleanupCalls = 0;
    };

    [[nodiscard]] inline SIsolationRequest Request(std::uint64_t seed = 1) noexcept
    {
        SIsolationRequest request{};
        request.Subject.Artifact[0] = std::byte{1};
        request.Subject.LaunchPlan[0] = std::byte{2};
        for (std::size_t index = 0; index < 8; ++index)
        {
            request.Subject.LaunchPlan[index + 1] = static_cast<std::byte>(seed & 0xffU);
            seed >>= 8U;
        }
        request.Profile.Limits = {1024 * 1024, 1000, 2000, 1, 16, 0};
        return request;
    }

    inline bool Authorize(const SIsolationRequest&, EAdmissionPhase phase, void* context) noexcept
    {
        auto& fixture = *static_cast<SFixture*>(context);
        ++fixture.AuthorizationCalls;
        return phase == EAdmissionPhase::InitialAuthority ? !fixture.DenyInitial
                                                          : !fixture.DenyFinal;
    }

    class Preparation final
    {
    public:
        explicit Preparation(SFixture& fixture) noexcept : Fixture_(&fixture)
        {
        }

        Preparation(const Preparation&) = delete;
        Preparation& operator=(const Preparation&) = delete;

        Preparation(Preparation&& other) noexcept : Fixture_(std::exchange(other.Fixture_, nullptr))
        {
        }

        ~Preparation() noexcept
        {
            if (Fixture_)
            {
                ++Fixture_->CleanupCalls;
            }
        }

        [[nodiscard]] ue::TResult<SProtectionEvidence>
        Verify(const SIsolationRequest& request) noexcept
        {
            auto& fixture = *Fixture_;
            const bool final = ++fixture.VerificationCalls == 2;
            if ((!final && fixture.Scenario == EScenario::FirstVerifyFailure) ||
                (final && fixture.Scenario == EScenario::FinalVerifyFailure))
            {
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }
            SProtectionEvidence evidence{request, RequiredV1 & ~fixture.Missing, 1, 1, true};
            if (fixture.Scenario == EScenario::WrongRequest)
            {
                evidence.BoundRequest.Subject.Artifact[1] = std::byte{1};
            }
            if (fixture.Scenario == EScenario::WrongLimit)
            {
                ++evidence.BoundRequest.Profile.Limits.MemoryBytes;
            }
            if (fixture.Scenario == EScenario::WrongAccess)
            {
                evidence.BoundRequest.Profile.Access.Mediated ^= Mask(EResource::Network);
            }
            if (fixture.Scenario == EScenario::WrongLaunchPlan)
            {
                evidence.BoundRequest.Subject.LaunchPlan[1] ^= std::byte{1};
            }
            if (fixture.Scenario == EScenario::WrongTrust)
            {
                evidence.BoundRequest.Subject.Trust = ESubjectTrust::Trusted;
            }
            if (fixture.Scenario == EScenario::MissingPreparation)
            {
                evidence.PreparationIdentity = 0;
            }
            if (fixture.Scenario == EScenario::MissingRevision)
            {
                evidence.EnvironmentRevision = 0;
            }
            if (fixture.Scenario == EScenario::UnknownGuarantee)
            {
                evidence.Established |= 1U << 31;
            }
            if (fixture.Scenario == EScenario::Unpinned)
            {
                evidence.ExactPreparationPinned = false;
            }
            if (final && fixture.Scenario == EScenario::ChangedEnvironment)
            {
                ++evidence.EnvironmentRevision;
            }
            if (final && fixture.Scenario == EScenario::ChangedPreparation)
            {
                ++evidence.PreparationIdentity;
            }
            if (final && fixture.Scenario == EScenario::FinalMissing)
            {
                evidence.Established &= ~Mask(EGuarantee::PinnedLaunch);
            }
            return evidence;
        }

    private:
        SFixture* Fixture_;
    };

    class Backend final
    {
    public:
        explicit Backend(SFixture& fixture) noexcept : Fixture_(fixture)
        {
        }

        [[nodiscard]] ue::TResult<SIsolationCapabilities>
        Capabilities(const SIsolationRequest&) noexcept
        {
            ++Fixture_.CapabilityCalls;
            if (Fixture_.Scenario == EScenario::CapabilityFailure)
            {
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }
            return Fixture_.Available;
        }

        [[nodiscard]] ue::TResult<Preparation> Prepare(const SIsolationRequest&) noexcept
        {
            ++Fixture_.PreparationCalls;
            if (Fixture_.Scenario == EScenario::PrepareFailure)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
            return Preparation{Fixture_};
        }

    private:
        SFixture& Fixture_;
    };
} // namespace isolation_fixture
