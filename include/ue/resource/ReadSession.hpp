#pragma once

#include <ue/authority/FileReadAccess.hpp>
#include <ue/boundary/FramedEndpoint.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>
#include <ue/resource/ReadProtocol.hpp>

#include <array>
#include <cstdint>
#include <expected>
#include <functional>
#include <new>
#include <stop_token>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::resource
{
    struct SReadLimits
    {
        std::uint32_t PerRequest = 0;
        std::uint32_t Requests = 0;
        std::uint64_t TotalBytes = 0;
        execution::Deadline Deadline{};
    };

    struct SReadUsage
    {
        std::uint32_t Requests = 0;
        std::uint64_t ReservedBytes = 0;
    };

    enum class EReadOutcome
    {
        NotExecuted,
        Completed,
        Indeterminate
    };

    struct SReadFailure
    {
        EReadOutcome Outcome;
        std::error_code Error;
    };

    struct SReadReceipt
    {
        SReadIdentity Identity;
        std::size_t Bytes;
    };

    // Host-only typed effect. No native association is encoded on the wire.
    struct SFileReadResult
    {
        std::array<char, MaximumReadBytes> Bytes{};
        std::size_t Count = 0;
        bool Entered = false;
    };

    [[nodiscard]] static inline TResult<void> CheckFileRead(const authority::FileReadAccess& file)
    {
        if (!file.IsValid())
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        return {};
    }

    [[nodiscard]] static inline TResult<void> PerformFileRead(authority::FileReadAccess& file,
                                                              const std::uint32_t& count,
                                                              SFileReadResult& result)
    {
        if (!count || count > result.Bytes.size() || result.Entered)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        result.Entered = true;
        const auto read = file.Read(std::span{result.Bytes}.first(count));
        if (!read)
            return std::unexpected(read.error());
        result.Count = *read;
        return {};
    }

    // Trusted host owns a stable exact ProtectedOperation, which in turn
    // owns the acquired file. The endpoint must be the one admitted for
    // this subject, not a connection selected by a wire identifier.
    // Serialized synchronous use; no concurrent calls or destruction.
    // Native admission and child supervision are separate proof obligations.
    class ReadSession final
    {
    public:
        ReadSession(boundary::LocalEndpoint endpoint, std::uint64_t session, std::uint64_t resource,
                    SReadLimits limits,
                    std::reference_wrapper<const authority::ProtectedOperation> operation) noexcept
            : Channel_(std::move(endpoint), ReadBodyLimit), Session_(session), Resource_(resource),
              Limits_(limits), Operation_(operation.get())
        {
            if (!session || !resource || !limits.PerRequest ||
                limits.PerRequest > MaximumReadBytes || !limits.Requests || !limits.TotalBytes ||
                limits.PerRequest > limits.TotalBytes ||
                execution::IsExpired(limits.Deadline, execution::MonotonicClock::now()) ||
                !Channel_.HasValue())
                Channel_.Close();
        }

        ReadSession(const ReadSession&) = delete;
        ReadSession& operator=(const ReadSession&) = delete;
        ReadSession(ReadSession&&) = delete;
        ReadSession& operator=(ReadSession&&) = delete;

        [[nodiscard]] bool IsActive() const noexcept
        {
            return Channel_.HasValue();
        }

        [[nodiscard]] SReadUsage Usage() const noexcept
        {
            return Usage_;
        }

        // Quiescent host cleanup. Does not itself terminate a native subject.
        void Close() noexcept
        {
            if (!Busy_)
                Channel_.Close();
        }

        // Called only inside the synchronous M03 protected invocation.
        // On any failure invalidate this channel; never replay an effect.
        [[nodiscard]] std::expected<SReadReceipt, SReadFailure>
        ServeOne(invocation::ProtectedEffectAccess& access, std::stop_token stop = {}) noexcept
        {
            using enum EReadOutcome;
            if (Busy_)
                return std::unexpected(SReadFailure{
                    NotExecuted, std::make_error_code(std::errc::device_or_resource_busy)});
            Busy_ = true;
            const struct SReset
            {
                bool& Busy;
                ~SReset()
                {
                    Busy = false;
                }
            } reset{Busy_};
            SFileReadResult result{};
            try
            {
                if (!IsActive())
                    return Fail(NotExecuted, std::make_error_code(std::errc::not_connected));
                if (const auto interrupted = Interruption(stop); interrupted)
                    return Fail(NotExecuted, interrupted);
                const auto received = Channel_.Receive(Incoming_, stop, Limits_.Deadline);
                if (received.Stop != execution::ETransferStop::Completed)
                    return Fail(NotExecuted, TransferError(received));
                const auto request = DecodeReadRequest(Incoming_);
                if (!request)
                    return Fail(NotExecuted, request.error());
                if (request->Identity.Session != Session_ ||
                    request->Identity.Resource != Resource_ ||
                    request->Identity.Request != static_cast<std::uint64_t>(Usage_.Requests) + 1)
                    return Fail(NotExecuted, std::make_error_code(std::errc::protocol_error));
                if (request->Count > Limits_.PerRequest || Usage_.Requests >= Limits_.Requests ||
                    request->Count > Limits_.TotalBytes - Usage_.ReservedBytes)
                    return Fail(NotExecuted, std::make_error_code(std::errc::no_buffer_space));
                if (const auto interrupted = Interruption(stop); interrupted)
                    return Fail(NotExecuted, interrupted);

                // Reserve before effect-time authorization. Never refund a
                // reservation, including short reads and uncertain outcomes.
                ++Usage_.Requests;
                Usage_.ReservedBytes += request->Count;
                const auto performed =
                    access.Perform(Operation_, information::ValueView::Borrow(request->Count),
                                   information::MutableValueView::Borrow(result));
                if (!performed)
                    return Fail(result.Entered ? Indeterminate : NotExecuted, performed.error());
                if (!result.Entered || result.Count > request->Count)
                    return Fail(Indeterminate, std::make_error_code(std::errc::protocol_error));
                if (const auto interrupted = Interruption(stop); interrupted)
                    return Fail(Indeterminate, interrupted);
                std::array<std::byte, ReadFrameCapacity> reply{};
                const auto encoded = EncodeReadReply(
                    {request->Identity, std::as_bytes(std::span{result.Bytes}.first(result.Count))},
                    reply);
                if (!encoded)
                    return Fail(Indeterminate, encoded.error());
                const auto sent =
                    Channel_.Send(std::span{reply}.first(*encoded), stop, Limits_.Deadline);
                if (sent.Stop != execution::ETransferStop::Completed)
                    return Fail(Indeterminate, TransferError(sent));
                return SReadReceipt{request->Identity, result.Count};
            }
            catch (const std::bad_alloc&)
            {
                return Fail(result.Entered ? Indeterminate : NotExecuted,
                            std::make_error_code(std::errc::not_enough_memory));
            }
            catch (...)
            {
                return Fail(result.Entered ? Indeterminate : NotExecuted,
                            std::make_error_code(std::errc::state_not_recoverable));
            }
        }

    private:
        [[nodiscard]] std::error_code Interruption(std::stop_token stop) const noexcept
        {
            if (stop.stop_requested())
                return std::make_error_code(std::errc::operation_canceled);
            if (execution::IsExpired(Limits_.Deadline, execution::MonotonicClock::now()))
                return std::make_error_code(std::errc::timed_out);
            return {};
        }

        [[nodiscard]] static std::error_code
        TransferError(const boundary::SLocalTransferProgress& progress) noexcept
        {
            return progress.Error ? progress.Error
                                  : std::make_error_code(std::errc::connection_reset);
        }

        [[nodiscard]] std::unexpected<SReadFailure> Fail(EReadOutcome outcome,
                                                         std::error_code error) noexcept
        {
            Channel_.Close();
            return std::unexpected(SReadFailure{
                outcome, error ? error : std::make_error_code(std::errc::state_not_recoverable)});
        }

        boundary::FramedEndpoint Channel_;
        const std::uint64_t Session_;
        const std::uint64_t Resource_;
        const SReadLimits Limits_;
        const authority::ProtectedOperation& Operation_;
        std::vector<std::byte> Incoming_;
        SReadUsage Usage_{};
        bool Busy_ = false;
    };
} // namespace ue::resource
