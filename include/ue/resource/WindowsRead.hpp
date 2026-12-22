#pragma once

#include <ue/isolation/WindowsLpac.hpp>
#include <ue/resource/ReadSession.hpp>

#include <algorithm>
#include <chrono>
#include <optional>

namespace ue::resource
{
    // A separate explicitly selected profile; the closed LPAC API is unchanged.
    inline constexpr SVersion WindowsReadProfileV1{1, 0, 0};

    struct SWindowsReadRequest
    {
        SVersion Version{};
        isolation::SWindowsLpacRequest Native;
        std::uint64_t Session = 0;
        std::uint64_t Resource = 0;
        SReadLimits Limits;
        std::uint32_t Exchanges = 0;
    };

    using WindowsReadAuthorize = bool (*)(const SWindowsReadRequest&,
                                          const authority::ProtectedOperation&,
                                          isolation::EWindowsLpacPhase, void*) noexcept;

    struct SWindowsReadPolicy
    {
        WindowsReadAuthorize Authorize = nullptr;
        WindowsReadAuthorize Environment = nullptr;
        void* Context = nullptr;
    };

    struct SWindowsReadReceipt
    {
        isolation::SWindowsLpacReceipt Native;
        SReadUsage Usage;
    };

    struct SWindowsReadFailure
    {
        isolation::SWindowsLpacFailure Native;
        SReadUsage Usage{};
        std::optional<SReadFailure> Read;
    };

    namespace detail
    {
        [[nodiscard]] inline bool ValidWindowsRead(const SWindowsReadRequest& request) noexcept
        {
            return isolation::SameVersion(request.Version, WindowsReadProfileV1) &&
                   isolation::detail::ValidWindowsLpacRequest(request.Native) && request.Session &&
                   request.Resource && request.Exchanges &&
                   request.Exchanges <= request.Limits.Requests &&
                   request.Exchanges <= request.Limits.TotalBytes && request.Limits.PerRequest &&
                   request.Limits.PerRequest <= MaximumReadBytes &&
                   request.Limits.PerRequest <= request.Limits.TotalBytes &&
                   !execution::IsExpired(request.Limits.Deadline, execution::MonotonicClock::now());
        }

        [[nodiscard]] inline std::unexpected<SWindowsReadFailure>
        WindowsReadRefuse(isolation::EWindowsLpacPhase phase, std::error_code error,
                          const char* check = nullptr) noexcept
        {
            return std::unexpected(
                SWindowsReadFailure{{phase, error, false, {}, check}, {}, std::nullopt});
        }

#if defined(_WIN32)
        struct SWindowsReadContext
        {
            const SWindowsReadRequest& Request;
            const authority::ProtectedOperation& Operation;
            SWindowsReadPolicy Policy;
            ReadSession& Session;
            invocation::ProtectedEffectAccess& Access;
            std::optional<SReadFailure> Failure;

            static bool Authorize(const isolation::SWindowsLpacRequest& native,
                                  isolation::EWindowsLpacPhase phase, void* context) noexcept
            {
                const auto& state = *static_cast<const SWindowsReadContext*>(context);
                return &native == &state.Request.Native &&
                       state.Policy.Authorize(state.Request, state.Operation, phase,
                                              state.Policy.Context);
            }

            static bool Environment(const isolation::SWindowsLpacRequest& native,
                                    isolation::EWindowsLpacPhase phase, void* context) noexcept
            {
                const auto& state = *static_cast<const SWindowsReadContext*>(context);
                return &native == &state.Request.Native &&
                       state.Policy.Environment(state.Request, state.Operation, phase,
                                                state.Policy.Context);
            }

            static TResult<void> Serve(void* context) noexcept
            {
                auto& state = *static_cast<SWindowsReadContext*>(context);
                for (std::uint32_t index = 0; index < state.Request.Exchanges; ++index)
                {
                    const auto served = state.Session.ServeOne(state.Access);
                    if (!served)
                    {
                        state.Failure = served.error();
                        return std::unexpected(served.error().Error);
                    }
                }
                return {};
            }
        };
#endif

