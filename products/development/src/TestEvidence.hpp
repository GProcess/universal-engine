#pragma once

#include "PortableText.hpp"
#include "ToolResultChecks.hpp"

#include <span>
#include <string_view>

namespace ue::development::detail
{
    enum class ECaseOutcome
    {
        Unknown,
        Passed,
        Failed,
        Skipped,
        Disabled
    };

    struct STestCase
    {
        std::string_view Name;
        ECaseOutcome Outcome = ECaseOutcome::Unknown;
    };

    struct STestRun
    {
        std::uint64_t Workspace = 0;
        std::uint64_t Invocation = 0;
        bool operator==(const STestRun&) const = default;
    };

    struct STestReport
    {
        STestRun Run;
        std::span<const STestCase> Cases;
        bool Complete = false;
    };

    enum class ETestVerdict
    {
        Unverified,
        CommandFailure,
        InvalidEvidence,
        MissingRequired,
        RequiredNotRun,
        Failed,
        Validated
    };

    // The host binds a fresh report to the collected invocation. IDs come
    // from that trusted association, never from test output. Both sequences
    // are borrowed for this call and strictly ordered by exact UTF-8 bytes.
    [[nodiscard]] inline ETestVerdict ValidateTests(const SToolResult& result, STestRun expected,
                                                    std::span<const std::string_view> required,
                                                    STestReport report) noexcept
    {
        if (!CompleteToolSuccess(result))
            return ETestVerdict::CommandFailure;
        if (!expected.Workspace || !expected.Invocation || report.Run != expected ||
            !report.Complete || required.empty())
            return ETestVerdict::InvalidEvidence;

        // Charge at least one separator per entry before inspecting bytes.
        const auto ordered = [](const auto& items, auto nameOf)
        {
            std::size_t remaining = MaximumRetainedOutput;
            if (items.size() > remaining / 2)
                return false;
            std::string_view previous;
            for (const auto& item : items)
            {
                const auto name = nameOf(item);
                if (name.empty() || name.size() >= remaining || name.find('\0') != name.npos ||
                    !product_detail::ValidUtf8(name) || name <= previous)
                    return false;
                remaining -= name.size() + 1;
                previous = name;
            }
            return true;
        };
        if (!ordered(required, [](std::string_view name) { return name; }) ||
            !ordered(report.Cases, [](const STestCase& test) { return test.Name; }))
            return ETestVerdict::InvalidEvidence;

        for (const auto& test : report.Cases)
        {
            if (!required.empty() && required.front() < test.Name)
                return ETestVerdict::MissingRequired;
            const bool mandatory = !required.empty() && required.front() == test.Name;
            switch (test.Outcome)
            {
            case ECaseOutcome::Passed:
                break;
            case ECaseOutcome::Skipped:
            case ECaseOutcome::Disabled:
                if (mandatory)
                    return ETestVerdict::RequiredNotRun;
                break;
            case ECaseOutcome::Failed:
                return ETestVerdict::Failed;
            default:
                return ETestVerdict::InvalidEvidence;
            }
            if (mandatory)
                required = required.subspan(1);
        }
        return required.empty() ? ETestVerdict::Validated : ETestVerdict::MissingRequired;
    }
} // namespace ue::development::detail
