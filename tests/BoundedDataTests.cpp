#include "Check.hpp"

#include "interop/BoundedData.hpp"

#if defined(UE_ALLOCATION_FAILURE_INJECTION)
#include "AllocationTracking.hpp"
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    namespace interop = ue::interop;
    namespace boundary = ue::boundary;
    using ue::tests::Check;

    constexpr std::byte Sentinel{0xa5};
    constexpr auto MaximumInteger = std::numeric_limits<std::uint64_t>::max();
    constexpr interop::SExpectedValue Bytes{"sample.input", {1, 0, 0},
                                            interop::ERepresentation::Bytes, {1, 0, 0}};
    constexpr interop::SExpectedValue Text{"sample.input", {1, 0, 0},
                                           interop::ERepresentation::Utf8, {1, 0, 0}};
    constexpr interop::SExpectedValue Batch{"sample.records", {1, 0, 0},
                                            interop::ERepresentation::KeyedUInt64, {1, 0, 0}};

    void Require(bool condition, std::string_view description)
    {
        if (!Check(condition, description))
        {
            std::abort();
        }
    }

    template <typename ValueType>
    void RequireError(const ue::TResult<ValueType>& result, std::errc error)
    {
        Require(!result && result.error() == std::make_error_code(error), "exact error");
    }

    boundary::SFrameView Frame(const interop::SExpectedValue& expected,
                              std::string_view representation, std::span<const std::byte> payload)
    {
        return {expected.SemanticId, representation, expected.SemanticVersion,
                expected.RepresentationVersion, payload};
    }

    void TestRecords()
    {
        constexpr std::array records{interop::SRecordView{"A", 12},
                                     interop::SRecordView{"A", 8},
                                     interop::SRecordView{"B", 3}};
        constexpr std::array<unsigned char, 32> golden{
            0, 3, 1, 65, 0, 0, 0, 0, 0, 0, 0, 12, 1, 65, 0, 0,
            0, 0, 0, 0, 0, 8, 1, 66, 0, 0, 0, 0, 0, 0, 0, 3};
        const auto wire = std::as_bytes(std::span{golden});
        std::array<std::byte, 33> output{};
        output.fill(Sentinel);
        Require(interop::EncodeRecords(records, output) == wire.size(), "encode golden records");
        Require(std::ranges::equal(std::span{output}.first(wire.size()), wire),
                "independent golden bytes");
        Require(output.back() == Sentinel, "trailing capacity preserved");
        std::array<interop::SRecordView, 4> decoded{};
        decoded.fill({"sentinel", 99});
        Require(interop::DecodeRecords(wire, decoded) == records.size(), "decode golden records");
        for (std::size_t index = 0; index < records.size(); ++index)
        {
            Require(decoded[index].Key == records[index].Key &&
                        decoded[index].Value == records[index].Value,
                    "ordered repeated keys and values");
        }
        Require(decoded.back().Key == "sentinel" && decoded.back().Value == 99,
                "unused record untouched");
        for (std::size_t size = 0; size < wire.size(); ++size)
        {
            decoded.fill({"sentinel", 99});
            Require(!interop::DecodeRecords(wire.first(size), decoded), "every truncation refused");
            Require(std::ranges::all_of(decoded, [](const auto& record) {
                        return record.Key == "sentinel" && record.Value == 99;
                    }),
                    "decode refusal leaves all records untouched");
        }
        RequireError(interop::InspectRecords(output), std::errc::invalid_argument);
        output.fill(Sentinel);
        RequireError(interop::EncodeRecords(records, std::span{output}.first(31)),
                     std::errc::message_size);
        Require(std::ranges::all_of(output, [](auto byte) { return byte == Sentinel; }),
                "short output remains unchanged");
        RequireError(interop::DecodeRecords(wire, std::span{decoded}.first(2)),
                     std::errc::message_size);
        Require(interop::EncodeRecords({}, output) == 2, "empty batch");
        Require(output[0] == std::byte{0} && output[1] == std::byte{0}, "empty golden bytes");
        Require(interop::InspectRecords(std::span{output}.first(2)) == 0, "empty decode");
        RequireError(interop::InspectRecords({}), std::errc::invalid_argument);

        std::array<interop::SRecordView, 129> maximum{};
        const std::string key(33, 'k');
        maximum.fill({std::string_view{key}.substr(0, 32), MaximumInteger});
        std::array<std::byte, interop::MaximumBatchSize + 1> buffer{};
        for (const std::size_t count : {127U, 128U})
        {
            for (const std::size_t length : {1U, 31U, 32U})
            {
                maximum.fill({std::string_view{key}.substr(0, length), MaximumInteger});
                const auto size = 2 + count * (9 + length);
                Require(interop::EncodeRecords(std::span{maximum}.first(count), buffer) == size,
                        "combined record limits");
                Require(interop::InspectRecords(std::span{buffer}.first(size)) == count,
                        "combined record decode");
                std::array<interop::SRecordView, 128> views{};
                Require(interop::DecodeRecords(std::span{buffer}.first(size), views) == count,
                        "maximum integer decode");
                Require(views[count - 1].Value == MaximumInteger, "full unsigned range");
            }
        }
        RequireError(interop::RecordPayloadSize(maximum), std::errc::message_size);
        maximum[0].Key = key;
        RequireError(interop::RecordPayloadSize(std::span{maximum}.first(1)),
                     std::errc::message_size);
        maximum[0].Key = "";
        RequireError(interop::RecordPayloadSize(std::span{maximum}.first(1)),
                     std::errc::invalid_argument);
        maximum[0].Key = std::string_view{"\xc0\x80", 2};
        RequireError(interop::RecordPayloadSize(std::span{maximum}.first(1)),
                     std::errc::invalid_argument);
        maximum[0].Key = std::string_view{"\xc3\xa9\0", 3};
        Require(interop::EncodeRecords(std::span{maximum}.first(1), buffer) == 14,
                "multibyte key and embedded NUL");
        Require(interop::DecodeRecords(std::span{buffer}.first(14), decoded) == 1 &&
                    decoded[0].Key == maximum[0].Key,
                "exact UTF-8 bytes");
        buffer[3] = std::byte{0xff};
        RequireError(interop::InspectRecords(std::span{buffer}.first(14)),
                     std::errc::invalid_argument);
        buffer[0] = std::byte{0};
        buffer[1] = std::byte{129};
        RequireError(interop::InspectRecords(std::span{buffer}.first(14)),
                     std::errc::message_size);
        buffer[1] = std::byte{1};
        buffer[2] = std::byte{0};
        RequireError(interop::InspectRecords(std::span{buffer}.first(11)),
                     std::errc::invalid_argument);
        buffer[2] = std::byte{33};
        RequireError(interop::InspectRecords(std::span{buffer}.first(11)),
                     std::errc::message_size);

        output.fill(std::byte{65});
        const interop::SRecordView alias{
            std::string_view{reinterpret_cast<const char*>(output.data()), 1}, 1};
        RequireError(interop::EncodeRecords(std::span{&alias, 1}, output),
                     std::errc::invalid_argument);
        Require(std::ranges::all_of(output, [](auto byte) { return byte == std::byte{65}; }),
                "overlap refused without writes");
    }

    void TestValues()
    {
        std::array<std::byte, interop::MaximumValueSize + 1> payload{};
        std::array<std::byte, interop::MaximumValueSize + 551> output{};
        for (std::size_t index = 0; index < payload.size(); ++index)
        {
            payload[index] = static_cast<std::byte>(index % 256);
        }
        for (const std::size_t size : {0U, 256U, 8191U, 8192U})
        {
            const auto data = std::span{payload}.first(size);
            const auto frame = Frame(Bytes, boundary::BytesRepresentation, data);
            output.fill(Sentinel);
            const auto encoded = interop::EncodeValue(frame, Bytes, output);
            Require(encoded.has_value() && output[*encoded] == Sentinel, "opaque frame capacity");
            const auto view = interop::InspectValue(std::span{output}.first(*encoded), Bytes);
            Require(view && std::ranges::equal(view->Payload, data), "all opaque bytes preserved");
            auto owned = interop::CopyValue(frame, Bytes);
            Require(owned.has_value(), "validated owned frame");
            auto moved = std::move(*owned);
            const auto retained = interop::InspectValue(moved, Bytes);
            Require(retained && retained->SemanticId == Bytes.SemanticId &&
                        std::ranges::equal(retained->Payload, data),
                    "reacquired owned identities and payload");
            output.fill(Sentinel);
            RequireError(interop::EncodeValue(frame, Bytes, std::span{output}.first(*encoded - 1)),
                         std::errc::message_size);
            Require(std::ranges::all_of(output, [](auto byte) { return byte == Sentinel; }),
                    "short frame output unchanged");
        }
        RequireError(interop::ValidateValue(Frame(Bytes, boundary::BytesRepresentation, payload),
                                            Bytes),
                     std::errc::message_size);
        payload.fill(std::byte{65});
        payload[0] = std::byte{0};
        for (const std::size_t size : {0U, 8191U, 8192U})
        {
            const auto frame = Frame(Text, boundary::Utf8Representation,
                                     std::span{payload}.first(size));
            const auto encoded = interop::EncodeValue(frame, Text, output);
            Require(encoded.has_value(), "UTF-8 including embedded NUL");
            const auto decoded = interop::InspectValue(std::span{output}.first(*encoded), Text);
            Require(decoded && std::ranges::equal(decoded->Payload, frame.Payload),
                    "UTF-8 bytes preserved");
        }
        RequireError(interop::ValidateValue(Frame(Text, boundary::Utf8Representation, payload),
                                            Text),
                     std::errc::message_size);
        payload[0] = std::byte{0xff};
        auto frame = Frame(Text, boundary::Utf8Representation, std::span{payload}.first(1));
        RequireError(interop::ValidateValue(frame, Text), std::errc::invalid_argument);
        frame = Frame(Bytes, boundary::BytesRepresentation, std::span{payload}.first(1));
        RequireError(interop::ValidateValue(frame, Text), std::errc::invalid_argument);
        frame.SemanticId = "other.input";
        RequireError(interop::ValidateValue(frame, Bytes), std::errc::invalid_argument);
        frame.SemanticId = Bytes.SemanticId;
        frame.SemanticVersion = {2, 0, 0};
        RequireError(interop::ValidateValue(frame, Bytes), std::errc::protocol_not_supported);
        frame.SemanticVersion = Bytes.SemanticVersion;
        frame.RepresentationVersion = {1, 1, 0};
        RequireError(interop::ValidateValue(frame, Bytes), std::errc::protocol_not_supported);
        frame.RepresentationVersion = Bytes.RepresentationVersion;
        frame.Payload = std::span{output}.first(1);
        RequireError(interop::EncodeValue(frame, Bytes, output), std::errc::invalid_argument);

        const std::array empty{std::byte{0}, std::byte{0}};
        const auto batch = Frame(Batch, interop::KeyedUInt64Representation, empty);
        const auto size = interop::EncodeValue(batch, Batch, output);
        Require(size.has_value(), "custom batch frame");
        Require(interop::InspectValue(std::span{output}.first(*size), Batch).has_value(),
                "explicit batch association");
        for (std::size_t length = 0; length < *size; ++length)
        {
            Require(!interop::InspectValue(std::span{output}.first(length), Batch),
                    "truncated frame refused");
        }
        Require(!interop::InspectValue(std::span{output}.first(*size + 1), Batch),
                "trailing frame bytes refused");
        RequireError(interop::ValidateValue(Frame(Batch, interop::KeyedUInt64Representation, {}),
                                            Batch),
                     std::errc::invalid_argument);

        // Owned values must not borrow temporary identity or payload storage.
        std::vector<std::byte> owned;
        {
            const std::string semantic = "sample.temporary";
            const std::array data{std::byte{42}};
            const interop::SExpectedValue expected{semantic, {1, 0, 0},
                                                   interop::ERepresentation::Bytes, {1, 0, 0}};
            auto result = interop::CopyValue(Frame(expected, boundary::BytesRepresentation, data),
                                             expected);
            Require(result.has_value(), "temporary inputs copied");
            owned = std::move(*result);
        }
        const interop::SExpectedValue expected{"sample.temporary", {1, 0, 0},
                                               interop::ERepresentation::Bytes, {1, 0, 0}};
        const auto retained = interop::InspectValue(owned, expected);
        Require(retained && retained->SemanticId == expected.SemanticId &&
                    retained->Payload.size() == 1 && retained->Payload[0] == std::byte{42},
                "owned storage survives source destruction");
    }

