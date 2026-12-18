#include <ue/Version.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/foundation/Error.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ios>
#include <iostream>
#include <ratio>
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t SampleCount = 7;
    constexpr std::size_t BufferSize = 4096;

    constexpr std::uint64_t MicroIterations = 1'000'000;
    constexpr std::uint64_t FileIterations = 1'000;
    constexpr std::uint64_t FixtureSize = 64ULL * 1024 * 1024;

    constexpr double NanosecondsPerSecond = 1'000'000'000.0;
    constexpr double BytesPerMebibyte = 1024.0 * 1024.0;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename OperationType>
    void Measure(std::string_view name, std::uint64_t iterations, std::uint64_t bytesPerOperation,
                 OperationType operation)
    {
        const auto runBatch = [&]()
        {
            std::uint64_t checksum = 0;

            for (std::uint64_t i = 0; i < iterations; ++i)
            {
                checksum += operation();
            }

            return checksum;
        };

        std::uint64_t checksum = runBatch();

        std::array<double, SampleCount> samples{};

        for (auto& sample : samples)
        {
            const auto start = Clock::now();

            checksum += runBatch();

            const auto end = Clock::now();

            const std::chrono::duration<double, std::nano> elapsed = end - start;

            Require(elapsed.count() > 0.0, "Invalid measurement duration");

            sample = elapsed.count() / static_cast<double>(iterations);
        }

        std::cout << "\nBenchmark: " << name << '\n'
                  << "  Iterations per sample: " << iterations << '\n'
                  << "  Samples (ns/op):";

        for (const auto sample : samples)
        {
            std::cout << ' ' << sample;
        }

        std::cout << '\n';

        std::sort(samples.begin(), samples.end());

        const double median = samples[SampleCount / 2];

        std::cout << "  Minimum (ns/op): " << samples.front() << '\n'
                  << "  Median (ns/op): " << median << '\n'
                  << "  Maximum (ns/op): " << samples.back() << '\n'
                  << "  Checksum: " << checksum << '\n';

        if (bytesPerOperation != 0)
        {
            const double throughput = static_cast<double>(bytesPerOperation) *
                                      NanosecondsPerSecond / median / BytesPerMebibyte;

            std::cout << "  Throughput (MiB/s): " << throughput << '\n';
        }
    }

    [[nodiscard]] std::uint64_t ReadNativeFile(const std::filesystem::path& path,
                                               std::span<char> buffer, bool readAll)
    {
        std::ifstream input{path, std::ios::in | std::ios::binary};

        Require(input.is_open(), "Native file acquisition failed");

        std::uint64_t total = 0;

        for (;;)
        {
            input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));

            Require(!input.bad() && (!input.fail() || input.eof()), "Native file read failed");

            const auto count = input.gcount();

            total += static_cast<std::uint64_t>(count);

            if (!readAll || count == 0)
            {
                break;
            }
        }

        input.clear();
        input.close();

        Require(!input.fail(), "Native file closure failed");

        return total;
    }

    [[nodiscard]] std::uint64_t ReadProtectedFile(const std::filesystem::path& path,
                                                  std::span<char> buffer, bool readAll)
    {
        auto access = ue::authority::GrantFileRead(path);

        Require(access.has_value() && access->IsValid(), "Protected file acquisition failed");

        std::uint64_t total = 0;

        for (;;)
        {
            const auto read = access->Read(buffer);

            Require(read.has_value(), "Protected file read failed");

            total += static_cast<std::uint64_t>(*read);

            if (!readAll || *read == 0)
            {
                break;
            }
        }

        const auto closed = access->Close();

        Require(closed.has_value(), "Protected file closure failed");

        return total;
    }

    void BenchmarkPrimitives()
    {
        Measure("GetVersion", MicroIterations, 0,
                []()
                {
                    const auto version = ue::GetVersion();

                    return static_cast<std::uint64_t>(version.Major) + version.Minor +
                           version.Patch;
                });

        Measure("Error creation", MicroIterations, 0,
                []()
                {
                    const auto error = ue::make_error_code(ue::EErrorCode::InvalidState);

                    Require(error.value() == static_cast<int>(ue::EErrorCode::InvalidState),
                            "Unexpected engine error value");

                    return static_cast<std::uint64_t>(error.value());
                });

        ue::authority::FileReadAccess denied;
        std::array<char, 1> buffer{'#'};

        Measure("Denied read", MicroIterations, 0,
                [&]()
                {
                    const auto result = denied.Read(buffer);

                    Require(!result && result.error() == std::errc::permission_denied,
                            "Unexpected denied read result");

                    return static_cast<std::uint64_t>(result.error().value());
                });

        Require(buffer.front() == '#', "Denied read modified the destination");
    }

    void BenchmarkFiles(const std::filesystem::path& path)
    {
        std::array<char, BufferSize> buffer{};

        const auto fullBuffer = std::span<char>{buffer};
        const auto singleByte = fullBuffer.first(1);

        Measure("Native open/read/close", FileIterations, 0,
                [&]()
                {
                    const auto count = ReadNativeFile(path, singleByte, false);

                    Require(count == 1 && buffer.front() == '0', "Unexpected native file content");

                    return count;
                });

        Measure("Protected open/read/close", FileIterations, 0,
                [&]()
                {
                    const auto count = ReadProtectedFile(path, singleByte, false);

                    Require(count == 1 && buffer.front() == '0',
                            "Unexpected protected file content");

                    return count;
                });

        Measure("Native sequential read", 1, FixtureSize,
                [&]()
                {
                    const auto count = ReadNativeFile(path, fullBuffer, true);

                    Require(count == FixtureSize && buffer.front() == '0',
                            "Unexpected native sequential read");

                    return count;
                });

        Measure("Protected sequential read", 1, FixtureSize,
                [&]()
                {
                    const auto count = ReadProtectedFile(path, fullBuffer, true);

                    Require(count == FixtureSize && buffer.front() == '0',
                            "Unexpected protected sequential read");

                    return count;
                });
    }
} // namespace

int main()
{
    try
    {
        const std::filesystem::path path{"ue-benchmark-fixture.bin"};

        Require(std::filesystem::file_size(path) == FixtureSize, "Invalid benchmark fixture size");

        const auto version = ue::GetVersion();

        std::cout << std::fixed << std::setprecision(3) << "Universal Engine Native Benchmarks\n"
                  << "Version: " << version.Major << '.' << version.Minor << '.' << version.Patch
                  << '\n'
                  << "Fixture size: " << FixtureSize << " bytes\n"
                  << "Buffer size: " << BufferSize << " bytes\n"
                  << "Samples: " << SampleCount << '\n';

        BenchmarkPrimitives();
        BenchmarkFiles(path);

        std::cout << "\nNative benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
