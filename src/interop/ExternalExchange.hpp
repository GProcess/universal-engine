#pragma once

#include "BoundedProtocol.hpp"

#include <ue/process/ExternalSession.hpp>

namespace ue::interop
{
    struct SExchangePolicy
    {
        // Null selection for negotiation and publication. Recheck the exact
        // live process, host origin and selected definition before dispatch.
        bool (*Authorize)(const process::ExternalProcess&, const information::ExtensionId&,
                          const SExchange*, void*) noexcept = nullptr;
        void* Context = nullptr;
    };

    struct SExchangeError
    {
        std::error_code Error;
        process::EExternalOutcome Outcome = process::EExternalOutcome::NotDispatched;
        std::optional<process::interaction::ERemoteFailure> Remote{};
    };

    // The session owns the child and channel. Host definitions remain borrowed.
    // Synchronize destruction and observations with invocation and cleanup.
    class ExternalExchange final
    {
        using Control = process::SInteractionControl;
        using Outcome = process::EExternalOutcome;
        using OpenFailure = process::SSessionOpenFailure;

    public:
        [[nodiscard]] static std::expected<std::unique_ptr<ExternalExchange>, OpenFailure>
        Open(process::PreparedProcess prepared, information::ExtensionId origin,
             std::span<const SExchange> definitions, process::SProcessPolicy launch,
             process::SEndpointTransferPolicy transfer, SExchangePolicy policy,
             Control control = {})
        {
            using enum process::ESessionOpenPhase;
            if (!origin.HasValue() || definitions.empty() || !policy.Authorize)
                return std::unexpected(
                    OpenFailure{Preparation, std::make_error_code(std::errc::invalid_argument)});
            if (auto error = Interrupted(control); error)
                return std::unexpected(OpenFailure{Preparation, error});
            auto pair = boundary::LocalEndpoint::CreatePair();
            if (!pair)
                return std::unexpected(OpenFailure{Preparation, pair.error()});
            auto child = process::ExternalProcess::LaunchWithEndpoint(
                std::move(prepared), launch, std::move((*pair)[1]), transfer);
            if (!child)
                return std::unexpected(OpenFailure{Launch, child.error().Error,
                                                   child.error().NativeCodeMayHaveRun,
                                                   child.error().CleanupError, child.error()});
            std::unique_ptr<ExternalExchange> owner{new (std::nothrow) ExternalExchange{
                std::move(*child), std::move((*pair)[0]), std::move(origin)}};
            if (!owner)
            {
                (*pair)[0].Close();
                auto cleaned = child->Cleanup();
                return std::unexpected(
                    OpenFailure{Negotiation, std::make_error_code(std::errc::not_enough_memory),
                                true, cleaned ? std::error_code{} : cleaned.error()});
            }
            auto phase = Negotiation;
            const auto fail = [&](std::error_code error)
            {
                const auto closed = owner->Close();
                return std::unexpected(
                    OpenFailure{phase, error, true, closed ? std::error_code{} : closed.error()});
            };
            if (auto error = owner->Check(policy, nullptr, control); error)
                return fail(error);
            const auto sent = owner->Send(0, 0, {}, control);
            if (sent.Stop != execution::ETransferStop::Completed)
                return fail(TransferError(sent));
            const auto reply = owner->Receive(0, control);
            if (!reply)
                return fail(reply.error());
            phase = Publication;
            auto catalog = protocol::BindCatalog(reply->Payload, definitions);
            if (!catalog)
                return fail(catalog.error());
            if (auto error = owner->Check(policy, nullptr, control); error)
                return fail(error);
            owner->Catalog_ = *catalog;
            return owner;
        }

        [[nodiscard]] bool IsActive() const noexcept
        {
            return Channel_.HasValue();
        }
        [[nodiscard]] std::uint64_t ProcessId() const noexcept
        {
            return Child_.Id();
        }

        // Serial observation of the admitted catalogue. No peer request.
        [[nodiscard]] bool Supports(const SExchange& selected) const noexcept
        {
            return IsActive() && Catalog_.Find(selected).has_value();
        }

