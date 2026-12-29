#include "../../src/interop/BoundedContribution.h"
#include "../../src/interop/BoundedData.hpp"

#include <array>
#include <cstdlib>
#include <memory>
#include <string>

namespace
{
    void Check(bool success)
    {
        if (!success)
        {
            std::abort();
        }
    }

    struct Buffers
    {
        std::array<std::byte, UE_BOUNDED_FRAME_CAPACITY> Input{};
        std::array<std::uint8_t, UE_BOUNDED_FRAME_CAPACITY> Output{};
    };

    void Validate(Buffers& buffers, std::string_view text, bool accepted)
    {
        namespace io = ue::interop;
        constexpr io::SExpectedValue type{
            "sample.logs", {1, 0, 0}, io::ERepresentation::Bytes, {1, 0, 0}};
        const auto size = static_cast<std::uint32_t>(
            io::EncodeValue({type.SemanticId, ue::boundary::BytesRepresentation,
                             type.SemanticVersion, type.RepresentationVersion,
                             std::as_bytes(std::span{text})},
                            type, buffers.Input)
                .value());
        auto& output = buffers.Output;
        output.fill(0x5a);
        const auto* input = reinterpret_cast<const std::uint8_t*>(buffers.Input.data());
        std::uint32_t written = 0;
        const auto call = [&](std::uint32_t index, std::uint32_t capacity)
        {
            return ue_extension_bounded_invoke(&buffers, index, input, size, output.data(),
                                               capacity, &written);
        };
        Check(call(0, size) == UE_ABI_INVALID_ARGUMENT);
        if (accepted)
        {
            Check(call(1, size - 1) == UE_ABI_INSUFFICIENT_CAPACITY);
        }
        Check(!written && std::ranges::all_of(output, [](auto b) { return b == 0x5a; }));
        Check(call(1, size) == (accepted ? UE_ABI_OK : UE_ABI_INVALID_ARGUMENT));
        Check(written == (accepted ? size : 0U));
        Check(std::equal(input, input + written, output.begin()));
        Check(std::ranges::all_of(std::span{output}.subspan(written),
                                  [](auto b) { return b == 0x5a; }));
    }
} // namespace

int main()
{
    auto buffers = std::make_unique<Buffers>();
    ue_contribution_query_result query{};
    Check(ue_extension_bounded_query(nullptr, 1, 0, sizeof(query), &query) ==
          UE_ABI_INVALID_ARGUMENT);
    Check(ue_extension_bounded_query(buffers.get(), 2, 0, sizeof(query), &query) ==
          UE_ABI_INCOMPATIBLE_VERSION);
    Check(ue_extension_bounded_query(buffers.get(), 1, 0, sizeof(query) - 1, &query) ==
          UE_ABI_INSUFFICIENT_CAPACITY);
    Check(ue_extension_bounded_query(buffers.get(), 1, 0, sizeof(query), &query) == UE_ABI_OK &&
          query.count == 2);
    ue_contribution_description desc{};
    Check(ue_extension_bounded_describe(buffers.get(), 2, sizeof(desc), &desc) ==
          UE_ABI_INVALID_ARGUMENT);
    Check(ue_extension_bounded_describe(buffers.get(), 1, sizeof(desc) - 1, &desc) ==
          UE_ABI_INSUFFICIENT_CAPACITY);
    Check(ue_extension_bounded_describe(buffers.get(), 1, sizeof(desc), &desc) == UE_ABI_OK);
    Check(std::string_view{desc.id} == "sample.validate_logs");
    Validate(*buffers, "", true);
    Validate(*buffers, "a\r\nb\r\n", true);
    Validate(*buffers, "a\nb", true);
    Validate(*buffers, "\xc3\xa9\tx", true);
    Validate(*buffers, std::string(8192, 'x'), true);
    Validate(*buffers, "\xef\xbb\xbf", false);
    Validate(*buffers, "\xc0\x80", false);
    Validate(*buffers, "a\r", false);
    Validate(*buffers, "x\r\ny\n", false);
    Validate(*buffers, "x\n\n", false);
    Validate(*buffers, {"x\0y", 3}, false);
    std::string rows;
    for (std::size_t i = 0; i < 128; ++i)
    {
        rows += "x\n";
    }
    Validate(*buffers, rows, true);
    Validate(*buffers, rows + "x", false);
    return EXIT_SUCCESS;
}
