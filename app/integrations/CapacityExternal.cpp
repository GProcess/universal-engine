#include <ue/boundary/FramedEndpoint.hpp>
#include <ue/process/ExternalProtocol.hpp>

#include <array>
#include <charconv>
#include <cstdlib>
#include <limits>
#include <string_view>

namespace
{
    using namespace ue;
    namespace wire = process::interaction;

    constexpr std::size_t CatalogSize = 2 + 2 * wire::DescriptionSize;
    constexpr auto Maximum = std::numeric_limits<std::uint64_t>::max();

    bool Send(boundary::FramedEndpoint& channel, wire::SMessageView message)
    {
        std::array<std::byte, wire::EnvelopeSize + CatalogSize> scratch{};
        std::array<std::byte, scratch.size() + wire::ScalarFrameCapacity> frame{};
        const auto size = wire::EncodeMessage(message, scratch, frame);
        return size && channel.Send(std::span{frame}.first(*size)).Stop ==
                           execution::ETransferStop::Completed;
    }

    int Serve(boundary::LocalEndpoint endpoint)
    {
        boundary::FramedEndpoint channel{std::move(endpoint), wire::BodyLimit};
        std::vector<std::byte> received;
        if (channel.Receive(received).Stop != execution::ETransferStop::Completed)
            return 1;
        const auto hello = wire::DecodeMessage(received);
        if (!hello || hello->Kind != wire::EMessage::Hello)
            return 1;

        std::array<std::byte, CatalogSize> catalog{};
        catalog[1] = std::byte{2};
        if (!wire::EncodeDescription({wire::EProfile::Scalar,
                                      {1, 0, 0},
                                      {1, 0, 0},
                                      "ue.capacity.byte_capacity",
                                      "ue.capacity.operation",
                                      "ue.capacity.blocks_to_bytes"},
                                     std::span{catalog}.subspan(2, wire::DescriptionSize)) ||
            !wire::EncodeDescription({wire::EProfile::ProtectedScalar,
                                      {1, 0, 0},
                                      {1, 0, 0},
                                      "ue.capacity.record",
                                      "ue.capacity.operation",
                                      "ue.capacity.record_capacity"},
                                     std::span{catalog}.subspan(2 + wire::DescriptionSize)) ||
            !Send(channel, {wire::EMessage::Catalog, 0, catalog}))
            return 1;

        std::uint64_t previous = 0;
        for (;;)
        {
            const auto progress = channel.Receive(received);
            if (progress.Stop == execution::ETransferStop::EndOfStream && progress.ProgressKnown &&
                progress.Transferred == 0)
                return 0;
            if (progress.Stop != execution::ETransferStop::Completed)
                return 1;
            const auto message = wire::DecodeMessage(received);
            if (!message || message->Kind != wire::EMessage::Invoke ||
                message->Request <= previous || message->Payload[0] != std::byte{0} ||
                std::to_integer<unsigned int>(message->Payload[1]) > 1)
                return 1;
            previous = message->Request;
            const auto input = boundary::DecodeUInt64(message->Payload.subspan(2));
            if (!input)
                return 1;

#if defined(UE_CAPACITY_TEST_FAULTS)
            // This branch is compiled only into the independent fault fixture.
            std::string_view mode;
#if defined(_WIN32)
            std::array<char, 32> fault{};
            const auto count = ::GetEnvironmentVariableA("UE_CAPACITY_TEST_FAULT", fault.data(),
                                                         static_cast<DWORD>(fault.size()));
            if (count > 0 && count < fault.size())
                mode = {fault.data(), count};
#else
            if (const char* fault = std::getenv("UE_CAPACITY_TEST_FAULT"))
                mode = fault;
#endif
            if (!mode.empty())
            {
                if (mode == "interrupt")
                    return 1;
                if (mode == "malformed")
                {
                    constexpr std::array invalid{std::byte{0}};
                    (void)channel.Send(invalid);
                    return 1;
                }
                if (mode == "wrong_id")
                {
                    const auto value = boundary::EncodeUInt64(8192);
                    (void)Send(channel, {wire::EMessage::Result, previous + 1, value});
                    return 1;
                }
            }
#endif
            if (message->Payload[1] == std::byte{1})
            {
                // Request the host's one authorized receipt operation. The
                // child never receives a target path and never writes a file.
                const auto request = boundary::EncodeUInt64(*input);
                if (!Send(channel, {wire::EMessage::Effect, previous, request}) ||
                    channel.Receive(received).Stop != execution::ETransferStop::Completed)
                    return 1;
                const auto reply = wire::DecodeMessage(received);
                if (!reply || reply->Kind != wire::EMessage::EffectReply ||
                    reply->Request != previous)
                    return 1;
                const auto response = boundary::DecodeUInt64(reply->Payload);
                if (!response || *response != *input)
                    return 1;
#if defined(UE_CAPACITY_TEST_FAULTS)
                // The exact receipt has already been created by the host.
                // Lose the terminal reply without undoing that effect.
                if (mode == "late_effect")
                    return 1;
#endif
                if (!Send(channel, {wire::EMessage::Result, previous, reply->Payload}))
                    return 1;
                continue;
            }

            // Refuse the unrepresentable capacity instead of wrapping or saturating.
            const bool overflow = *input > Maximum / 4096;
            const auto value = boundary::EncodeUInt64(
                overflow ? static_cast<std::uint64_t>(wire::ERemoteFailure::InvalidInput)
                         : *input * 4096);
            if (!Send(channel, {overflow ? wire::EMessage::Failure : wire::EMessage::Result,
                                previous, value}))
                return 1;
#if defined(UE_CAPACITY_TEST_FAULTS)
            if (mode == "exit_after_result")
                return 0;
#endif
        }
    }

    TResult<boundary::LocalEndpoint> Bootstrap(std::string_view text)
    {
#if defined(_WIN32)
        std::uintptr_t token = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), token);
        if (parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && token != 0)
            return boundary::LocalEndpoint::Adopt(reinterpret_cast<HANDLE>(token));
#else
        if (text == "3")
            return boundary::LocalEndpoint::Adopt(3);
#endif
        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
    }
} // namespace

int main(int argc, char** argv)
{
    // Only the deployment's admitted bootstrap can supply the inherited endpoint.
    // The integer token alone does not establish peer trust.
    if (argc != 2)
        return 2;
    try
    {
        auto endpoint = Bootstrap(argv[1]);
        return endpoint ? Serve(std::move(*endpoint)) : 2;
    }
    catch (...)
    {
        return 1;
    }
}
