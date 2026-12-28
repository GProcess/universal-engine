#include "BoundaryWorkload.hpp"

#include "interop/ExplicitAdapters.hpp"

#include <ue/boundary/FramedEndpoint.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

#if defined(UE_BOUNDARY_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue::boundary;
    using namespace ue::benchmarks::boundary_workload;
    using ue::execution::ETransferStop;
    using ue::execution::MonotonicClock;

    template <typename T>
    void Check(const T& value, std::source_location where = std::source_location::current())
    {
        if (!value)
        {
            std::cerr << "Boundary benchmark assertion failed at line " << where.line() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> value)
    {
        Check(value);
        return std::move(*value);
    }

    struct SMeasurements
    {
        std::array<double, 7> Time{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Releases = 0;
    };

    template <typename Operation>
    void Measure(Operation operation, SMeasurements& result, std::size_t sample)
    {
#if defined(UE_BOUNDARY_ALLOCATION_BENCHMARK)
        (void)sample;
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            operation();
        }
        Check(stats.Allocations == 0 && stats.RequestedBytes == 0 && stats.Deallocations == 0);
        result.Allocations += stats.Allocations;
        result.Bytes += stats.RequestedBytes;
        result.Releases += stats.Deallocations;
#else
        const auto start = MonotonicClock::now();
        operation();
        const auto end = MonotonicClock::now();
        result.Time[sample] = std::chrono::duration<double, std::micro>(end - start).count();
#endif
    }

    void Report(std::string_view name, SMeasurements& result, std::size_t iterations,
                std::size_t bytes)
    {
        std::cout << name << ": 7 samples x " << iterations << " operations";
#if defined(UE_BOUNDARY_ALLOCATION_BENCHMARK)
        (void)bytes;
        std::cout << ", C++ allocations " << result.Allocations << ", requested bytes "
                  << result.Bytes << ", releases " << result.Releases << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << ", min/median/max (us): " << result.Time.front() << '/' << result.Time[3]
                  << '/' << result.Time.back();
        if (bytes != 0 && result.Time[3] > 0)
        {
            const double mib = static_cast<double>(bytes * iterations) / (1024.0 * 1024.0);
            std::cout << ", median MiB/s " << mib * 1000000.0 / result.Time[3];
        }
        std::cout << '\n';
#endif
    }

    template <typename Reference, typename Engine>
    void Paired(std::string_view name, std::size_t iterations, std::size_t bytes,
                Reference reference, Engine engine)
    {
        SMeasurements a{}, b{};
        for (std::size_t sample = 0; sample < a.Time.size(); ++sample)
        {
            if (sample % 2 == 0)
            {
                Measure(reference, a, sample);
                Measure(engine, b, sample);
            }
            else
            {
                Measure(engine, b, sample);
                Measure(reference, a, sample);
            }
        }
        Report(std::string{"Reference "} + std::string{name}, a, iterations, bytes);
        Report(std::string{"Universal Engine "} + std::string{name}, b, iterations, bytes);
    }

    void Codec()
    {
        constexpr std::size_t iterations = 16384;
        Scalar scalarReference{}, scalarEngine{};
        Packet frameReference{}, frameEngine{};
        Check(ReferenceEncodeFrame(1500, frameReference));
        Check(EngineEncodeFrame(1500, frameEngine));
        Check(frameReference == frameEngine);
        Check(ReferenceDecodeFrame(frameReference) == 1500);
        Check(EngineDecodeFrame(frameEngine) == 1500);
        auto scalar = [&](bool reference)
        {
            auto& output = reference ? scalarReference : scalarEngine;
            for (std::uint64_t i = 0; i < iterations; ++i)
            {
                const auto value = i * 0x9e3779b97f4a7c15ULL;
                if (reference)
                {
                    ReferenceEncodeScalar(value, output);
                    Check(ReferenceDecodeScalar(output) == value);
                }
                else
                {
                    EngineEncodeScalar(value, output);
                    Check(EngineDecodeScalar(output) == value);
                }
            }
        };
        auto frame = [&](bool reference)
        {
            auto& output = reference ? frameReference : frameEngine;
            for (std::uint64_t i = 0; i < iterations; ++i)
            {
                const auto value = i * 0x9e3779b97f4a7c15ULL;
                if (reference)
                {
                    Check(ReferenceEncodeFrame(value, output));
                    Check(ReferenceDecodeFrame(output) == value);
                }
                else
                {
                    Check(EngineEncodeFrame(value, output));
                    Check(EngineDecodeFrame(output) == value);
                }
            }
        };
        Paired("scalar conversion", iterations, 0, [&] { scalar(true); }, [&] { scalar(false); });
        Paired("frame codec", iterations, 0, [&] { frame(true); }, [&] { frame(false); });
        Check(frameReference == frameEngine && scalarReference == scalarEngine);
    }

    void BoundedFrames()
    {
        constexpr std::size_t iterations = 1024;
        namespace interop = ue::interop;
        std::array<std::byte, interop::MaximumValueSize> input{};
        std::array<std::byte, interop::MaximumValueSize + 550> referenceOutput{}, engineOutput{};
        const auto accept = [](const SFrameView& frame, void* context) noexcept
        {
            const auto& expected = *static_cast<const interop::SExpectedValue*>(context);
            const auto id = expected.Representation == interop::ERepresentation::Bytes
                                ? BytesRepresentation
                                : Utf8Representation;
            return frame.SemanticId == expected.SemanticId && frame.RepresentationId == id &&
                   frame.SemanticVersion.Major == 1 && frame.SemanticVersion.Minor == 0 &&
                   frame.SemanticVersion.Patch == 0 && frame.RepresentationVersion.Major == 1 &&
                   frame.RepresentationVersion.Minor == 0 &&
                   frame.RepresentationVersion.Patch == 0 &&
                   frame.Payload.size() <= interop::MaximumValueSize;
        };
        for (const auto kind : {interop::ERepresentation::Bytes, interop::ERepresentation::Utf8})
        {
            interop::SExpectedValue expected{"sample.input", {1, 0, 0}, kind, {1, 0, 0}};
            const auto id =
                kind == interop::ERepresentation::Bytes ? BytesRepresentation : Utf8Representation;
            input.fill(std::byte{65});
            const SFrameView frame{expected.SemanticId, id, {1, 0, 0}, {1, 0, 0}, input};
            const auto operation = [&](bool reference)
            {
                auto& output = reference ? referenceOutput : engineOutput;
                for (std::size_t index = 0; index < iterations; ++index)
                {
                    input.front() = static_cast<std::byte>(index % 128);
                    if (reference)
                    {
                        Check(ValidatePayload(frame, accept, &expected));
                    }
                    const auto size = reference
                                          ? Take(EncodeFrame(frame, output))
                                          : Take(interop::EncodeValue(frame, expected, output));
                    const auto encoded = std::span{output}.first(size);
                    const auto decoded = reference ? Take(DecodeFrame(encoded))
                                                   : Take(interop::InspectValue(encoded, expected));
                    if (reference)
                    {
                        Check(ValidatePayload(decoded, accept, &expected));
                    }
                    Check(std::ranges::equal(decoded.Payload, input));
                }
            };
            operation(true);
            operation(false);
            Check(referenceOutput == engineOutput);
            Paired(
                kind == interop::ERepresentation::Bytes ? "bounded opaque frame"
                                                        : "bounded UTF-8 frame",
                iterations, input.size(), [&] { operation(true); }, [&] { operation(false); });
            Check(referenceOutput == engineOutput);
        }
    }

    void BoundedRecords()
    {
        namespace interop = ue::interop;
        constexpr std::size_t iterations = 1024;
        constexpr std::string_view key = "abcdefghijklmnopqrstuvwxyz012345";
        std::array<interop::SRecordView, interop::MaximumRecordCount> records{}, decoded{};
        std::array<std::byte, interop::MaximumBatchSize> referenceOutput{}, engineOutput{};
        records.fill({key, 0});
        const auto operation = [&](bool reference)
        {
            for (std::size_t sample = 0; sample < iterations; ++sample)
            {
                for (std::size_t index = 0; index < records.size(); ++index)
                {
                    records[index].Value = static_cast<std::uint64_t>(sample) * 128 + index;
                }
                if (reference)
                {
                    // Independent fixed-schema reference for this exact workload.
                    referenceOutput[0] = std::byte{0};
                    referenceOutput[1] = std::byte{128};
                    std::size_t offset = 2;
                    for (const auto& record : records)
                    {
                        Check(record.Key == key);
                        referenceOutput[offset++] = std::byte{32};
                        for (const char character : record.Key)
                        {
                            referenceOutput[offset++] = static_cast<std::byte>(character);
                        }
                        Scalar scalar{};
                        ReferenceEncodeScalar(record.Value, scalar);
                        std::ranges::copy(scalar, referenceOutput.begin() + offset);
                        offset += scalar.size();
                    }
                    Check(offset == referenceOutput.size() && referenceOutput[0] == std::byte{0} &&
                          referenceOutput[1] == std::byte{128});
                    offset = 2;
                    for (const auto& record : records)
                    {
                        Check(referenceOutput[offset++] == std::byte{32});
                        for (const char character : record.Key)
                        {
                            Check(referenceOutput[offset++] == static_cast<std::byte>(character));
                        }
                        Scalar scalar{};
                        std::copy_n(referenceOutput.begin() + offset, scalar.size(),
                                    scalar.begin());
                        Check(ReferenceDecodeScalar(scalar) == record.Value);
                        offset += scalar.size();
                    }
                    Check(offset == referenceOutput.size());
                }
                else
                {
                    Check(interop::EncodeRecords(records, engineOutput) == engineOutput.size());
                    Check(interop::DecodeRecords(engineOutput, decoded) == records.size());
                    for (std::size_t index = 0; index < records.size(); ++index)
                    {
                        Check(decoded[index].Key == records[index].Key &&
                              decoded[index].Value == records[index].Value);
                    }
                }
            }
        };
        operation(true);
        operation(false);
        Check(referenceOutput == engineOutput);
        Paired(
            "bounded 128-record codec", iterations, referenceOutput.size(),
            [&] { operation(true); }, [&] { operation(false); });
        Check(referenceOutput == engineOutput);
    }

    void ExplicitAdapters()
    {
        namespace interop = ue::interop;
        constexpr std::size_t iterations = 1024;
        constexpr interop::SExpectedValue bytes{
            "sample.input", {1, 0, 0}, interop::ERepresentation::Bytes, {1, 0, 0}};
        constexpr interop::SExpectedValue text{
            "sample.input", {1, 0, 0}, interop::ERepresentation::Utf8, {1, 0, 0}};
        constexpr interop::SAdapterSelection selection{"sample.to_text", {1, 0, 0}, bytes, text};
        constexpr std::array definitions{
            interop::SAdapterDefinition{selection,
                                        interop::EAdapterOperation::BytesToUtf8,
                                        {ue::information::EConversionPreservation::Lossless,
                                         ue::information::EConversionReversibility::Reversible}}};
        constexpr ue::information::SConversionPolicy strict{false, true, true, true};
        std::array<std::byte, interop::MaximumValueSize> input{};
        std::array<std::byte, interop::MaximumValueSize + 550> referenceOutput{}, engineOutput{};
        input.fill(std::byte{65});
        const SFrameView source{bytes.SemanticId, BytesRepresentation, {1, 0, 0}, {1, 0, 0}, input};
        const SFrameView target{text.SemanticId, Utf8Representation, {1, 0, 0}, {1, 0, 0}, input};
        const auto operation = [&](bool reference)
        {
            auto& output = reference ? referenceOutput : engineOutput;
            for (std::size_t index = 0; index < iterations; ++index)
            {
                input.front() = static_cast<std::byte>(index % 128);
                if (reference)
                {
                    Check(interop::ValidateValue(source, bytes));
                }
                const auto size =
                    reference
                        ? Take(interop::EncodeValue(target, text, output))
                        : Take(interop::AdaptValue(source, definitions, selection, output, strict));
                const auto decoded =
                    Take(interop::InspectValue(std::span{output}.first(size), text));
                Check(std::ranges::equal(decoded.Payload, input));
            }
        };
        operation(true);
        operation(false);
        Check(referenceOutput == engineOutput);
        Paired(
            "explicit bytes to UTF-8 adapter", iterations, input.size(), [&] { operation(true); },
            [&] { operation(false); });
        Check(referenceOutput == engineOutput);
    }

    void Transport(std::size_t size)
    {
        constexpr std::size_t iterations = 128;
        auto ref = Take(LocalEndpoint::CreatePair());
        auto engine = Take(LocalEndpoint::CreatePair());
        std::vector<std::byte> input(size, std::byte{0x5a});
        std::vector<std::byte> output(size);
        auto transfer = [&](bool reference)
        {
            auto& pair = reference ? ref : engine;
            const auto deadline = MonotonicClock::now() + std::chrono::seconds{30};
            for (std::size_t operation = 0; operation < iterations; ++operation)
            {
                input.front() = static_cast<std::byte>(operation);
                std::size_t offset = 0;
                while (offset < input.size())
                {
                    const auto remaining = std::span{input}.subspan(offset);
                    const auto sent = reference ? ReferenceWrite(pair[0], remaining, deadline)
                                                : pair[0].Write(remaining, {}, deadline);
                    Check(sent.Stop == ETransferStop::Completed && sent.ProgressKnown);
                    Check(sent.Transferred > 0 && sent.Transferred <= remaining.size());
                    std::size_t received = 0;
                    while (received < sent.Transferred)
                    {
                        auto buffer = std::span{output}.subspan(offset + received,
                                                                sent.Transferred - received);
                        const auto got = reference ? ReferenceRead(pair[1], buffer, deadline)
                                                   : pair[1].Read(buffer, {}, deadline);
                        Check(got.Stop == ETransferStop::Completed && got.ProgressKnown);
                        Check(got.Transferred > 0 && got.Transferred <= buffer.size());
                        received += got.Transferred;
                    }
                    offset += received;
                }
                Check(input == output);
            }
        };
        Paired(
            size == 47 ? "native 47-byte transfer" : "native 32-KiB transfer", iterations, size,
            [&] { transfer(true); }, [&] { transfer(false); });
    }

#if defined(UE_BOUNDARY_ALLOCATION_BENCHMARK)
    void FailureInjection()
    {
        using ue::benchmarks::AllocationScope;
        using ue::benchmarks::SAllocationStats;
        SAllocationStats control{};
        {
            const AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);
        const auto noMemory = std::make_error_code(std::errc::not_enough_memory);
        Packet packet{};
        Check(EngineEncodeFrame(1500, packet));
        SAllocationStats copy{};
        copy.FailOnAttempt = 1;
        {
            const AllocationScope tracking{copy};
            const auto result = CopyFrame(packet);
            Check(!result && result.error() == noMemory);
        }
        Check(copy.Attempts == 1 && EngineDecodeFrame(packet) == 1500);

        const std::string semantic = "test." + std::string(80, 's');
        const std::string representation = "test." + std::string(80, 'r');
        const SFrameView frame{semantic, representation, {1, 2, 3}, {4, 5, 6}, {}};
        SAllocationStats descriptors{};
        {
            const AllocationScope tracking{descriptors};
            Check(DescribeFrame(frame));
        }
        Check(descriptors.Attempts > 0);
        for (std::uint64_t i = 1; i <= descriptors.Attempts; ++i)
        {
            SAllocationStats stats{};
            stats.FailOnAttempt = i;
            {
                const AllocationScope tracking{stats};
                const auto result = DescribeFrame(frame);
                Check(!result && result.error() == noMemory);
            }
            Check(stats.Attempts == i);
        }
        SAllocationStats pairStats{};
        {
            const AllocationScope tracking{pairStats};
            Check(LocalEndpoint::CreatePair());
        }
        for (std::uint64_t i = 1; i <= pairStats.Attempts; ++i)
        {
            SAllocationStats stats{};
            stats.FailOnAttempt = i;
            {
                const AllocationScope tracking{stats};
                const auto result = LocalEndpoint::CreatePair();
                Check(!result && result.error() == noMemory);
            }
            Check(stats.Attempts == i);
        }
        auto pair = Take(LocalEndpoint::CreatePair());
        FramedEndpoint sender{std::move(pair[0])};
        FramedEndpoint receiver{std::move(pair[1])};
        const auto deadline = MonotonicClock::now() + std::chrono::seconds{15};
        Check(sender.Send(packet, {}, deadline).Stop == ETransferStop::Completed);
        std::vector<std::byte> output;
        SAllocationStats receive{};
        receive.FailOnAttempt = 1;
        {
            const AllocationScope tracking{receive};
            const auto failure = receiver.Receive(output, {}, deadline);
            Check(failure.Stop == ETransferStop::Failed && failure.Error == noMemory);
            Check(failure.ProgressKnown && failure.Transferred == FrameHeaderSize);
            Check(!receiver.HasValue() && output.empty());
        }
        Check(receive.Attempts == 1);
        std::cout << "Injected boundary allocations: copy 1/1, descriptor " << descriptors.Attempts
                  << '/' << descriptors.Attempts << ", endpoint pair " << pairStats.Attempts << '/'
                  << pairStats.Attempts << ", frame receive 1/1\n";
    }
#endif
} // namespace

int main()
{
    Codec();
    BoundedFrames();
    BoundedRecords();
    ExplicitAdapters();
    Transport(47);
    Transport(32768);
#if defined(UE_BOUNDARY_ALLOCATION_BENCHMARK)
    FailureInjection();
#endif
}
