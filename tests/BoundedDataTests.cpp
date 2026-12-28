#include "Check.hpp"

#include "interop/ExplicitAdapters.hpp"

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
    constexpr interop::SExpectedValue Bytes{
        "sample.input", {1, 0, 0}, interop::ERepresentation::Bytes, {1, 0, 0}};
    constexpr interop::SExpectedValue Text{
        "sample.input", {1, 0, 0}, interop::ERepresentation::Utf8, {1, 0, 0}};
    constexpr interop::SExpectedValue Batch{
        "sample.records", {1, 0, 0}, interop::ERepresentation::KeyedUInt64, {1, 0, 0}};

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
        constexpr std::array records{interop::SRecordView{"A", 12}, interop::SRecordView{"A", 8},
                                     interop::SRecordView{"B", 3}};
        constexpr std::array<unsigned char, 32> golden{0,  3,  1,  65, 0, 0, 0, 0, 0, 0, 0,
                                                       12, 1,  65, 0,  0, 0, 0, 0, 0, 0, 8,
                                                       1,  66, 0,  0,  0, 0, 0, 0, 0, 3};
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
            Require(std::ranges::all_of(decoded, [](const auto& record)
                                        { return record.Key == "sentinel" && record.Value == 99; }),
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
        RequireError(interop::InspectRecords(std::span{buffer}.first(14)), std::errc::message_size);
        buffer[1] = std::byte{1};
        buffer[2] = std::byte{0};
        RequireError(interop::InspectRecords(std::span{buffer}.first(11)),
                     std::errc::invalid_argument);
        buffer[2] = std::byte{33};
        RequireError(interop::InspectRecords(std::span{buffer}.first(11)), std::errc::message_size);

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
        RequireError(
            interop::ValidateValue(Frame(Bytes, boundary::BytesRepresentation, payload), Bytes),
            std::errc::message_size);
        payload.fill(std::byte{65});
        payload[0] = std::byte{0};
        for (const std::size_t size : {0U, 8191U, 8192U})
        {
            const auto frame =
                Frame(Text, boundary::Utf8Representation, std::span{payload}.first(size));
            const auto encoded = interop::EncodeValue(frame, Text, output);
            Require(encoded.has_value(), "UTF-8 including embedded NUL");
            const auto decoded = interop::InspectValue(std::span{output}.first(*encoded), Text);
            Require(decoded && std::ranges::equal(decoded->Payload, frame.Payload),
                    "UTF-8 bytes preserved");
        }
        RequireError(
            interop::ValidateValue(Frame(Text, boundary::Utf8Representation, payload), Text),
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
        RequireError(
            interop::ValidateValue(Frame(Batch, interop::KeyedUInt64Representation, {}), Batch),
            std::errc::invalid_argument);

        // Owned values must not borrow temporary identity or payload storage.
        std::vector<std::byte> owned;
        {
            const std::string semantic = "sample.temporary";
            const std::array data{std::byte{42}};
            const interop::SExpectedValue expected{
                semantic, {1, 0, 0}, interop::ERepresentation::Bytes, {1, 0, 0}};
            auto result =
                interop::CopyValue(Frame(expected, boundary::BytesRepresentation, data), expected);
            Require(result.has_value(), "temporary inputs copied");
            owned = std::move(*result);
        }
        const interop::SExpectedValue expected{
            "sample.temporary", {1, 0, 0}, interop::ERepresentation::Bytes, {1, 0, 0}};
        const auto retained = interop::InspectValue(owned, expected);
        Require(retained && retained->SemanticId == expected.SemanticId &&
                    retained->Payload.size() == 1 && retained->Payload[0] == std::byte{42},
                "owned storage survives source destruction");
    }

    constexpr ue::information::SConversionGuarantees Exact{
        ue::information::EConversionPreservation::Lossless,
        ue::information::EConversionReversibility::Reversible};
    constexpr ue::information::SConversionGuarantees Lossy{
        ue::information::EConversionPreservation::Lossy,
        ue::information::EConversionReversibility::Irreversible};
    constexpr interop::SExpectedValue Addends{
        "sample.addends", {1, 0, 0}, interop::ERepresentation::KeyedUInt64, {1, 0, 0}};
    constexpr interop::SAdapterSelection ToText{"sample.to_text", {1, 0, 0}, Bytes, Text};
    constexpr interop::SAdapterSelection ToBytes{"sample.to_bytes", {1, 0, 0}, Text, Bytes};
    constexpr interop::SAdapterSelection Projection{"sample.project", {1, 0, 0}, Batch, Addends};
    constexpr std::array Adapters{
        interop::SAdapterDefinition{ToText, interop::EAdapterOperation::BytesToUtf8, Exact},
        interop::SAdapterDefinition{ToBytes, interop::EAdapterOperation::Utf8ToBytes, Exact},
        interop::SAdapterDefinition{Projection, interop::EAdapterOperation::GroupingProjection,
                                    Lossy}};

    void TestAdapters()
    {
        std::array<std::byte, interop::MaximumValueSize + 1> payload{};
        std::array<std::byte, interop::MaximumValueSize + 551> output{}, reference{};
        const auto unchanged = [&]
        { return std::ranges::all_of(output, [](auto byte) { return byte == Sentinel; }); };
        const ue::information::SConversionPolicy strict{false, true, true, true};
        const ue::information::SConversionPolicy allowLoss{true, false, true, true};
        payload.fill(std::byte{65});
        payload[0] = std::byte{0};
        payload[1] = std::byte{0xc3};
        payload[2] = std::byte{0xa9};
        for (const std::size_t length : {0U, 3U, 8191U, 8192U})
        {
            const auto data = std::span{payload}.first(length);
            const auto bytes = Frame(Bytes, boundary::BytesRepresentation, data);
            const auto text = Frame(Text, boundary::Utf8Representation, data);
            output.fill(Sentinel);
            reference.fill(Sentinel);
            const auto size = interop::AdaptValue(bytes, Adapters, ToText, output, strict);
            Require(size && interop::EncodeValue(text, Text, reference) == *size &&
                        reference == output && output[*size] == Sentinel,
                    "exact text wire and trailing capacity");
            const auto decoded = interop::InspectValue(std::span{output}.first(*size), Text);
            Require(decoded && std::ranges::equal(decoded->Payload, data), "exact text payload");
            const auto reversed =
                interop::AdaptValue(*decoded, Adapters, ToBytes, reference, strict);
            Require(reversed.has_value(), "explicit reverse");
            const auto roundTrip =
                interop::InspectValue(std::span{reference}.first(*reversed), Bytes);
            Require(roundTrip && std::ranges::equal(roundTrip->Payload, data), "byte round trip");
            output.fill(Sentinel);
            RequireError(
                interop::AdaptValue(bytes, Adapters, ToText, std::span{output}.first(*size - 1)),
                std::errc::message_size);
            Require(unchanged(), "short adapter output untouched");
        }
        const auto bytes = Frame(Bytes, boundary::BytesRepresentation, std::span{payload}.first(3));
        output.fill(Sentinel);
        auto selection = ToText;
        selection.Id = "sample.missing";
        RequireError(interop::AdaptValue(bytes, Adapters, selection, output),
                     std::errc::invalid_argument);
        selection = ToText;
        selection.Version = {2, 0, 0};
        RequireError(interop::AdaptValue(bytes, Adapters, selection, output),
                     std::errc::protocol_not_supported);
        selection = ToText;
        selection.Target.SemanticVersion = {2, 0, 0};
        RequireError(interop::AdaptValue(bytes, Adapters, selection, output),
                     std::errc::protocol_not_supported);
        selection = ToText;
        selection.Target.SemanticId = "sample.other";
        RequireError(interop::AdaptValue(bytes, Adapters, selection, output),
                     std::errc::invalid_argument);
        selection = ToText;
        selection.Target.RepresentationVersion = {2, 0, 0};
        RequireError(interop::AdaptValue(bytes, Adapters, selection, output),
                     std::errc::protocol_not_supported);
        RequireError(interop::AdaptValue(bytes, {}, ToText, output), std::errc::invalid_argument);
        const std::array duplicate{Adapters[0], Adapters[0]};
        RequireError(interop::AdaptValue(bytes, duplicate, ToText, output),
                     std::errc::invalid_argument);
        auto wrong = Adapters;
        wrong[0].Guarantees = Lossy;
        RequireError(interop::AdaptValue(bytes, wrong, ToText, output, allowLoss),
                     std::errc::invalid_argument);
        wrong = Adapters;
        wrong[0].Operation = interop::EAdapterOperation::Identity;
        RequireError(interop::AdaptValue(bytes, wrong, ToText, output),
                     std::errc::invalid_argument);
        wrong[0].Operation = static_cast<interop::EAdapterOperation>(99);
        RequireError(interop::AdaptValue(bytes, wrong, ToText, output),
                     std::errc::operation_not_supported);
        wrong = Adapters;
        wrong[0].Selection.Target.SemanticId = "sample.other";
        RequireError(interop::AdaptValue(bytes, wrong, wrong[0].Selection, output),
                     std::errc::invalid_argument);
        auto mismatched = bytes;
        mismatched.SemanticVersion = {2, 0, 0};
        RequireError(interop::AdaptValue(mismatched, Adapters, ToText, output),
                     std::errc::protocol_not_supported);
        payload[0] = std::byte{0xff};
        RequireError(interop::AdaptValue(bytes, Adapters, ToText, output),
                     std::errc::invalid_argument);
        RequireError(interop::AdaptValue(Frame(Text, boundary::Utf8Representation, bytes.Payload),
                                         Adapters, ToBytes, output),
                     std::errc::invalid_argument);
        RequireError(interop::AdaptValue(Frame(Bytes, boundary::BytesRepresentation, payload),
                                         Adapters, ToText, output),
                     std::errc::message_size);
        Require(unchanged(), "all refusal paths preserve caller output");

        output.fill(std::byte{65});
        const auto alias = Frame(Bytes, boundary::BytesRepresentation, std::span{output}.first(3));
        Require(interop::ValidateValue(alias, Bytes).has_value(), "valid aliased source");
        Require(boundary::IsUtf8(alias.Payload), "alias is otherwise convertible");
        RequireError(interop::AdaptValue(alias, Adapters, ToText, output),
                     std::errc::invalid_argument);
        Require(std::ranges::all_of(output, [](auto byte) { return byte == std::byte{65}; }),
                "aliased payload untouched");
        output.fill(Sentinel);
        payload[0] = std::byte{0};
        auto mutableDefinitions = Adapters;
        const auto beforeDefinitions = mutableDefinitions;
        RequireError(interop::AdaptValue(bytes, mutableDefinitions, ToText,
                                         std::as_writable_bytes(std::span{mutableDefinitions})),
                     std::errc::invalid_argument);
        Require(mutableDefinitions[0].Selection.Id == beforeDefinitions[0].Selection.Id &&
                    mutableDefinitions[0].Operation == beforeDefinitions[0].Operation,
                "aliased catalogue untouched");

        std::array<interop::SRecordView, interop::MaximumRecordCount> records{};
        records.fill({std::string_view{"\xc3\xa9\0", 3}, MaximumInteger});
        std::array<std::byte, interop::MaximumBatchSize> batchPayload{};
        const auto count = interop::EncodeRecords(records, batchPayload);
        Require(count.has_value(), "encode repeated records");
        const auto batch =
            Frame(Batch, interop::KeyedUInt64Representation, std::span{batchPayload}.first(*count));
        RequireError(interop::AdaptValue(batch, Adapters, Projection, output),
                     std::errc::operation_not_supported);
        RequireError(interop::AdaptValue(batch, Adapters, Projection, output, {true, true}),
                     std::errc::operation_not_supported);
        Require(unchanged(), "loss and reversibility refusal before output");
        const auto projected = interop::AdaptValue(batch, Adapters, Projection, output, allowLoss);
        Require(projected.has_value(), "explicit grouping projection");
        const auto view = interop::InspectValue(std::span{output}.first(*projected), Addends);
        Require(view && std::ranges::equal(view->Payload, batch.Payload),
                "projection preserves bits");
        std::array<interop::SRecordView, interop::MaximumRecordCount> decoded{};
        Require(interop::DecodeRecords(view->Payload, decoded) == records.size(),
                "all projected records retained");
        for (const auto& record : decoded)
        {
            Require(record.Key == records[0].Key && record.Value == MaximumInteger,
                    "exact key and unsigned value");
        }
        const auto reverse =
            interop::SAdapterSelection{"sample.project", {1, 0, 0}, Addends, Batch};
        reference.fill(Sentinel);
        RequireError(interop::AdaptValue(*view, Adapters, reverse, reference, allowLoss),
                     std::errc::invalid_argument);
        Require(std::ranges::all_of(reference, [](auto byte) { return byte == Sentinel; }),
                "no inferred reverse projection");
        output.fill(Sentinel);
        auto malformed = batch;
        malformed.Payload = batch.Payload.first(batch.Payload.size() - 1);
        RequireError(interop::AdaptValue(malformed, Adapters, Projection, output, allowLoss),
                     std::errc::invalid_argument);
        Require(unchanged(), "truncated batch refused before output");

        for (const auto expected : {Bytes, Text, Batch})
        {
            const auto identity =
                interop::SAdapterSelection{"sample.identity", {1, 0, 0}, expected, expected};
            const std::array definitions{
                interop::SAdapterDefinition{identity, interop::EAdapterOperation::Identity, Exact}};
            const auto data = expected.Representation == interop::ERepresentation::KeyedUInt64
                                  ? batch.Payload
                                  : bytes.Payload;
            const auto frame =
                Frame(expected, interop::detail::RepresentationId(expected.Representation), data);
            output.fill(Sentinel);
            reference.fill(Sentinel);
            const auto size = interop::AdaptValue(frame, definitions, identity, output, strict);
            Require(size && interop::EncodeValue(frame, expected, reference) == *size &&
                        reference == output,
                    "identity adapter preserves full frame");
        }
        std::vector<std::byte> owned;
        {
            const std::string semantic = "sample.temporary";
            auto local = ToText;
            local.Source.SemanticId = semantic;
            local.Target.SemanticId = semantic;
            const std::array definitions{
                interop::SAdapterDefinition{local, interop::EAdapterOperation::BytesToUtf8, Exact}};
            const std::array data{std::byte{65}, std::byte{0}};
            auto result = interop::CopyAdaptedValue(
                Frame(local.Source, boundary::BytesRepresentation, data), definitions, local);
            Require(result.has_value(), "copy complete target");
            owned = std::move(*result);
        }
        auto expected = Text;
        expected.SemanticId = "sample.temporary";
        auto moved = std::move(owned);
        const auto retained = interop::InspectValue(moved, expected);
        Require(retained && retained->Payload.size() == 2 &&
                    retained->Payload[0] == std::byte{65} && retained->Payload[1] == std::byte{0},
                "owned adaptation survives source and catalogue destruction");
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
        SAllocationStats adapted{};
        {
            const AllocationScope tracking(adapted);
            Require(interop::AdaptValue(frame, Adapters, ToText, output).has_value(),
                    "caller-buffer adaptation");
        }
        Require(adapted.Attempts == 0, "adapter does not allocate");
        SAllocationStats adaptedCopy{};
        {
            const AllocationScope tracking(adaptedCopy);
            Require(interop::CopyAdaptedValue(frame, Adapters, ToText).has_value(),
                    "owned adaptation allocation control");
        }
        Require(adaptedCopy.Allocations == 1 && adaptedCopy.Deallocations == 1,
                "one owned target allocation");
        SAllocationStats adaptedFailure{};
        adaptedFailure.FailOnAttempt = 1;
        {
            const AllocationScope tracking(adaptedFailure);
            RequireError(interop::CopyAdaptedValue(frame, Adapters, ToText),
                         std::errc::not_enough_memory);
        }
        Require(adaptedFailure.InjectedFailures == 1 && adaptedFailure.Allocations == 0,
                "owned adaptation failure without publication");
        const std::array emptyBatch{std::byte{0}, std::byte{0}};
        const auto batch = Frame(Batch, interop::KeyedUInt64Representation, emptyBatch);
        SAllocationStats rejected{};
        {
            const AllocationScope tracking(rejected);
            RequireError(interop::CopyAdaptedValue(batch, Adapters, Projection),
                         std::errc::operation_not_supported);
        }
        Require(rejected.Attempts == 0, "adapter refusal before allocation");
    }
#endif
} // namespace

int main()
{
    TestRecords();
    TestValues();
    TestAdapters();
#if defined(UE_ALLOCATION_FAILURE_INJECTION)
    TestAllocations();
#endif
    return 0;
}
