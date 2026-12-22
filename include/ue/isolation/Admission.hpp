#pragma once

#include <ue/Version.hpp>
#include <ue/foundation/Result.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <system_error>
#include <type_traits>
#include <utility>

namespace ue::isolation
{
    enum class ESubjectTrust : std::uint8_t
    {
        Untrusted,
        Trusted
    };

    using GuaranteeMask = std::uint32_t;

    enum class EGuarantee : GuaranteeMask
    {
        PreExecution = 1U << 0,
        PinnedLaunch = 1U << 1,
        RestrictedPrivileges = 1U << 2,
        RestrictedResources = 1U << 3,
        ControlledInheritance = 1U << 4,
        ControlledEnvironment = 1U << 5,
        EnforcedLimits = 1U << 6,
        DescendantContainment = 1U << 7
    };

    [[nodiscard]] constexpr GuaranteeMask Mask(EGuarantee guarantee) noexcept
    {
        return static_cast<GuaranteeMask>(guarantee);
    }

    inline constexpr GuaranteeMask RequiredV1 =
        Mask(EGuarantee::PreExecution) | Mask(EGuarantee::PinnedLaunch) |
        Mask(EGuarantee::RestrictedPrivileges) | Mask(EGuarantee::RestrictedResources) |
        Mask(EGuarantee::ControlledInheritance) | Mask(EGuarantee::ControlledEnvironment) |
        Mask(EGuarantee::EnforcedLimits) | Mask(EGuarantee::DescendantContainment);

    inline constexpr SVersion ProfileV1{1, 0, 0};

    [[nodiscard]] constexpr bool SameVersion(SVersion left, SVersion right) noexcept
    {
        return left.Major == right.Major && left.Minor == right.Minor && left.Patch == right.Patch;
    }

    using ResourceMask = std::uint32_t;

    enum class EResource : ResourceMask
    {
        Filesystem = 1U << 0,
        Network = 1U << 1,
        Process = 1U << 2,
        Device = 1U << 3,
        Ipc = 1U << 4
    };

    [[nodiscard]] constexpr ResourceMask Mask(EResource resource) noexcept
    {
        return static_cast<ResourceMask>(resource);
    }

    inline constexpr ResourceMask KnownResources =
        Mask(EResource::Filesystem) | Mask(EResource::Network) | Mask(EResource::Process) |
        Mask(EResource::Device) | Mask(EResource::Ipc);

    struct SAccessPolicy
    {
        // Unlisted categories are denied. Listed categories may request
        // host mediation, not direct access or an implicit authority grant.
        ResourceMask Mediated = 0;
        bool operator==(const SAccessPolicy&) const = default;
    };

    struct SResourceLimits
    {
        std::uint64_t MemoryBytes = 0;
        std::uint64_t CpuTimeMilliseconds = 0;
        std::uint64_t WallTimeMilliseconds = 0;
        std::uint32_t ProcessCount = 0;
        std::uint32_t OpenResources = 0;
        std::uint64_t WritableStorageBytes = 0;
        bool operator==(const SResourceLimits&) const = default;
    };

    struct SProtectionProfile
    {
        SVersion Version = ProfileV1;
        GuaranteeMask Required = RequiredV1;
        SAccessPolicy Access;
        SResourceLimits Limits;

        [[nodiscard]] constexpr bool operator==(const SProtectionProfile& other) const noexcept
        {
            return SameVersion(Version, other.Version) && Required == other.Required &&
                   Access == other.Access && Limits == other.Limits;
        }
    };

    // Host-established identities of the exact artifact and complete launch
    // plan. These opaque values are not proof of integrity or native handles.
    using SubjectIdentity = std::array<std::byte, 32>;

    struct SIsolationSubject
    {
        ESubjectTrust Trust = ESubjectTrust::Untrusted;
        SubjectIdentity Artifact{};
        SubjectIdentity LaunchPlan{};
        bool operator==(const SIsolationSubject&) const = default;
    };

    struct SIsolationRequest
    {
        SIsolationSubject Subject;
        SProtectionProfile Profile;
        bool operator==(const SIsolationRequest&) const = default;
    };