        [[nodiscard]] std::expected<std::size_t, SExchangeError>
        Invoke(const SExchange& selected, std::span<const std::byte> input,
               std::span<std::byte> output, SExchangePolicy policy, Control control = {})
        {
            const detail::Operation lock{Busy_};
            const auto refused = [](std::errc code)
            { return std::unexpected(SExchangeError{std::make_error_code(code)}); };
            if (!lock.Acquired)
                return refused(std::errc::device_or_resource_busy);
            if (!IsActive())
                return refused(std::errc::not_connected);
            const auto ordinal = Catalog_.Find(selected);
            if (!ordinal || detail::Overlaps(input, output) || Catalog_.Aliases(output) ||
                detail::Overlaps(std::as_bytes(std::span{this, 1}), output))
                return refused(std::errc::invalid_argument);
            if (const auto check = InspectValue(input, selected.Input); !check)
                return std::unexpected(SExchangeError{check.error()});
            if (!Next_)
            {
                Channel_.Close();
                return refused(std::errc::value_too_large);
            }
            if (auto error = Check(policy, &selected, control); error)
                return std::unexpected(SExchangeError{error});
            const auto id = Next_++;
            const auto sent = Send(id, *ordinal, input, control);
            if (sent.Stop != execution::ETransferStop::Completed)
            {
                Channel_.Close();
                return std::unexpected(
                    SExchangeError{TransferError(sent), sent.ProgressKnown && !sent.Transferred
                                                            ? Outcome::NotDispatched
                                                            : Outcome::Indeterminate});
            }
            const auto reply = Receive(id, control);
            if (!reply)
            {
                Channel_.Close();
                return std::unexpected(SExchangeError{reply.error(), Outcome::Indeterminate});
            }
            if (reply->Kind == process::interaction::EMessage::Failure)
            {
                using Failure = process::interaction::ERemoteFailure;
                const auto code =
                    static_cast<Failure>(boundary::detail::ReadUnsigned(reply->Payload));
                auto reason = code == Failure::InvalidInput        ? std::errc::invalid_argument
                              : code == Failure::ResourceExhausted ? std::errc::not_enough_memory
                                                                   : std::errc::io_error;
                return std::unexpected(
                    SExchangeError{std::make_error_code(reason), Outcome::ConfirmedFailure, code});
            }
            // A correlated success is distinct from successful local publication.
            if (const auto check = InspectValue(reply->Payload, selected.Output); !check)
            {
                Channel_.Close();
                return std::unexpected(SExchangeError{check.error(), Outcome::ConfirmedSuccess});
            }
            if (output.size() < reply->Payload.size())
                return std::unexpected(SExchangeError{std::make_error_code(std::errc::message_size),
                                                      Outcome::ConfirmedSuccess});
            std::copy(reply->Payload.begin(), reply->Payload.end(), output.begin());
            return reply->Payload.size();
        }

        [[nodiscard]] TResult<std::optional<process::SProcessExit>>
        WaitExit(execution::OptionalDeadline deadline) noexcept
        {
            const detail::Operation lock{Busy_};
            if (!lock.Acquired)
                return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
            if (!Child_.Id())
                return detail::Invalid();
            auto exit = Child_.Wait(deadline);
            if (exit && *exit)
                Channel_.Close();
            return exit;
        }

        [[nodiscard]] TResult<void> Close() noexcept
        {
            const detail::Operation lock{Busy_};
            if (!lock.Acquired)
                return std::unexpected(std::make_error_code(std::errc::device_or_resource_busy));
            Channel_.Close();
            if (!Child_.Id())
                return {};
            if (auto cleaned = Child_.Cleanup(); !cleaned)
                return cleaned;
            return Child_.Release();
        }

    private:
        ExternalExchange(process::ExternalProcess child, boundary::LocalEndpoint endpoint,
                         information::ExtensionId origin) noexcept
            : Child_(std::move(child)),
              Channel_(std::move(endpoint), process::interaction::BodyLimit),
              Origin_(std::move(origin))
        {
        }
        static std::error_code Interrupted(const Control& control) noexcept
        {
            if (control.Stop.stop_requested())
                return std::make_error_code(std::errc::operation_canceled);
            if (execution::IsExpired(control.Deadline, execution::MonotonicClock::now()))
                return std::make_error_code(std::errc::timed_out);
            return {};
        }
        std::error_code Check(SExchangePolicy policy, const SExchange* selected,
                              const Control& control) const noexcept
        {
            if (auto error = Interrupted(control); error)
                return error;
            if (!policy.Authorize || !policy.Authorize(Child_, Origin_, selected, policy.Context))
                return std::make_error_code(std::errc::permission_denied);
            return Interrupted(control);
        }
        static std::error_code
        TransferError(const boundary::SLocalTransferProgress& progress) noexcept
        {
            return progress.Error ? progress.Error
                                  : std::make_error_code(std::errc::connection_reset);
        }
        boundary::SLocalTransferProgress Send(std::uint64_t id, std::uint32_t ordinal,
                                              std::span<const std::byte> input,
                                              const Control& control) noexcept
        {
            std::array<std::byte, protocol::RequestCapacity> frame;
            const auto size = protocol::EncodeRequest(id, ordinal, input, frame);
            if (!size)
                return {0, execution::ETransferStop::Failed, size.error(), true};
            return Channel_.Send(std::span{frame}.first(*size), control.Stop, control.Deadline);
        }
        TResult<process::interaction::SMessageView> Receive(std::uint64_t id,
                                                            const Control& control)
        {
            const auto progress = Channel_.Receive(Incoming_, control.Stop, control.Deadline);
            if (progress.Stop != execution::ETransferStop::Completed)
                return std::unexpected(TransferError(progress));
            return protocol::DecodeReply(Incoming_, id);
        }
        process::ExternalProcess Child_;
        boundary::FramedEndpoint Channel_;
        information::ExtensionId Origin_;
        detail::ExchangeCatalog Catalog_;
        std::vector<std::byte> Incoming_;
        std::atomic_bool Busy_{false};
        std::uint64_t Next_ = 1;
    };
} // namespace ue::interop
