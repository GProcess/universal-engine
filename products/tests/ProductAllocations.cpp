#include <ue/development/Project.hpp>
#include <ue/toolkit/Diagnostic.hpp>
#include <ue/toolkit/File.hpp>
#include <ue/toolkit/Integrity.hpp>
#include <ue/toolkit/Path.hpp>
#include <ue/toolkit/Text.hpp>

#include "AllocationTracking.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace
{
    using ue::benchmarks::AllocationScope;
    using ue::benchmarks::SAllocationStats;

    template <typename Operation, typename Verify>
    bool Probe(std::string_view name, Operation operation, Verify verify)
    {
        SAllocationStats baseline{};
        {
            const AllocationScope scope{baseline};
            const auto result = operation();
            if (!result || !verify(*result))
                return false;
        }
        if (baseline.Attempts == 0 || baseline.Allocations != baseline.Deallocations)
            return false;
        for (std::uint64_t attempt = 1; attempt <= baseline.Attempts; ++attempt)
        {
            SAllocationStats failure{};
            failure.FailOnAttempt = attempt;
            {
                const AllocationScope scope{failure};
                const auto result = operation();
                if (result || result.error() != std::errc::not_enough_memory)
                    return false;
            }
            if (failure.InjectedFailures != 1 || failure.Allocations != failure.Deallocations)
                return false;
        }
        std::cout << name << ": " << baseline.Attempts << " allocation attempts, "
                  << baseline.RequestedBytes << " requested bytes; each injection verified\n";
        return true;
    }

    ue::TResult<std::size_t> Read(void* context, std::span<std::byte> output) noexcept
    {
        auto& remaining = *static_cast<std::size_t*>(context);
        const auto count = std::min(remaining, output.size());
        std::fill_n(output.begin(), count, std::byte{1});
        remaining -= count;
        return count;
    }
} // namespace

int main()
{
    using namespace ue::toolkit;
    SAllocationStats lexical{};
    {
        const AllocationScope scope{lexical};
        if (!IsValidUtf8("valid \xe2\x82\xac") || !ValidateRelativeFilePath("src/Main.cpp") ||
            ValidateRelativeFilePath("a/CON.txt"))
            return EXIT_FAILURE;
    }
    if (lexical.Attempts != 0 || lexical.Allocations != 0)
        return EXIT_FAILURE;
    if (!Probe(
            "Project JSON",
            []
            {
                return ue::development::ParseProject(
                    R"({"schema":1,"id":"example.project_with_owned_identity","version":"1.0.0","inputs":["src/long_project_filename.cpp"],"outputs":["build/long_project_filename.bin"]})");
            },
            [](const auto& project)
            { return project.HasValue() && project.Inputs().size() == 1; }))
        return EXIT_FAILURE;
    if (!Probe(
            "Diagnostic",
            []
            {
                return MakeDiagnostic(EDiagnosticSeverity::Warning, {},
                                      "An owned diagnostic with more than a short string", 4096);
            },
            [](const auto& diagnostic) { return !diagnostic.Truncated; }))
        return EXIT_FAILURE;
    if (!Probe(
            "Bounded reader",
            []
            {
                std::size_t remaining = 9000;
                return ReadBounded(Read, &remaining, 9000);
            },
            [](const auto& bytes) { return bytes.size() == 9000; }))
        return EXIT_FAILURE;
    if (!Probe(
            "Hasher owner", [] { return Sha256Hasher::Create(); },
            [](const auto&) { return true; }))
        return EXIT_FAILURE;
    std::cout << "Lexical validation: zero C++ allocation attempts\n";
    return EXIT_SUCCESS;
}