        [[nodiscard]] inline std::expected<SWindowsReadReceipt, SWindowsReadFailure>
        RunWindowsReadSnapshot(
            const SWindowsReadRequest& snapshot, SWindowsReadPolicy policy,
            std::reference_wrapper<const authority::ProtectedOperation> operation,
            invocation::ProtectedEffectAccess& access) noexcept
        {
            using isolation::EWindowsLpacPhase;
            using enum EWindowsLpacPhase;
            if (!ValidWindowsRead(snapshot))
                return WindowsReadRefuse(Request,
                                         std::make_error_code(std::errc::invalid_argument));
            try
            {
                if (!policy.Authorize || !policy.Environment ||
                    !policy.Authorize(snapshot, operation.get(), InitialAuthority,
                                      policy.Context) ||
                    !policy.Environment(snapshot, operation.get(), InitialAuthority,
                                        policy.Context))
                    return WindowsReadRefuse(InitialAuthority,
                                             std::make_error_code(std::errc::permission_denied));
#if defined(_WIN32)
                auto endpoints = boundary::LocalEndpoint::CreatePair();
                if (!endpoints)
                    return WindowsReadRefuse(Preparation, endpoints.error(), "mediation.channel");
                const auto deadline = std::min(
                    snapshot.Limits.Deadline,
                    execution::MonotonicClock::now() +
                        std::chrono::milliseconds{snapshot.Native.SupervisionMilliseconds});
                auto limits = snapshot.Limits;
                limits.Deadline = deadline;
                ReadSession session{std::move((*endpoints)[0]), snapshot.Session, snapshot.Resource,
                                    limits, operation};
                if (!session.IsActive())
                    return WindowsReadRefuse(Preparation,
                                             std::make_error_code(std::errc::timed_out),
                                             "mediation.session");
                SWindowsReadContext context{snapshot, operation.get(), policy, session, access, {}};
                isolation::detail::SWindowsLpacMediation mediation{
                    &(*endpoints)[1], deadline, &SWindowsReadContext::Serve, &context};
                const auto result = isolation::detail::WindowsLpacRunner::Run(
                    snapshot.Native,
                    {&SWindowsReadContext::Authorize, &SWindowsReadContext::Environment, &context},
                    &mediation);
                if (!result)
                    return std::unexpected(
                        SWindowsReadFailure{result.error(), session.Usage(), context.Failure});
                return SWindowsReadReceipt{*result, session.Usage()};
#else
                (void)access;
                return WindowsReadRefuse(Preparation,
                                         std::make_error_code(std::errc::not_supported),
                                         "sandbox.platform");
#endif
            }
            catch (const std::bad_alloc&)
            {
                return WindowsReadRefuse(Preparation,
                                         std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return WindowsReadRefuse(Preparation, std::make_error_code(std::errc::io_error));
            }
        }
    } // namespace detail

    [[nodiscard]] inline std::expected<SWindowsReadReceipt, SWindowsReadFailure>
    RunWindowsRead(const SWindowsReadRequest& request, SWindowsReadPolicy policy,
                   std::reference_wrapper<const authority::ProtectedOperation> operation,
                   invocation::ProtectedEffectAccess& access) noexcept
    {
        if (!detail::ValidWindowsRead(request))
            return detail::WindowsReadRefuse(isolation::EWindowsLpacPhase::Request,
                                             std::make_error_code(std::errc::invalid_argument));
        try
        {
            const SWindowsReadRequest snapshot{request};
            return detail::RunWindowsReadSnapshot(snapshot, policy, operation, access);
        }
        catch (const std::bad_alloc&)
        {
            return detail::WindowsReadRefuse(isolation::EWindowsLpacPhase::Preparation,
                                             std::make_error_code(std::errc::not_enough_memory));
        }
    }
} // namespace ue::resource
