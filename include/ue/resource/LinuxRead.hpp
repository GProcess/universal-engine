#pragma once

#include <ue/isolation/LinuxNative.hpp>
#include <ue/resource/ReadSession.hpp>

#include <algorithm>
#include <chrono>
#include <optional>

namespace ue::resource
{
    // Distinct profile: no conversion or automatic fallback from a closed profile.
    inline constexpr SVersion LinuxReadProfileV1{1, 0, 0};

    struct SLinuxReadRequest
    {
        SVersion Version{};
        isolation::SLinuxNativeRequest Native;
        std::uint64_t Session = 0;
        std::uint64_t Resource = 0;
        SReadLimits Limits;
        // Exact host-planned exchange count for this initial profile.
        std::uint32_t Exchanges = 0;
    };

    using LinuxReadAuthorize = bool (*)(const SLinuxReadRequest&,
                                        const authority::ProtectedOperation&,
                                        isolation::ELinuxNativePhase, void*) noexcept;

    struct SLinuxReadPolicy
    {
        LinuxReadAuthorize Authorize = nullptr;
        LinuxReadAuthorize Environment = nullptr;
        void* Context = nullptr;
    };

    struct SLinuxReadReceipt
    {
        isolation::SLinuxNativeReceipt Native;
        SReadUsage Usage;
    };

    struct SLinuxReadFailure
    {
        isolation::SLinuxNativeFailure Native;
        SReadUsage Usage{};
        std::optional<SReadFailure> Read;
    };

    namespace detail
    {
        [[nodiscard]] inline bool ValidLinuxRead(const SLinuxReadRequest& request) noexcept
        {
            return isolation::SameVersion(request.Version, LinuxReadProfileV1) &&
                   isolation::detail::ValidLinuxNativeRequest(request.Native) && request.Session &&
                   request.Resource && request.Exchanges &&
                   request.Exchanges <= request.Limits.Requests &&
                   request.Exchanges <= request.Limits.TotalBytes && request.Limits.PerRequest &&
                   request.Limits.PerRequest <= MaximumReadBytes &&
                   request.Limits.PerRequest <= request.Limits.TotalBytes &&
                   !execution::IsExpired(request.Limits.Deadline, execution::MonotonicClock::now());
        }

        [[nodiscard]] inline bool
        LinuxReadAuthorized(const SLinuxReadRequest& request,
                            const authority::ProtectedOperation& operation, SLinuxReadPolicy policy,
                            isolation::ELinuxNativePhase phase) noexcept
        {
            return policy.Authorize && policy.Environment &&
                   policy.Authorize(request, operation, phase, policy.Context) &&
                   policy.Environment(request, operation, phase, policy.Context);
        }

        [[nodiscard]] inline std::unexpected<SLinuxReadFailure>
        LinuxReadRefuse(isolation::ELinuxNativePhase phase, std::error_code error,
                        const char* check = nullptr) noexcept
        {
            return std::unexpected(
                SLinuxReadFailure{{phase, error, false, {}, check}, {}, std::nullopt});
        }

