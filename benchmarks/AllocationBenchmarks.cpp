#include "AllocationTracking.hpp"

#include <ue/Version.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iostream>
#include <new> // IWYU pragma: keep
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace
{
    using ue::benchmarks::AllocationScope;
    using ue::benchmarks::SAllocationStats;

    constexpr std::size_t BufferSize = 4096;
    constexpr std::uint64_t FixtureSize = 64ULL * 1024 * 1024;

    constexpr std::uint64_t PrimitiveIterations = 1000;
    constexpr std::uint64_t FileIterations = 100;
    constexpr std::uint64_t SequentialIterations = 3;

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void VerifyInstrumentation()
    {
        SAllocationStats stats;

        {
            AllocationScope scope{stats};

            void* single = ::operator new(32);
            ::operator delete(single);

            void* array = ::operator new[](64);
            ::operator delete[](array);
        }

        Require(stats.Allocations == 2 && stats.RequestedBytes == 96 && stats.Deallocations == 2,
                "Allocation instrumentation verification failed");

        std::cout << "Instrumentation verification: OK\n";
    }

    template <typename ValueType> void PrintLayout(std::string_view name)
    {
        std::cout << name << ",size=" << sizeof(ValueType) << ",alignment=" << alignof(ValueType)
                  << '\n';
    }

    template <typename OperationType>
    void Measure(std::string_view name, std::uint64_t iterations, OperationType operation)
    {
        // Warm-up outside the tracked scope.
        static_cast<void>(operation());

        SAllocationStats stats;
        std::uint64_t checksum = 0;

        {
            AllocationScope scope{stats};

            for (std::uint64_t i = 0; i < iterations; ++i)
            {
                checksum += operation();
            }
        }

        std::cout << name << ',' << iterations << ',' << stats.Allocations << ','
                  << stats.RequestedBytes << ',' << stats.Deallocations << ',' << checksum << '\n';
    }

    [[nodiscard]] std::uint64_t ReadNative(const std::filesystem::path& path,
                                           std::span<char> buffer, bool readAll)
    {
        std::ifstream input{path, std::ios::in | std::ios::binary};

        Require(input.is_open(), "Native acquisition failed");

        std::uint64_t total = 0;

        for (;;)
        {
            input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));

            Require(!input.bad() && (!input.fail() || input.eof()), "Native read failed");

            const auto count = input.gcount();

            total += static_cast<std::uint64_t>(count);

            if (!readAll || count == 0)
            {
                break;
            }
        }

        input.clear();
        input.close();

        Require(!input.fail(), "Native closure failed");

        return total;
    }

    [[nodiscard]] std::uint64_t ReadProtected(const std::filesystem::path& path,
                                              std::span<char> buffer, bool readAll)
    {
        auto access = ue::authority::GrantFileRead(path);

        Require(access.has_value() && access->IsValid(), "Protected acquisition failed");

        std::uint64_t total = 0;

        for (;;)
        {
            const auto read = access->Read(buffer);

            Require(read.has_value(), "Protected read failed");

            total += static_cast<std::uint64_t>(*read);

            if (!readAll || *read == 0)
            {
                break;
            }
        }

        const auto closed = access->Close();

        Require(closed.has_value(), "Protected closure failed");

        return total;
    }

    void MeasurePrimitives()
    {
        Measure("version", PrimitiveIterations,
                []()
                {
                    const auto version = ue::GetVersion();

                    return static_cast<std::uint64_t>(version.Major) + version.Minor +
                           version.Patch;
                });

        Measure("error", PrimitiveIterations,
                []()
                {
                    const auto error = ue::make_error_code(ue::EErrorCode::InvalidState);

                    Require(error.value() == 1, "Unexpected error");

                    return static_cast<std::uint64_t>(error.value());
                });

        Measure("typed_results", PrimitiveIterations,
                []()
                {
                    const ue::TResult<int> success{42};

                    const ue::TResult<int> failure{
                        std::unexpected(ue::make_error_code(ue::EErrorCode::InvalidState))};

                    Require(success.has_value() && !failure, "Unexpected result state");

                    return static_cast<std::uint64_t>(*success) +
                           static_cast<std::uint64_t>(failure.error().value());
                });

        ue::authority::FileReadAccess denied;
        std::array<char, 1> buffer{'#'};

        Measure("denied_read", PrimitiveIterations,
                [&]()
                {
                    const auto result = denied.Read(buffer);

                    Require(!result && result.error() == std::errc::permission_denied,
                            "Unexpected authority result");

                    return static_cast<std::uint64_t>(result.error().value());
                });

        Require(buffer.front() == '#', "Denied read modified the destination");
    }

    void MeasureFiles(const std::filesystem::path& path)
    {
        std::array<char, BufferSize> buffer{};

        Measure("native_read_block", FileIterations,
                [&]()
                {
                    const auto count = ReadNative(path, buffer, false);

                    Require(count == BufferSize && buffer.front() == '0',
                            "Unexpected native block");

                    return count;
                });

        Measure("protected_read_block", FileIterations,
                [&]()
                {
                    const auto count = ReadProtected(path, buffer, false);

                    Require(count == BufferSize && buffer.front() == '0',
                            "Unexpected protected block");

                    return count;
                });

        Measure("native_read_64_mib", SequentialIterations,
                [&]()
                {
                    const auto count = ReadNative(path, buffer, true);

                    Require(count == FixtureSize && buffer.front() == '0',
                            "Unexpected native transfer");

                    return count;
                });

        Measure("protected_read_64_mib", SequentialIterations,
                [&]()
                {
                    const auto count = ReadProtected(path, buffer, true);

                    Require(count == FixtureSize && buffer.front() == '0',
                            "Unexpected protected transfer");

                    return count;
                });
    }
} // namespace

int main()
{
    try
    {
        const std::filesystem::path path{"ue-benchmark-fixture.bin"};

        Require(std::filesystem::file_size(path) == FixtureSize, "Invalid benchmark fixture");

        std::cout << "Universal Engine Allocation Benchmarks\n";

        VerifyInstrumentation();

        std::cout << "\nObject layouts:\n";

        PrintLayout<ue::SVersion>("SVersion");
        PrintLayout<std::error_code>("error_code");
        PrintLayout<ue::TResult<void>>("TResult<void>");
        PrintLayout<ue::TResult<std::size_t>>("TResult<size_t>");
        PrintLayout<std::ifstream>("ifstream");
        PrintLayout<ue::authority::FileReadAccess>("FileReadAccess");

        PrintLayout<ue::TResult<ue::authority::FileReadAccess>>("TResult<FileReadAccess>");

        std::cout << "\nAllocation observations:\n"
                  << "scenario,iterations,allocations,"
                  << "requested_bytes,deallocations,checksum\n";

        MeasurePrimitives();
        MeasureFiles(path);

        std::cout << "Allocation benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Allocation benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