    struct SIsolationCapabilities
    {
        SVersion Version{};
        GuaranteeMask Supported = 0;
        ResourceMask SupportedMediation = 0;
    };

    struct SProtectionEvidence
    {
        SIsolationRequest BoundRequest;
        GuaranteeMask Established = 0;
        std::uint64_t PreparationIdentity = 0;
        std::uint64_t EnvironmentRevision = 0;
        bool ExactPreparationPinned = false;
        bool operator==(const SProtectionEvidence&) const = default;
    };

    enum class EAdmissionPhase
    {
        Request,
        InitialAuthority,
        Capability,
        Preparation,
        Verification,
        FinalAuthority,
        FinalVerification
    };

    enum class EAdmissionReason
    {
        InvalidRequest,
        UnsupportedProfile,
        MissingGuarantees,
        UnsupportedMediation,
        AuthorityDenied,
        BackendFailure,
        EvidenceMismatch,
        ChangedPreparation
    };

    struct SAdmissionFailure
    {
        EAdmissionPhase Phase;
        EAdmissionReason Reason;
        GuaranteeMask Missing = 0;
        std::error_code Error{};
    };

    // This is a diagnostic receipt, never a launch capability.
    struct SSimulatedAdmission
    {
        SProtectionEvidence Evidence;
    };

    using IsolationAuthorize = bool (*)(const SIsolationRequest&, EAdmissionPhase, void*) noexcept;

    struct SIsolationPolicy
    {
        IsolationAuthorize Authorize = nullptr;
        void* Context = nullptr;
    };

    namespace detail
    {
        [[nodiscard]] constexpr bool HasIdentity(const SubjectIdentity& identity) noexcept
        {
            // Reduce the complete fixed-width identity, without treating
            // object padding or a partial prefix as identity bytes.
            unsigned int bits = 0;
            for (const auto byte : identity)
            {
                bits |= std::to_integer<unsigned int>(byte);
            }
            return bits != 0;
        }

        [[nodiscard]] constexpr bool ValidLimits(const SResourceLimits& limits) noexcept
        {
            return limits.MemoryBytes && limits.CpuTimeMilliseconds &&
                   limits.WallTimeMilliseconds && limits.ProcessCount && limits.OpenResources;
        }

        [[nodiscard]] inline std::unexpected<SAdmissionFailure>
        Refuse(EAdmissionPhase phase, EAdmissionReason reason, GuaranteeMask missing = 0,
               std::error_code error = {}) noexcept
        {
            return std::unexpected(SAdmissionFailure{phase, reason, missing, error});
        }

        [[nodiscard]] inline std::expected<void, SAdmissionFailure>
        Validate(const SIsolationRequest& request) noexcept
        {
            const auto& subject = request.Subject;
            const auto& profile = request.Profile;
            if (!SameVersion(profile.Version, ProfileV1))
            {
                return Refuse(EAdmissionPhase::Request, EAdmissionReason::UnsupportedProfile);
            }
            if ((subject.Trust != ESubjectTrust::Trusted &&
                 subject.Trust != ESubjectTrust::Untrusted) ||
                (profile.Required & ~RequiredV1) || (profile.Access.Mediated & ~KnownResources) ||
                !ValidLimits(profile.Limits))
            {
                return Refuse(EAdmissionPhase::Request, EAdmissionReason::InvalidRequest);
            }
            if (!HasIdentity(subject.Artifact) || !HasIdentity(subject.LaunchPlan))
            {
                return Refuse(EAdmissionPhase::Request, EAdmissionReason::InvalidRequest);
            }
            const auto missing = RequiredV1 & ~profile.Required;
            if (missing)
            {
                return Refuse(EAdmissionPhase::Request, EAdmissionReason::MissingGuarantees,
                              missing);
            }
            return {};
        }

