// Independent native contribution, statically linked through the bounded C ABI.
#include "../../src/interop/BoundedContribution.h"
#include "../../src/interop/BoundedData.hpp"

#include <array>
#include <cstring>

namespace
{
    constexpr std::array<std::string_view, 2> Inputs{"sample.measurements", "sample.logs"};
    constexpr std::array<std::string_view, 2> Offers{"sample.validate_ms", "sample.validate_logs"};

    bool ValidRows(std::span<const std::byte> data) noexcept
    {
        if (!ue::boundary::IsUtf8(data))
        {
            return false;
        }
        if (data.empty())
        {
            return true;
        }
        auto text = std::string_view{reinterpret_cast<const char*>(data.data()), data.size()};
        if (text.starts_with("\xef\xbb\xbf"))
        {
            return false;
        }
        std::size_t rows = 0;
        bool crlf = false;
        while (!text.empty())
        {
            const auto end = text.find('\n');
            auto row = text.substr(0, end);
            if (end != text.npos)
            {
                const auto cr = row.ends_with('\r');
                if (rows && cr != crlf)
                {
                    return false;
                }
                crlf = cr;
                if (cr)
                {
                    row.remove_suffix(1);
                }
            }
            if (row.empty() || ++rows > ue::interop::MaximumRecordCount ||
                std::ranges::any_of(
                    row, [](char c)
                    { return (static_cast<unsigned char>(c) < 32 && c != '\t') || c == 127; }))
            {
                return false;
            }
            if (end == text.npos)
            {
                break;
            }
            text.remove_prefix(end + 1);
        }
        return true;
    }
} // namespace

ue_abi_status UE_ABI_CALL ue_extension_bounded_query(void* instance, uint32_t major, uint32_t minor,
                                                     uint32_t capacity,
                                                     ue_contribution_query_result* output) noexcept
{
    if (!instance || !output)
    {
        return UE_ABI_INVALID_ARGUMENT;
    }
    if (major != 1 || minor != 0)
    {
        return UE_ABI_INCOMPATIBLE_VERSION;
    }
    if (capacity < sizeof(*output))
    {
        return UE_ABI_INSUFFICIENT_CAPACITY;
    }
    *output = {UE_CONTRIBUTION_QUERY_V1_SIZE, 1, 0, 2};
    return UE_ABI_OK;
}

ue_abi_status UE_ABI_CALL ue_extension_bounded_describe(
    void* instance, uint32_t index, uint32_t capacity, ue_contribution_description* output) noexcept
{
    if (!instance || !output || index >= Offers.size())
    {
        return UE_ABI_INVALID_ARGUMENT;
    }
    if (capacity < sizeof(*output))
    {
        return UE_ABI_INSUFFICIENT_CAPACITY;
    }
    ue_contribution_description desc{};
    desc.struct_size = UE_CONTRIBUTION_DESCRIPTION_V1_SIZE;
    desc.profile = UE_BOUNDED_PROFILE;
    desc.version_major = desc.contract_major = 1;
    const auto id = Offers[index];
    std::memcpy(desc.id, id.data(), id.size());
    std::memcpy(desc.contract_id, id.data(), id.size());
    std::memcpy(desc.kind, "sample.validator", sizeof("sample.validator"));
    *output = desc;
    return UE_ABI_OK;
}

ue_abi_status UE_ABI_CALL ue_extension_bounded_invoke(void* instance, uint32_t index,
                                                      const uint8_t* input, uint32_t size,
                                                      uint8_t* output, uint32_t capacity,
                                                      uint32_t* written) noexcept
{
    if (!instance || !input || !output || !written || *written || index >= Inputs.size() ||
        size > UE_BOUNDED_FRAME_CAPACITY)
    {
        return UE_ABI_INVALID_ARGUMENT;
    }
    const ue::interop::SExpectedValue expected{
        Inputs[index], {1, 0, 0}, ue::interop::ERepresentation::Bytes, {1, 0, 0}};
    const auto frame = ue::interop::InspectValue(std::as_bytes(std::span{input, size}), expected);
    if (!frame || !ValidRows(frame->Payload))
    {
        return UE_ABI_INVALID_ARGUMENT;
    }
    if (capacity < size)
    {
        return UE_ABI_INSUFFICIENT_CAPACITY;
    }
    std::memcpy(output, input, size);
    *written = size;
    return UE_ABI_OK;
}
