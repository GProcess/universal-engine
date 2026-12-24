#pragma once

#include <ue/boundary/Frame.hpp>
#include <ue/boundary/LocalEndpoint.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <new>
#include <span>
#include <stop_token>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::boundary
{
    namespace detail
    {
        // Both native local and TLS endpoints use confirmed progress and the same frame grammar.
        // The owner retains admission, transport lifetime and per-direction serialization.
        inline void PoisonFrame(SLocalTransferProgress& progress, std::atomic_bool& failed) noexcept
        {
            if (progress.Stop == execution::ETransferStop::EndOfStream)
            {
                progress.Stop = execution::ETransferStop::Failed;
                progress.Error = std::make_error_code(std::errc::protocol_error);
            }
            failed.store(true, std::memory_order_release);
        }

        template <typename TEndpoint>
        [[nodiscard]] SLocalTransferProgress
        ReadFrameBytes(TEndpoint& endpoint, std::span<std::byte> output, std::stop_token token,
                       execution::OptionalDeadline deadline) noexcept
        {
            std::size_t count = 0;
            while (count < output.size())
            {
                auto result = endpoint.Read(output.subspan(count), token, deadline);
                count += result.Transferred;
                if (result.Stop != execution::ETransferStop::Completed)
                    return {count, result.Stop, result.Error, result.ProgressKnown};
                if (result.Transferred == 0)
                    return {count, execution::ETransferStop::Failed,
                            std::make_error_code(std::errc::io_error)};
            }
            return {count, execution::ETransferStop::Completed, {}};
        }

        template <typename TEndpoint>
        [[nodiscard]] SLocalTransferProgress
        WriteFrameBytes(TEndpoint& endpoint, std::span<const std::byte> input,
                        std::stop_token token, execution::OptionalDeadline deadline) noexcept
        {
            std::size_t count = 0;
            while (count < input.size())
            {
                auto result = endpoint.Write(input.subspan(count), token, deadline);
                count += result.Transferred;
                if (result.Stop != execution::ETransferStop::Completed)
                    return {count, result.Stop, result.Error, result.ProgressKnown};
                if (result.Transferred == 0)
                    return {count, execution::ETransferStop::Failed,
                            std::make_error_code(std::errc::io_error)};
            }
            return {count, execution::ETransferStop::Completed, {}};
        }

        template <typename TEndpoint>
        [[nodiscard]] SLocalTransferProgress
        SendFrame(TEndpoint& endpoint, std::span<const std::byte> encoded, std::size_t limit,
                  std::atomic_bool& failed, std::stop_token token,
                  execution::OptionalDeadline deadline) noexcept
        {
            const auto valid = DecodeFrame(encoded, limit);
            if (!valid)
                return Failed(valid.error());
            auto result = WriteFrameBytes(endpoint, encoded, token, deadline);
            if (result.Stop != execution::ETransferStop::Completed &&
                (!result.ProgressKnown || result.Transferred != 0 ||
                 result.Stop == execution::ETransferStop::Failed ||
                 result.Stop == execution::ETransferStop::EndOfStream))
                failed.store(true, std::memory_order_release);
            return result;
        }

        template <typename TEndpoint>
        [[nodiscard]] SLocalTransferProgress
        ReceiveFrame(TEndpoint& endpoint, std::vector<std::byte>& output, std::size_t limit,
                     std::atomic_bool& failed, std::stop_token token,
                     execution::OptionalDeadline deadline)
        {
            using execution::ETransferStop;
            std::array<std::byte, FrameHeaderSize> header{};
            auto received = ReadFrameBytes(endpoint, header, token, deadline);
            if (received.Stop != ETransferStop::Completed)
            {
                if (!received.ProgressKnown || received.Transferred ||
                    received.Stop == ETransferStop::Failed)
                    PoisonFrame(received, failed);
                return received;
            }
            const auto size = InspectHeader(header, limit);
            if (!size)
            {
                received.Stop = ETransferStop::Failed;
                received.Error = size.error();
                PoisonFrame(received, failed);
                return received;
            }
            try
            {
                output.resize(FrameHeaderSize + *size);
            }
            catch (const std::bad_alloc&)
            {
                received.Stop = ETransferStop::Failed;
                received.Error = std::make_error_code(std::errc::not_enough_memory);
                PoisonFrame(received, failed);
                return received;
            }
            std::copy(header.begin(), header.end(), output.begin());
            auto body = ReadFrameBytes(endpoint, std::span{output}.subspan(FrameHeaderSize), token,
                                       deadline);
            body.Transferred += FrameHeaderSize;
            if (body.Stop == ETransferStop::Completed)
            {
                const auto valid = DecodeFrame(output, limit);
                if (valid)
                    return body;
                body.Stop = ETransferStop::Failed;
                body.Error = valid.error();
            }
            output.clear();
            PoisonFrame(body, failed);
            return body;
        }
    } // namespace detail

    // One operation per direction, concurrently if desired. Caller owns
    // the buffers and serializes each direction. Close only when quiescent.
    // Once any partial frame is interrupted, no new frame can be started.
    // An already active opposite direction may finish; this is not rollback.
    class FramedEndpoint final
    {
    public:
        explicit FramedEndpoint(LocalEndpoint endpoint,
                                std::size_t limit = DefaultBodyLimit) noexcept
            : Endpoint_(std::move(endpoint)), Limit_(limit)
        {
        }

        FramedEndpoint(const FramedEndpoint&) = delete;
        FramedEndpoint& operator=(const FramedEndpoint&) = delete;

        [[nodiscard]] bool HasValue() const noexcept
        {
            return Endpoint_.HasValue() && detail::ValidLimit(Limit_) &&
                   !Failed_.load(std::memory_order_acquire);
        }

        void Close() noexcept
        {
            Endpoint_.Close();
        }

        [[nodiscard]] SLocalTransferProgress
        Send(std::span<const std::byte> encoded, std::stop_token token = {},
             execution::OptionalDeadline deadline = std::nullopt) noexcept
        {
            if (!HasValue())
                return detail::Failed(std::make_error_code(std::errc::not_connected));
            return detail::SendFrame(Endpoint_, encoded, Limit_, Failed_, token, deadline);
        }

        // The vector is empty on refusal/interruption. A complete structural
        // frame is returned, not an implicitly interpreted business value.
        [[nodiscard]] SLocalTransferProgress
        Receive(std::vector<std::byte>& output, std::stop_token token = {},
                execution::OptionalDeadline deadline = std::nullopt)
        {
            output.clear();
            if (!HasValue())
                return detail::Failed(std::make_error_code(std::errc::not_connected));
            return detail::ReceiveFrame(Endpoint_, output, Limit_, Failed_, token, deadline);
        }

    private:
        LocalEndpoint Endpoint_;
        const std::size_t Limit_;
        std::atomic_bool Failed_{false};
    };
} // namespace ue::boundary
