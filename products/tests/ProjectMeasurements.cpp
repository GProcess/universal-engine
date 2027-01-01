#include <ue/development/Project.hpp>

#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#else
#include <chrono>
#endif

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4702)
#endif
#include <json.hpp>
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

namespace
{
    using namespace ue::development;

    // DOM reference for the same valid, generated schema-1 workloads.
    // This is not an alternate parser for untrusted input.
    ue::TResult<ProjectDefinition> Reference(std::string_view document)
    {
        const auto value = nlohmann::json::parse(document);
        if (!value.is_object() || value.size() != 5 || value.at("schema") != 1 ||
            value.at("version") != "1.2.3")
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        auto id = ProjectId::Parse(value.at("id").get_ref<const std::string&>());
        if (!id)
            return std::unexpected(id.error());
        std::vector<ProjectRelativePath> inputs, outputs;
        for (auto* paths : {&inputs, &outputs})
        {
            const auto& array = value.at(paths == &inputs ? "inputs" : "outputs");
            if (!array.is_array() || array.size() > MaximumProjectPaths)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            for (const auto& entry : array)
            {
                auto path = ProjectRelativePath::Parse(entry.get_ref<const std::string&>());
                if (!path)
                    return std::unexpected(path.error());
                paths->push_back(std::move(*path));
            }
        }
        return ProjectDefinition::Create(std::move(*id), {1, 2, 3}, std::move(inputs),
                                         std::move(outputs));
    }

    bool Matches(const ue::TResult<ProjectDefinition>& project, std::size_t count)
    {
        if (!project || !project->HasValue() || project->Id().Text() != "example.project" ||
            project->Version().Major != 1 || project->Version().Minor != 2 ||
            project->Version().Patch != 3 || project->Inputs().size() != count ||
            project->Outputs().size() != 1 || project->Outputs()[0].Text() != "result.bin")
            return false;
        for (std::size_t index = 0; index < count; ++index)
        {
            // Fixed width input names avoid allocating while verifying output.
            const std::array expected{'s',
                                      'r',
                                      'c',
                                      '/',
                                      'f',
                                      static_cast<char>('0' + index / 100),
                                      static_cast<char>('0' + index / 10 % 10),
                                      static_cast<char>('0' + index % 10),
                                      '.',
                                      'c',
                                      'p',
                                      'p'};
            if (project->Inputs()[index].Text() !=
                std::string_view{expected.data(), expected.size()})
                return false;
        }
        return true;
    }

    bool Compare(std::size_t count)
    {
        std::string document = R"({"schema":1,"id":"example.project","version":"1.2.3","inputs":[)";
        for (std::size_t index = 0; index < count; ++index)
        {
            if (index != 0)
                document += ',';
            document += "\"src/f";
            document += static_cast<char>('0' + index / 100);
            document += static_cast<char>('0' + index / 10 % 10);
            document += static_cast<char>('0' + index % 10);
            document += ".cpp\"";
        }
        document += R"(],"outputs":["result.bin"]})";
        const auto reference = [&] { return Matches(Reference(document), count); };
        const auto actual = [&] { return Matches(ParseProject(document), count); };
        if (!reference() || !actual())
            return false;
        constexpr unsigned iterations = 32;
#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        using namespace ue::benchmarks;
        SAllocationStats baseline{}, project{};
        {
            const AllocationScope scope{baseline};
            for (unsigned index = 0; index < iterations; ++index)
                if (!reference())
                    return false;
        }
        {
            const AllocationScope scope{project};
            for (unsigned index = 0; index < iterations; ++index)
                if (!actual())
                    return false;
        }
        if (baseline.Allocations != baseline.Deallocations ||
            project.Allocations != project.Deallocations || baseline.Allocations == 0 ||
            project.Allocations == 0)
            return false;
        std::cout << "Project valid inputs=" << count << " operations=" << iterations
                  << " dom_allocations=" << baseline.Allocations
                  << " dom_bytes=" << baseline.RequestedBytes
                  << " sax_allocations=" << project.Allocations
                  << " sax_bytes=" << project.RequestedBytes << '\n';
#else
        using Clock = std::chrono::steady_clock;
        const auto measure = [](auto&& operation, double& elapsed)
        {
            const auto start = Clock::now();
            for (unsigned index = 0; index < iterations; ++index)
                if (!operation())
                    return false;
            elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count() /
                      static_cast<double>(iterations);
            return true;
        };
        std::array<double, 7> baseline{}, project{};
        for (std::size_t index = 0; index < baseline.size(); ++index)
        {
            const bool ok =
                index % 2 == 0
                    ? measure(reference, baseline[index]) && measure(actual, project[index])
                    : measure(actual, project[index]) && measure(reference, baseline[index]);
            if (!ok)
                return false;
            std::cout << "Project valid inputs=" << count << " sample=" << index + 1
                      << " dom_us=" << baseline[index] << " sax_us=" << project[index] << '\n';
        }
        std::sort(baseline.begin(), baseline.end());
        std::sort(project.begin(), project.end());
        std::cout << "Project valid inputs=" << count
                  << " dom_min/median/max_us=" << baseline.front() << '/' << baseline[3] << '/'
                  << baseline.back() << " sax_min/median/max_us=" << project.front() << '/'
                  << project[3] << '/' << project.back() << '\n';
#endif
        return true;
    }
} // namespace

int main()
{
    return Compare(1) && Compare(64) && Compare(256) ? EXIT_SUCCESS : EXIT_FAILURE;
}
