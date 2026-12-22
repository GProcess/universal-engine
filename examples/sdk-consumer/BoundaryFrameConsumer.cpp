#include <ue/boundary/Frame.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <span>
#include <string>
#include <type_traits>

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

    constexpr std::array<std::byte, 47> Golden{
        std::byte{0x55}, std::byte{0x45}, std::byte{0x42}, std::byte{0x46},
        std::byte{0}, std::byte{1}, std::byte{0}, std::byte{0},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{35},
        std::byte{0}, std::byte{3}, std::byte{0}, std::byte{3},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{1},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{2},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{3},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{4},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{5},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{6},
        std::byte{0x78}, std::byte{0x2e}, std::byte{0x79},
        std::byte{0x7a}, std::byte{0x2e}, std::byte{0x77}, std::byte{5}};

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

    void Representations()
    {
        constexpr auto bytes = EncodeUInt64(std::numeric_limits<std::uint64_t>::max());
        static_assert(bytes.front() == std::byte{0xff} && bytes.back() == std::byte{0xff});
        static_assert(EncodeUInt64(1500)[6] == std::byte{5});
        Check(DecodeUInt64(bytes) == std::numeric_limits<std::uint64_t>::max());
        Check(!DecodeUInt64(std::span{bytes}.first(7)));
        const std::array valid{std::byte{0}, std::byte{0xc2}, std::byte{0xa2},
                               std::byte{0xe2}, std::byte{0x82}, std::byte{0xac},
                               std::byte{0xf4}, std::byte{0x8f}, std::byte{0xbf}, std::byte{0xbf}};
        Check(IsUtf8(valid));
        Check(IsUtf8({}));
        const std::array overlong{std::byte{0xc0}, std::byte{0x80}};
        const std::array surrogate{std::byte{0xed}, std::byte{0xa0}, std::byte{0x80}};
        const std::array tooHigh{std::byte{0xf4}, std::byte{0x90}, std::byte{0x80}, std::byte{0x80}};
        Check(!IsUtf8(overlong) && !IsUtf8(surrogate) && !IsUtf8(tooHigh));
        Check(!IsUtf8(std::span{valid}.first(valid.size() - 1)));
        Check(ValidatePayload({"x.y", Utf8Representation, {1, 0, 0}, {1, 0, 0}, valid}, Accept)
                  .has_value());
        Check(!ValidatePayload({"x.y", Utf8Representation, {1, 0, 0}, {1, 0, 0}, surrogate},
                               Accept));
        Check(!ValidatePayload({"x.y", UInt64Representation, {1, 0, 0}, {1, 0, 0}, valid},
                               Accept));
        Check(!ValidatePayload({"x.y", BytesRepresentation, {1, 0, 0}, {2, 0, 0}, {}},
                               Accept));
        Check(!ValidatePayload({"x.y", BytesRepresentation, {2, 0, 0}, {1, 0, 0}, {}},
                               Accept));
    }
} // namespace

int main()
{
    Framing();
    Representations();
    std::puts("Boundary frame: OK");
}