        [[nodiscard]] inline std::expected<void, SAdmissionFailure>
        CheckEvidence(const SIsolationRequest& request, const SProtectionEvidence& evidence,
                      EAdmissionPhase phase) noexcept
        {
            if (!(request == evidence.BoundRequest) || !evidence.PreparationIdentity ||
                !evidence.EnvironmentRevision || !evidence.ExactPreparationPinned ||
                (evidence.Established & ~RequiredV1))
            {
                return Refuse(phase, EAdmissionReason::EvidenceMismatch);
            }
            const auto missing = request.Profile.Required & ~evidence.Established;
            if (missing)
            {
                return Refuse(phase, EAdmissionReason::MissingGuarantees, missing);
            }
            return {};
        }
    } // namespace detail

    // Backend is an explicitly simulated fixture: Capabilities(request)
    // returns TResult<SIsolationCapabilities>, Prepare(request) returns
    // TResult<owning move-only preparation>, and preparation.Verify(request)
    // returns TResult<SProtectionEvidence>. All operations and destruction
    // are noexcept; preparation cleanup must run on every return path.
    // The request is a value snapshot and no launch callback is accepted.
    template <typename BackendType>
    [[nodiscard]] std::expected<SSimulatedAdmission, SAdmissionFailure>
    SimulateAdmission(SIsolationRequest request, SIsolationPolicy policy,
                      BackendType& backend) noexcept
    {
        using enum EAdmissionPhase;
        using enum EAdmissionReason;
        static_assert(noexcept(backend.Capabilities(std::as_const(request))));
        static_assert(noexcept(backend.Prepare(std::as_const(request))));
        if (const auto valid = detail::Validate(request); !valid)
        {
            return std::unexpected(valid.error());
        }
        if (!policy.Authorize || !policy.Authorize(request, InitialAuthority, policy.Context))
        {
            return detail::Refuse(InitialAuthority, AuthorityDenied);
        }
        const auto capabilities = backend.Capabilities(std::as_const(request));
        if (!capabilities)
        {
            return detail::Refuse(Capability, BackendFailure, 0, capabilities.error());
        }
        if (!SameVersion(capabilities->Version, request.Profile.Version))
        {
            return detail::Refuse(Capability, UnsupportedProfile);
        }
        const auto missing = request.Profile.Required & ~capabilities->Supported;
        if (missing)
        {
            return detail::Refuse(Capability, MissingGuarantees, missing);
        }
        if (request.Profile.Access.Mediated & ~capabilities->SupportedMediation)
        {
            return detail::Refuse(Capability, UnsupportedMediation);
        }
        if ((capabilities->Supported & ~RequiredV1) ||
            (capabilities->SupportedMediation & ~KnownResources))
        {
            return detail::Refuse(Capability, UnsupportedProfile);
        }
        auto prepared = backend.Prepare(std::as_const(request));
        using PreparationType = typename decltype(prepared)::value_type;
        static_assert(!std::is_copy_constructible_v<PreparationType>);
        static_assert(std::is_nothrow_move_constructible_v<PreparationType>);
        static_assert(std::is_nothrow_destructible_v<PreparationType>);
        static_assert(noexcept(prepared->Verify(std::as_const(request))));
        if (!prepared)
        {
            return detail::Refuse(Preparation, BackendFailure, 0, prepared.error());
        }
        const auto initial = prepared->Verify(std::as_const(request));
        if (!initial)
        {
            return detail::Refuse(Verification, BackendFailure, 0, initial.error());
        }
        if (const auto checked = detail::CheckEvidence(request, *initial, Verification); !checked)
        {
            return std::unexpected(checked.error());
        }
        if (!policy.Authorize(request, FinalAuthority, policy.Context))
        {
            return detail::Refuse(FinalAuthority, AuthorityDenied);
        }
        const auto final = prepared->Verify(std::as_const(request));
        if (!final)
        {
            return detail::Refuse(FinalVerification, BackendFailure, 0, final.error());
        }
        if (const auto checked = detail::CheckEvidence(request, *final, FinalVerification);
            !checked)
        {
            return std::unexpected(checked.error());
        }
        if (!(*initial == *final))
        {
            return detail::Refuse(FinalVerification, ChangedPreparation);
        }
        return SSimulatedAdmission{*final};
    }
} // namespace ue::isolation