#if defined(UE_ALLOCATION_FAILURE_INJECTION)
    void TestAllocations()
    {
        using ue::benchmarks::AllocationScope;
        using ue::benchmarks::SAllocationStats;
        std::array<std::byte, 8192> payload{};
        std::array<std::byte, 8750> output{};
        const auto frame = Frame(Bytes, boundary::BytesRepresentation, payload);
        SAllocationStats borrowed{};
        {
            const AllocationScope tracking(borrowed);
            const auto size = interop::EncodeValue(frame, Bytes, output);
            Require(size.has_value(), "borrowed encode");
            Require(interop::InspectValue(std::span{output}.first(*size), Bytes).has_value(),
                    "borrowed decode");
        }
        Require(borrowed.Allocations == 0, "borrowed path has no allocation");
        SAllocationStats owned{};
        {
            const AllocationScope tracking(owned);
            const auto result = interop::CopyValue(frame, Bytes);
            Require(result.has_value(), "positive allocation control");
        }
        Require(owned.Allocations == 1 && owned.Deallocations == 1, "one owned allocation");
        SAllocationStats failure{};
        failure.FailOnAttempt = 1;
        {
            const AllocationScope tracking(failure);
            RequireError(interop::CopyValue(frame, Bytes), std::errc::not_enough_memory);
        }
        Require(failure.InjectedFailures == 1 && failure.Allocations == 0,
                "injected failure without published value");
        SAllocationStats invalid{};
        {
            const AllocationScope tracking(invalid);
            RequireError(interop::CopyValue(frame, Text), std::errc::invalid_argument);
        }
        Require(invalid.Attempts == 0, "refusal before allocation");
    }
#endif
} // namespace

int main()
{
    TestRecords();
    TestValues();
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
    TestAllocations();
#endif
    return 0;
}