        // Only the synchronous protected invocation can supply effect access.
        // The host chooses the exact file association and session labels.
        [[nodiscard]] inline std::expected<SLinuxReadReceipt, SLinuxReadFailure>
        RunLinuxReadSnapshot(const SLinuxReadRequest& snapshot, SLinuxReadPolicy policy,
                             std::reference_wrapper<const authority::ProtectedOperation> operation,
                             invocation::ProtectedEffectAccess& access) noexcept
        {
            using isolation::ELinuxNativePhase;
            using enum ELinuxNativePhase;
            if (!ValidLinuxRead(snapshot))
                return LinuxReadRefuse(Request, std::make_error_code(std::errc::invalid_argument));
            try
            {
                if (!LinuxReadAuthorized(snapshot, operation.get(), policy, InitialAuthority))
                    return LinuxReadRefuse(InitialAuthority,
                                           std::make_error_code(std::errc::permission_denied));
#if defined(__linux__) && defined(__x86_64__)
                auto image = isolation::detail::PrepareLinuxImage(snapshot.Native.Executable,
                                                                  snapshot.Native.ArtifactSha256);
                if (!image)
                    return LinuxReadRefuse(Preparation, image.error(), "image.sealed");
                auto endpoints = boundary::LocalEndpoint::CreatePair();
                if (!endpoints)
                    return LinuxReadRefuse(Preparation, endpoints.error(), "mediation.channel");
                auto child = isolation::detail::PrepareLinuxChild(
                    image->Get(), snapshot.Native.AddressSpaceBytes, snapshot.Native.CpuSeconds,
                    (*endpoints)[1].Native());
                (*endpoints)[1].Close();
                if (!child)
                    return std::unexpected(
                        SLinuxReadFailure{{Preparation, child.error().Error, false,
                                           child.error().CleanupError, child.error().Check},
                                          {},
                                          std::nullopt});
                bool attempted = false;
                const auto deadline = std::min(
                    snapshot.Limits.Deadline,
                    execution::MonotonicClock::now() +
                        std::chrono::milliseconds{snapshot.Native.SupervisionMilliseconds});
                auto limits = snapshot.Limits;
                limits.Deadline = deadline;
                ReadSession session{std::move((*endpoints)[0]), snapshot.Session, snapshot.Resource,
                                    limits, operation};
                const auto refuse = [&](ELinuxNativePhase phase, std::error_code error,
                                        const char* check,
                                        std::optional<SReadFailure> read = std::nullopt)
                {
                    session.Close();
                    const auto stopped = child->Stop();
                    return std::unexpected(
                        SLinuxReadFailure{{phase, error, attempted,
                                           stopped ? std::error_code{} : stopped.error(), check},
                                          session.Usage(),
                                          read});
                };
                if (!session.IsActive())
                    return refuse(Preparation, std::make_error_code(std::errc::timed_out),
                                  "mediation.session");
                const auto first = child->Verify();
                if (!first)
                    return refuse(Verification, first.error(), "bootstrap.verify");
                if (!LinuxReadAuthorized(snapshot, operation.get(), policy, FinalAuthority))
                    return refuse(FinalAuthority,
                                  std::make_error_code(std::errc::permission_denied),
                                  "authority.final");
                const char* check = nullptr;
                const auto environment = isolation::detail::CheckLinuxPreparationEnvironment(check);
                if (!environment)
                    return refuse(FinalVerification, environment.error(), check);
                const auto pinned = isolation::detail::VerifyLinuxImage(
                    image->Get(), snapshot.Native.Executable.size(),
                    snapshot.Native.ArtifactSha256);
                if (!pinned)
                    return refuse(FinalVerification, pinned.error(), "image.sealed");
                if (execution::IsExpired(deadline, execution::MonotonicClock::now()))
                    return refuse(FinalVerification, std::make_error_code(std::errc::timed_out),
                                  "mediation.deadline");
                const auto started = child->Commit(attempted);
                if (!started)
                    return refuse(Start, started.error(), "bootstrap.commit");
                for (std::uint32_t index = 0; index < snapshot.Exchanges; ++index)
                {
                    const auto served = session.ServeOne(access);
                    if (!served)
                        return refuse(Wait, served.error().Error, "mediation.read", served.error());
                }
                const auto exited = child->Collect(deadline, check);
                if (!exited)
                    return refuse(Wait, exited.error(), check);
                return SLinuxReadReceipt{{exited->ExitCode, exited->Signal, exited->Expired},
                                         session.Usage()};
#else
                (void)access;
                return LinuxReadRefuse(Preparation, std::make_error_code(std::errc::not_supported),
                                       "sandbox.platform");
#endif
            }
            catch (const std::bad_alloc&)
            {
                return LinuxReadRefuse(Preparation,
                                       std::make_error_code(std::errc::not_enough_memory));
            }
        }
    } // namespace detail

    [[nodiscard]] inline std::expected<SLinuxReadReceipt, SLinuxReadFailure>
    RunLinuxRead(const SLinuxReadRequest& request, SLinuxReadPolicy policy,
                 std::reference_wrapper<const authority::ProtectedOperation> operation,
                 invocation::ProtectedEffectAccess& access) noexcept
    {
        if (!detail::ValidLinuxRead(request))
            return detail::LinuxReadRefuse(isolation::ELinuxNativePhase::Request,
                                           std::make_error_code(std::errc::invalid_argument));
        try
        {
            const SLinuxReadRequest snapshot{request};
            return detail::RunLinuxReadSnapshot(snapshot, policy, operation, access);
        }
        catch (const std::bad_alloc&)
        {
            return detail::LinuxReadRefuse(isolation::ELinuxNativePhase::Preparation,
                                           std::make_error_code(std::errc::not_enough_memory));
        }
    }
} // namespace ue::resource
