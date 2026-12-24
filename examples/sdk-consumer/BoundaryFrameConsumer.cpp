#include <ue/boundary/Frame.hpp>
#include <ue/instance/detail/SessionMessage.hpp>
#include <ue/process/ExternalProtocol.hpp>
#include <ue/resource/ReadProtocol.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using namespace ue::boundary;

    void Check(bool condition)
    {
        if (!condition)
        {
            std::fputs("Boundary frame check failed\n", stderr);
            std::exit(EXIT_FAILURE);
        }
    }

    bool Accept(const SFrameView& frame, void*) noexcept
    {
        return frame.SemanticId == "x.y" && frame.SemanticVersion.Major == 1;
    }

    constexpr auto MakeGolden()
    {
        constexpr char bytes[] = "\x55\x45\x42\x46\x00\x01\x00\x00\x00\x00\x00\x23\x00\x03\x00"
                                 "\x03\x00\x00\x00\x01\x00\x00\x00\x02\x00\x00\x00\x03\x00\x00"
                                 "\x00\x04\x00\x00\x00\x05\x00\x00\x00\x06\x78\x2e\x79\x7a\x2e"
                                 "\x77\x05";
        std::array<std::byte, sizeof(bytes) - 1> result{};
        for (std::size_t i = 0; i < result.size(); ++i)
            result[i] = static_cast<std::byte>(static_cast<unsigned char>(bytes[i]));
        return result;
    }

    constexpr auto Golden = MakeGolden();

    void Framing()
    {
        const std::array payload{std::byte{5}};
        const SFrameView frame{"x.y", "z.w", {1, 2, 3}, {4, 5, 6}, payload};
        std::array<std::byte, Golden.size() + 1> encoded{};
        encoded.back() = std::byte{0xab};
        Check(EncodedSize(frame) == Golden.size());
        Check(EncodeFrame(frame, encoded) == Golden.size());
        Check(std::equal(Golden.begin(), Golden.end(), encoded.begin()));
        Check(encoded.back() == std::byte{0xab});
        const auto decoded = DecodeFrame(Golden);
        Check(decoded.has_value());
        Check(decoded->SemanticId == frame.SemanticId);
        Check(decoded->RepresentationId == frame.RepresentationId);
        Check(decoded->SemanticVersion.Patch == 3 && decoded->RepresentationVersion.Minor == 5);
        Check(decoded->Payload.size() == 1 && decoded->Payload.front() == std::byte{5});
        Check(decoded->Payload.data() == Golden.data() + Golden.size() - 1);
        auto descriptor = DescribeFrame(*decoded);
        Check(descriptor.has_value());
        Check(descriptor->Id().Text() == "z.w" && descriptor->SemanticId().Text() == "x.y");
        Check(descriptor->Version().Major == 4 && descriptor->SemanticVersion().Patch == 3);
        const auto view = MakeFrameView(*descriptor, decoded->Payload);
        Check(view.has_value() && view->RepresentationId == decoded->RepresentationId);
        Check(view->Payload.data() == decoded->Payload.data());
        Check(!DescribeFrame({"bad", "z.w", {}, {}, {}}));
        Check(ValidatePayload(*decoded, Accept).has_value());
        Check(!ValidatePayload(*decoded, nullptr));
        Check(!DecodeFrame(encoded));
        Check(!EncodeFrame(frame, std::span{encoded}.first(Golden.size() - 1)));
        Check(std::equal(Golden.begin(), Golden.end(), encoded.begin()));
        for (std::size_t size = 0; size < Golden.size(); ++size)
            Check(!DecodeFrame(std::span{Golden}.first(size)));
        for (const auto index : {0U, 4U, 5U, 7U, 8U, 11U, 12U, 13U, 14U, 15U, 40U, 41U, 43U})
        {
            auto invalid = Golden;
            invalid[index] = std::byte{0xff};
            Check(!DecodeFrame(invalid));
        }
        Check(!DecodeFrame(Golden, 34));
        Check(!DecodeFrame(Golden, MaximumBodyLimit + 1));
        Check(DecodeFrame(Golden, 35).has_value());
        auto owned = CopyFrame(Golden);
        Check(owned.has_value());
        Check(owned->data() != Golden.data());
        Check(DecodeFrame(*owned).has_value());
        const std::string longId = "a." + std::string(254, 'b');
        const SFrameView invalid{longId, "z.w", {}, {}, {}};
        Check(!EncodedSize(invalid));
        const std::string maximumId = "a." + std::string(253, 'b');
        const SFrameView maximum{maximumId, "z.w", {}, {}, {}};
        Check(EncodedSize(maximum).has_value());
        // Deterministic generated input: every single-byte mutation must either
        // reject or decode to a structurally valid frame that re-encodes exactly.
        for (std::size_t index = 0; index < Golden.size(); ++index)
        {
            for (unsigned int value = 0; value < 256; ++value)
            {
                auto sample = Golden;
                sample[index] = static_cast<std::byte>(value);
                const auto parsed = DecodeFrame(sample);
                if (parsed)
                {
                    std::array<std::byte, Golden.size()> roundTrip{};
                    Check(EncodeFrame(*parsed, roundTrip) == sample.size());
                    Check(roundTrip == sample);
                }
            }
        }
    }

    void SizeAndDescriptorControls()
    {
        const std::array payload{std::byte{1}};
        const SFrameView frame{"x.y", "z.w", {1, 0, 0}, {1, 0, 0}, payload};
        std::array<std::byte, Golden.size()> output{};
        const auto untouched = output;
        const SFrameView badSemantic{"bad", "z.w", {}, {}, payload};
        const SFrameView badRepresentation{"x.y", "bad", {}, {}, payload};
        Check(!EncodedSize(badSemantic) && !EncodedSize(badRepresentation));
        Check(!EncodeFrame(badSemantic, output) && output == untouched);
        Check(!EncodeFrame(frame, output, 34) && output == untouched);
        Check(!EncodeFrame(frame, output, MaximumBodyLimit + 1) && output == untouched);
        Check(!InspectHeader(std::span{Golden}.first(FrameHeaderSize - 1)));
        Check(!DescribeFrame(badRepresentation));
        Check(!CopyFrame(std::span{Golden}.first(Golden.size() - 1)));
        Check(EncodedSize(frame, 35) == Golden.size());
        Check(EncodeFrame(frame, output, 35) == Golden.size());
        Check(DecodeFrame(output, 35).has_value());
        const auto descriptor = DescribeFrame(frame).value();
        auto copied = descriptor;
        const auto moved = std::move(copied);
        Check(moved.HasValue() && !MakeFrameView(copied, payload));
        Check(!MakeFrameView(moved, payload, 34));
        Check(!ValidatePayload(badSemantic, Accept) && !ValidatePayload(badRepresentation, Accept));
        const auto integer = EncodeUInt64(7);
        Check(ValidatePayload({"x.y", UInt64Representation, {1, 0, 0}, {1, 0, 0}, integer},
                              Accept)
                  .has_value());
    }

    void MultiByteMutations()
    {
        // Explicit xorshift32 sequence: no implementation-defined distribution.
        constexpr std::uint32_t Seed = 0x6d2b79f5U;
        constexpr unsigned int Iterations = 8192;
        auto state = Seed;
        const auto next = [&]() noexcept
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        };
        unsigned int accepted = 0;
        unsigned int rejected = 0;
        for (unsigned int iteration = 0; iteration < Iterations; ++iteration)
        {
            auto sample = Golden;
            const auto mode = iteration % 4;
            if (mode == 0)
                sample.back() = static_cast<std::byte>(next() & 0xffU);
            else if (mode == 1)
                sample.front() = std::byte{0};
            else
            {
                const auto edits = 2U + next() % 7U;
                for (unsigned int edit = 0; edit < edits; ++edit)
                    sample[next() % sample.size()] = static_cast<std::byte>(next() & 0xffU);
            }
            const auto decoded = DecodeFrame(sample);
            if ((mode == 0 && !decoded) || (mode == 1 && decoded))
            {
                std::fprintf(stderr, "Frame mutation control: seed=%u case=%u\n",
                             static_cast<unsigned int>(Seed), iteration);
                Check(false);
            }
            if (decoded)
            {
                ++accepted;
                std::array<std::byte, Golden.size()> roundTrip{};
                if (EncodeFrame(*decoded, roundTrip) != sample.size() || roundTrip != sample)
                {
                    std::fprintf(stderr, "Frame mutation round trip: seed=%u case=%u\n",
                                 static_cast<unsigned int>(Seed), iteration);
                    Check(false);
                }
            }
            else
                ++rejected;
        }
        Check(accepted >= Iterations / 4 && rejected >= Iterations / 4 &&
              accepted + rejected == Iterations);
        std::printf("Multi-byte frame mutations: seed=%u cases=%u accepted=%u rejected=%u\n",
                    static_cast<unsigned int>(Seed), Iterations, accepted, rejected);
    }

    void ProtocolMutations()
    {
        namespace resource = ue::resource;
        namespace wire = ue::process::interaction;
        const resource::SReadRequest request{{17, 29, 1}, 4};
        const std::array data{std::byte{0x55}, std::byte{0x45}};
        std::array<std::byte, resource::ReadFrameCapacity> requestBytes{};
        std::array<std::byte, resource::ReadFrameCapacity> replyBytes{};
        const auto requestSize = resource::EncodeReadRequest(request, requestBytes).value();
        const auto replySize =
            resource::EncodeReadReply({request.Identity, data}, replyBytes).value();
        Check(resource::DecodeReadRequest(std::span{requestBytes}.first(requestSize)).has_value());
        Check(
            resource::DecodeReadReply(std::span{replyBytes}.first(replySize), request).has_value());
        for (std::size_t n = 0; n < requestSize; ++n)
            Check(!resource::DecodeReadRequest(std::span{requestBytes}.first(n)));
        for (std::size_t n = 0; n < replySize; ++n)
            Check(!resource::DecodeReadReply(std::span{replyBytes}.first(n), request));
        for (std::size_t index = 0; index < requestSize; ++index)
        {
            for (unsigned int value = 0; value < 256; ++value)
            {
                auto sample = requestBytes;
                sample[index] = static_cast<std::byte>(value);
                const auto parsed =
                    resource::DecodeReadRequest(std::span{sample}.first(requestSize));
                if (parsed)
                {
                    std::array<std::byte, resource::ReadFrameCapacity> roundTrip{};
                    Check(parsed->Identity.Session && parsed->Identity.Resource &&
                          parsed->Identity.Request && parsed->Count &&
                          parsed->Count <= resource::MaximumReadBytes);
                    Check(resource::EncodeReadRequest(*parsed, roundTrip) == requestSize);
                    Check(roundTrip == sample);
                }
            }
        }
        for (std::size_t index = 0; index < replySize; ++index)
        {
            for (unsigned int value = 0; value < 256; ++value)
            {
                auto sample = replyBytes;
                sample[index] = static_cast<std::byte>(value);
                const auto parsed =
                    resource::DecodeReadReply(std::span{sample}.first(replySize), request);
                if (parsed)
                {
                    std::array<std::byte, resource::ReadFrameCapacity> roundTrip{};
                    Check(parsed->Identity == request.Identity &&
                          parsed->Bytes.size() <= request.Count);
                    Check(resource::EncodeReadReply(*parsed, roundTrip) == replySize);
                    Check(roundTrip == sample);
                }
            }
        }
        const wire::SDescriptionView description{wire::EProfile::ProtectedScalar,
                                                 {1, 0, 0},
                                                 {1, 0, 0},
                                                 "example.operation",
                                                 "example.kind",
                                                 "example.contract"};
        std::array<std::byte, wire::DescriptionSize> descriptionBytes{};
        Check(wire::EncodeDescription(description, descriptionBytes).has_value());
        Check(wire::DecodeDescription(descriptionBytes).has_value());
        for (std::size_t n = 0; n < descriptionBytes.size(); ++n)
            Check(!wire::DecodeDescription(std::span{descriptionBytes}.first(n)));
        for (std::size_t index = 0; index < descriptionBytes.size(); ++index)
        {
            for (unsigned int value = 0; value < 256; ++value)
            {
                auto sample = descriptionBytes;
                sample[index] = static_cast<std::byte>(value);
                const auto parsed = wire::DecodeDescription(sample);
                if (parsed)
                {
                    std::array<std::byte, wire::DescriptionSize> roundTrip{};
                    Check(wire::EncodeDescription(*parsed, roundTrip).has_value());
                    Check(roundTrip == sample);
                }
            }
        }
        std::printf("Protocol mutation controls: %zu cases\n",
                    256 * (requestSize + replySize + descriptionBytes.size()));
    }

    enum class ETestMessage : std::uint8_t
    {
        Value = 5
    };

    struct STestMessage
    {
        ETestMessage Kind;
        std::span<const std::byte> Bytes;
    };

    std::size_t TestPayloadSize(ETestMessage kind) noexcept
    {
        return kind == ETestMessage::Value ? 2 : 0;
    }

    void SessionMessages()
    {
        namespace messages = ue::instance::detail;
        constexpr std::string_view Protocol = "ue.instance.local";
        constexpr std::size_t Limit = 1024;
        const std::array bytes{std::byte{1}, std::byte{2}};
        const std::array payload{std::byte{5}, std::byte{1}, std::byte{2}};
        std::array<std::byte, FrameHeaderSize + Limit> reference{}, encoded{};
        const auto expected = EncodeFrame(
            {Protocol, BytesRepresentation, {1, 0, 0}, {1, 0, 0}, payload}, reference, Limit);
        const auto size = messages::EncodeSessionMessage<3>(ETestMessage::Value, bytes, 2, Protocol,
                                                            {1, 0, 0}, encoded, Limit);
        Check(expected && size && *expected == *size && encoded == reference);
        const auto frame = std::span{encoded}.first(*size);
        const auto decoded =
            messages::DecodeSessionMessage<STestMessage>(frame, Protocol, Limit, TestPayloadSize);
        Check(decoded && decoded->Kind == ETestMessage::Value && decoded->Bytes.size() == 2 &&
              decoded->Bytes[0] == bytes[0] && decoded->Bytes[1] == bytes[1]);
        const auto refused = [&](std::span<const std::byte> candidate, std::string_view protocol)
        {
            const auto result = messages::DecodeSessionMessage<STestMessage>(
                candidate, protocol, Limit, TestPayloadSize);
            Check(!result && result.error() == std::errc::protocol_error);
        };
        refused(frame, "ue.instance.remote");
        refused(frame.first(frame.size() - 1), Protocol);
        const auto encodeRefused = [&](std::size_t count)
        {
            const auto result = messages::EncodeSessionMessage<3>(
                ETestMessage::Value, bytes, count, Protocol, {1, 0, 0}, encoded, Limit);
            Check(!result && result.error() == std::errc::protocol_error);
            Check(encoded == reference);
        };
        encodeRefused(0);
        encodeRefused(1);
        const auto tooSmall = messages::EncodeSessionMessage<2>(
            ETestMessage::Value, bytes, 2, Protocol, {1, 0, 0}, encoded, Limit);
        Check(!tooSmall && tooSmall.error() == std::errc::protocol_error && encoded == reference);
        const auto checkFrame = [&](const SFrameView& view)
        {
            const auto length = EncodeFrame(view, encoded, Limit);
            Check(length.has_value());
            refused(std::span{encoded}.first(*length), Protocol);
        };
        checkFrame({Protocol, BytesRepresentation, {2, 0, 0}, {1, 0, 0}, payload});
        checkFrame({Protocol, BytesRepresentation, {1, 0, 0}, {2, 0, 0}, payload});
        checkFrame({Protocol, Utf8Representation, {1, 0, 0}, {1, 0, 0}, payload});
        checkFrame({Protocol, BytesRepresentation, {1, 0, 0}, {1, 0, 0}, {}});
        const std::array unknown{std::byte{3}, std::byte{1}, std::byte{2}};
        checkFrame({Protocol, BytesRepresentation, {1, 0, 0}, {1, 0, 0}, unknown});
        checkFrame(
            {Protocol, BytesRepresentation, {1, 0, 0}, {1, 0, 0}, std::span{payload}.first(2)});
        std::puts("Session message controls: OK");
    }

    void Representations()
    {
        constexpr auto bytes = EncodeUInt64(std::numeric_limits<std::uint64_t>::max());
        static_assert(bytes.front() == std::byte{0xff} && bytes.back() == std::byte{0xff});
        static_assert(EncodeUInt64(1500)[6] == std::byte{5});
        Check(DecodeUInt64(bytes) == std::numeric_limits<std::uint64_t>::max());
        Check(!DecodeUInt64(std::span{bytes}.first(7)));
        constexpr char text[] = "\x00\xc2\xa2\xe2\x82\xac\xf4\x8f\xbf\xbf";
        const auto valid = std::as_bytes(std::span{text}.first(sizeof(text) - 1));
        Check(IsUtf8(valid));
        Check(IsUtf8({}));
        const std::array overlong{std::byte{0xc0}, std::byte{0x80}};
        const std::array surrogate{std::byte{0xed}, std::byte{0xa0}, std::byte{0x80}};
        constexpr char high[] = "\xf4\x90\x80\x80";
        const auto tooHigh = std::as_bytes(std::span{high}.first(sizeof(high) - 1));
        Check(!IsUtf8(overlong) && !IsUtf8(surrogate) && !IsUtf8(tooHigh));
        Check(!IsUtf8(valid.first(valid.size() - 1)));
        const std::array invalidLead{std::byte{0x80}};
        const std::array overlongThree{std::byte{0xe0}, std::byte{0x9f}, std::byte{0xbf}};
        const std::array overlongFour{std::byte{0xf0}, std::byte{0x8f}, std::byte{0xbf},
                                      std::byte{0xbf}};
        const std::array badTail{std::byte{0xe2}, std::byte{0x82}, std::byte{0x41}};
        const std::array truncated{std::byte{0xf0}, std::byte{0x90}};
        const std::array firstThree{std::byte{0xe0}, std::byte{0xa0}, std::byte{0x80}};
        const std::array firstFour{std::byte{0xf0}, std::byte{0x90}, std::byte{0x80},
                                   std::byte{0x80}};
        Check(!IsUtf8(invalidLead) && !IsUtf8(overlongThree) && !IsUtf8(overlongFour) &&
              !IsUtf8(badTail) && !IsUtf8(truncated));
        Check(IsUtf8(firstThree) && IsUtf8(firstFour));
        Check(ValidatePayload({"x.y", Utf8Representation, {1, 0, 0}, {1, 0, 0}, valid}, Accept)
                  .has_value());
        const SFrameView badText{"x.y", Utf8Representation, {1, 0, 0}, {1, 0, 0}, surrogate};
        const SFrameView badInteger{"x.y", UInt64Representation, {1, 0, 0}, {1, 0, 0}, valid};
        const SFrameView badRepresentation{"x.y", BytesRepresentation, {1, 0, 0}, {2, 0, 0}, {}};
        const SFrameView badSemantic{"x.y", BytesRepresentation, {2, 0, 0}, {1, 0, 0}, {}};
        Check(!ValidatePayload(badText, Accept));
        Check(!ValidatePayload(badInteger, Accept));
        Check(!ValidatePayload(badRepresentation, Accept));
        Check(!ValidatePayload(badSemantic, Accept));
    }
} // namespace

int main()
{
    Framing();
    SizeAndDescriptorControls();
    MultiByteMutations();
    Representations();
    ProtocolMutations();
    SessionMessages();
    std::puts("Boundary frame: OK");
}
