#include "BoundaryWorkload.hpp"

#include <ue/boundary/Frame.hpp>

#include <algorithm>
#include <string_view>

namespace ue::benchmarks::boundary_workload
{
    namespace
    {
        constexpr char Prefix[] = "\x55\x45\x42\x46\x00\x01\x00\x00\x00\x00\x00\x45"
                                  "\x00\x0c\x00\x15\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00"
                                  "\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00"
                                  "test.counter"
                                  "ue.boundary.uint64_be";
        static_assert(sizeof(Prefix) - 1 + Scalar{}.size() == Packet{}.size());

        bool Accept(const boundary::SFrameView& frame, void*) noexcept
        {
            return frame.SemanticId == "test.counter" &&
                   frame.RepresentationId == boundary::UInt64Representation &&
                   frame.SemanticVersion.Major == 1 && frame.SemanticVersion.Minor == 0 &&
                   frame.SemanticVersion.Patch == 0 && frame.RepresentationVersion.Major == 1 &&
                   frame.RepresentationVersion.Minor == 0 && frame.RepresentationVersion.Patch == 0;
        }

        boundary::SLocalTransferProgress Native(boundary::LocalEndpoint& endpoint, void* data,
                                                std::size_t size, bool write,
                                                execution::OptionalDeadline deadline) noexcept
        {
#if defined(_WIN32)
            return boundary::detail::WindowsTransfer(endpoint.Native(), data, size, write, {},
                                                     deadline);
#elif defined(__linux__)
            return boundary::detail::LinuxTransfer(endpoint.Native(), data, size, write, {},
                                                   deadline);
#else
            (void)endpoint;
            (void)data;
            (void)size;
            (void)write;
            (void)deadline;
            return boundary::detail::Failed(std::make_error_code(std::errc::not_supported));
#endif
        }
    } // namespace

    void ReferenceEncodeScalar(std::uint64_t value, Scalar& output) noexcept
    {
        for (std::size_t i = 0; i < output.size(); ++i)
            output[i] = static_cast<std::byte>((value >> (56U - 8U * i)) & 0xffU);
    }

    std::uint64_t ReferenceDecodeScalar(const Scalar& input) noexcept
    {
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < input.size(); ++i)
            value |= std::to_integer<std::uint64_t>(input[i]) << (56U - 8U * i);
        return value;
    }

    void EngineEncodeScalar(std::uint64_t value, Scalar& output) noexcept
    {
        output = boundary::EncodeUInt64(value);
    }

    std::uint64_t EngineDecodeScalar(const Scalar& input) noexcept
    {
        return boundary::DecodeUInt64(input).value();
    }

    // Independent specialized fixed-schema reference. All prefix bytes
    // (including identities and versions) are checked, not just the value.
    bool ReferenceEncodeFrame(std::uint64_t value, Packet& output) noexcept
    {
        const auto prefix = std::as_bytes(std::span{Prefix}.first(sizeof(Prefix) - 1));
        std::copy(prefix.begin(), prefix.end(), output.begin());
        Scalar scalar{};
        ReferenceEncodeScalar(value, scalar);
        std::copy(scalar.begin(), scalar.end(), output.begin() + prefix.size());
        return true;
    }

    std::optional<std::uint64_t> ReferenceDecodeFrame(const Packet& input) noexcept
    {
        const auto prefix = std::as_bytes(std::span{Prefix}.first(sizeof(Prefix) - 1));
        if (!std::equal(prefix.begin(), prefix.end(), input.begin()))
            return std::nullopt;
        Scalar scalar{};
        std::copy(input.begin() + prefix.size(), input.end(), scalar.begin());
        return ReferenceDecodeScalar(scalar);
    }

    bool EngineEncodeFrame(std::uint64_t value, Packet& output) noexcept
    {
        const auto scalar = boundary::EncodeUInt64(value);
        const boundary::SFrameView frame{
            "test.counter", boundary::UInt64Representation, {1, 0, 0}, {1, 0, 0}, scalar};
        return boundary::EncodeFrame(frame, output) == output.size();
    }

    std::optional<std::uint64_t> EngineDecodeFrame(const Packet& input) noexcept
    {
        const auto frame = boundary::DecodeFrame(input);
        if (!frame || !boundary::ValidatePayload(*frame, Accept))
            return std::nullopt;
        const auto value = boundary::DecodeUInt64(frame->Payload);
        return value ? std::optional<std::uint64_t>{*value} : std::nullopt;
    }

    boundary::SLocalTransferProgress ReferenceWrite(boundary::LocalEndpoint& endpoint,
                                                    std::span<const std::byte> input,
                                                    execution::OptionalDeadline deadline) noexcept
    {
        return Native(endpoint, const_cast<std::byte*>(input.data()), input.size(), true, deadline);
    }

    boundary::SLocalTransferProgress ReferenceRead(boundary::LocalEndpoint& endpoint,
                                                   std::span<std::byte> output,
                                                   execution::OptionalDeadline deadline) noexcept
    {
        return Native(endpoint, output.data(), output.size(), false, deadline);
    }
} // namespace ue::benchmarks::boundary_workload
