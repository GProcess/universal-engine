#pragma once

#include <ue/isolation/Admission.hpp>
#include <ue/isolation/detail/LinuxPreparation.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <new>
#include <system_error>
#include <vector>

namespace ue::isolation
{
    inline constexpr SVersion LinuxNativeProfileV1{1, 0, 0};

    struct SLinuxNativeRequest
    {
        SVersion Version{};
        ESubjectTrust Trust = ESubjectTrust::Untrusted;
        std::vector<std::byte> Executable;
        SubjectIdentity ArtifactSha256{};
        std::uint64_t EnvironmentRevision = 0;
        std::uint64_t AddressSpaceBytes = 0;
        std::uint32_t CpuSeconds = 0;
        std::uint32_t SupervisionMilliseconds = 0;
    };

    enum class ELinuxNativePhase
    {
        Request,
        InitialAuthority,
        Preparation,
        Verification,
        FinalAuthority,
        FinalVerification,
        Start,
        Wait,
        Cleanup
    };

    struct SLinuxNativeFailure
    {
        ELinuxNativePhase Phase;
        std::error_code Error;
        bool SubjectMayHaveRun = false;
        std::error_code CleanupError{};
        const char* NativeCheck = nullptr;
    };

    struct SLinuxNativeReceipt
    {
        int ExitCode = 0;
        int Signal = 0;
        bool SupervisionExpired = false;
    };

    using LinuxNativeAuthorize = bool (*)(const SLinuxNativeRequest&, ELinuxNativePhase,
                                          void*) noexcept;

    struct SLinuxNativePolicy
    {
        LinuxNativeAuthorize Authorize = nullptr;
        LinuxNativeAuthorize Environment = nullptr;
        void* Context = nullptr;
    };

    namespace detail
    {
        [[nodiscard]] inline bool
        ValidLinuxNativeRequest(const SLinuxNativeRequest& request) noexcept
        {
            return SameVersion(request.Version, LinuxNativeProfileV1) &&
                   (request.Trust == ESubjectTrust::Trusted ||
                    request.Trust == ESubjectTrust::Untrusted) &&
                   !request.Executable.empty() &&
                   request.Executable.size() <= LinuxMaximumImageBytes &&
                   HasIdentity(request.ArtifactSha256) && request.EnvironmentRevision &&
                   request.AddressSpaceBytes && request.AddressSpaceBytes != UINT64_MAX &&
                   request.CpuSeconds &&
                   request.SupervisionMilliseconds;
        }

        [[nodiscard]] inline bool LinuxNativeAuthorized(const SLinuxNativeRequest& request,
                                                        SLinuxNativePolicy policy,
                                                        ELinuxNativePhase phase) noexcept
        {
            return policy.Authorize && policy.Environment &&
                   policy.Authorize(request, phase, policy.Context) &&
                   policy.Environment(request, phase, policy.Context);
        }

        [[nodiscard]] inline std::unexpected<SLinuxNativeFailure>
        LinuxNativeRefuse(ELinuxNativePhase phase, std::error_code error,
                          const char* check = nullptr) noexcept
        {
            return std::unexpected(SLinuxNativeFailure{phase, error, false, {}, check});
        }
    } // namespace detail

    // In-flight preparation increment: native launch remains impossible.
    [[nodiscard]] inline std::expected<SLinuxNativeReceipt, SLinuxNativeFailure>
    RunLinuxNative(const SLinuxNativeRequest& request, SLinuxNativePolicy policy) noexcept
    {
        using namespace detail;
        using enum ELinuxNativePhase;
        if (!ValidLinuxNativeRequest(request))
            return LinuxNativeRefuse(Request, std::make_error_code(std::errc::invalid_argument));
        try
        {
            const SLinuxNativeRequest snapshot{request};
            if (!LinuxNativeAuthorized(snapshot, policy, InitialAuthority))
                return LinuxNativeRefuse(InitialAuthority,
                                         std::make_error_code(std::errc::permission_denied));
#if defined(__linux__) && defined(__x86_64__)
            auto image = PrepareLinuxImage(snapshot.Executable, snapshot.ArtifactSha256);
            if (!image)
                return LinuxNativeRefuse(Preparation, image.error(), "image.sealed");
            auto child = PrepareLinuxChild(image->Get(), snapshot.AddressSpaceBytes,
                                           snapshot.CpuSeconds);
            if (!child)
                return std::unexpected(SLinuxNativeFailure{
                    Preparation, child.error().Error, false, child.error().CleanupError,
                    child.error().Check});
            const auto refuse = [&](ELinuxNativePhase phase, std::error_code error,
                                    const char* check)
            {
                const auto stopped = child->Stop();
                return std::unexpected(SLinuxNativeFailure{
                    phase, error, false, stopped ? std::error_code{} : stopped.error(), check});
            };
            const auto first = child->Verify();
            if (!first)
                return refuse(Verification, first.error(), "bootstrap.verify");
            if (!LinuxNativeAuthorized(snapshot, policy, FinalAuthority))
                return refuse(FinalAuthority, std::make_error_code(std::errc::permission_denied),
                              "authority.final");
            const auto pinned = VerifyLinuxImage(image->Get(), snapshot.Executable.size(),
                                                 snapshot.ArtifactSha256);
            if (!pinned)
                return refuse(FinalVerification, pinned.error(), "image.sealed");
            const auto verified = child->Verify();
            if (!verified)
                return refuse(FinalVerification, verified.error(), "bootstrap.verify");
            // Intentionally do not continue the kernel notification.
            return refuse(Start, std::make_error_code(std::errc::not_supported),
                          "sandbox.incomplete");
#else
            return LinuxNativeRefuse(Preparation, std::make_error_code(std::errc::not_supported),
                                     "sandbox.incomplete");
#endif
        }
        catch (const std::bad_alloc&)
        {
            return LinuxNativeRefuse(Preparation,
                                     std::make_error_code(std::errc::not_enough_memory));
        }
    }
} // namespace ue::isolation
