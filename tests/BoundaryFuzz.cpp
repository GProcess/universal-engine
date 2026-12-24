#include <ue/boundary/Frame.hpp>
#include <ue/process/ExternalProtocol.hpp>
#include <ue/resource/ReadProtocol.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

#if defined(UE_FUZZ_SEED_GENERATOR)
#include <filesystem>
#include <fstream>
#endif

namespace
{
    namespace boundary = ue::boundary;
    namespace resource = ue::resource;
    namespace wire = ue::process::interaction;

    constexpr std::size_t MaximumInput = 1024;
    constexpr resource::SReadRequest Request{{17, 29, 1}, 4};

    void Require(bool condition)
    {
        if (!condition)
            std::abort();
    }

    void RoundTrip(std::span<const std::byte> bytes)
    {
        if (const auto frame = boundary::DecodeFrame(bytes, MaximumInput))
        {
            std::array<std::byte, MaximumInput + boundary::FrameHeaderSize> encoded{};
            const auto size = boundary::EncodeFrame(*frame, encoded, MaximumInput);
            Require(size && *size == bytes.size() &&
                    std::ranges::equal(std::span{encoded}.first(*size), bytes));
        }
        if (const auto request = resource::DecodeReadRequest(bytes))
        {
            std::array<std::byte, resource::ReadFrameCapacity> encoded{};
            const auto size = resource::EncodeReadRequest(*request, encoded);
            Require(size && *size == bytes.size() &&
                    std::ranges::equal(std::span{encoded}.first(*size), bytes));
        }
        if (const auto reply = resource::DecodeReadReply(bytes, Request))
        {
            std::array<std::byte, resource::ReadFrameCapacity> encoded{};
            const auto size = resource::EncodeReadReply(*reply, encoded);
            Require(reply->Identity == Request.Identity && reply->Bytes.size() <= Request.Count &&
                    size && *size == bytes.size() &&
                    std::ranges::equal(std::span{encoded}.first(*size), bytes));
        }
        if (const auto description = wire::DecodeDescription(bytes))
        {
            std::array<std::byte, wire::DescriptionSize> encoded{};
            Require(wire::EncodeDescription(*description, encoded).has_value() &&
                    std::ranges::equal(encoded, bytes));
        }
    }

#if defined(UE_FUZZ_SEED_GENERATOR)
    void Save(const std::filesystem::path& path, std::span<const std::byte> bytes)
    {
        RoundTrip(bytes);
        std::ofstream output{path, std::ios::binary};
        output.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        output.close();
        Require(output.good());
    }
#endif
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    if (size <= MaximumInput)
        RoundTrip(std::as_bytes(std::span{data, size}));
    return 0;
}

#if defined(UE_FUZZ_SEED_GENERATOR)
int main(int argc, char** argv)
{
    Require(argc == 2);
    const std::filesystem::path directory{argv[1]};
    std::filesystem::create_directories(directory);
    const std::array payload{std::byte{1}, std::byte{2}};
    std::array<std::byte, MaximumInput> frame{};
    const auto frameSize =
        boundary::EncodeFrame({"x.y", "z.w", {1, 2, 3}, {4, 5, 6}, payload}, frame, MaximumInput);
    Require(frameSize.has_value());
    const auto frameBytes = std::span{frame}.first(*frameSize);
    Require(boundary::DecodeFrame(frameBytes, MaximumInput).has_value());
    Save(directory / "frame", frameBytes);

    std::array<std::byte, resource::ReadFrameCapacity> read{};
    const auto requestSize = resource::EncodeReadRequest(Request, read);
    Require(requestSize.has_value());
    Require(resource::DecodeReadRequest(std::span{read}.first(*requestSize)).has_value());
    Save(directory / "read-request", std::span{read}.first(*requestSize));
    const auto replySize = resource::EncodeReadReply({Request.Identity, payload}, read);
    Require(replySize.has_value());
    Require(resource::DecodeReadReply(std::span{read}.first(*replySize), Request).has_value());
    Save(directory / "read-reply", std::span{read}.first(*replySize));

    std::array<std::byte, wire::DescriptionSize> description{};
    Require(wire::EncodeDescription({wire::EProfile::ProtectedScalar,
                                     {1, 0, 0},
                                     {1, 0, 0},
                                     "example.operation",
                                     "example.kind",
                                     "example.contract"},
                                    description)
                .has_value());
    Require(wire::DecodeDescription(description).has_value());
    Save(directory / "description", description);
    Require(!boundary::DecodeFrame({}) && !resource::DecodeReadRequest({}) &&
            !resource::DecodeReadReply({}, Request) && !wire::DecodeDescription({}));
    return EXIT_SUCCESS;
}
#endif
