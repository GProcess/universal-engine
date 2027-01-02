#include "../development/src/GitObservation.hpp"
#include "../development/src/TestEvidence.hpp"

#include <cstdlib>
#include <string>
#include <utility>

namespace
{
    using namespace ue::development;
    using namespace ue::development::detail;
    using namespace std::string_view_literals;

    static_assert(!std::is_copy_constructible_v<GitObservation>);
    static_assert(!std::is_move_constructible_v<GitObservation>);
    static_assert(!std::is_move_constructible_v<GitReadWindow>);

    SToolResult Success(std::string_view bytes = {})
    {
        SToolResult result;
        result.ExitCode = 0;
        result.MayHaveRun = true;
        const auto data = std::as_bytes(std::span(bytes));
        if (!data.empty())
            result.Stdout.Retained.assign(data.begin(), data.end());
        result.Stdout.Observed = data.size();
        return result;
    }

    bool Commands()
    {
        const auto error = std::make_error_code(std::errc::io_error);
        const auto refused = [](auto invalidate)
        {
            auto result = Success();
            invalidate(result);
            return !CompleteToolSuccess(result);
        };
        return !CompleteToolSuccess({}) && CompleteToolSuccess(Success("x\0"sv)) &&
               refused([](auto& r) { r.ExitCode.reset(); }) &&
               refused([](auto& r) { r.ExitCode = 1; }) && refused([](auto& r) { r.Signal = 9; }) &&
               refused([](auto& r) { r.MayHaveRun = false; }) &&
               refused([](auto& r) { r.StopCause = EToolStopCause::Deadline; }) &&
               refused([&](auto& r) { r.LaunchError = error; }) &&
               refused([&](auto& r) { r.StopError = error; }) &&
               refused([&](auto& r) { r.ObservationError = error; }) &&
               refused([](auto& r) { r.CleanupExpired = true; }) &&
               refused([](auto& r) { r.NativeStatusIncomplete = true; }) &&
               refused([](auto& r) { r.Stdout.Truncated = true; }) &&
               refused([](auto& r) { r.Stderr.Incomplete = true; }) &&
               refused([](auto& r) { r.Stdout.CountSaturated = true; }) &&
               refused([](auto& r) { ++r.Stderr.Observed; }) &&
               refused(
                   [](auto& r)
                   {
                       r.Stdout.Retained.resize(MaximumRetainedOutput + 1);
                       r.Stdout.Observed = r.Stdout.Retained.size();
                   });
    }

    bool Tests()
    {
        using enum ECaseOutcome;
        using V = ETestVerdict;
        constexpr STestRun id{2, 3};
        constexpr std::array required{"a"sv, "c"sv};
        std::array cases{STestCase{"a", Passed}, STestCase{"b", Skipped}, STestCase{"c", Passed}};
        auto command = Success();
        STestReport report{id, cases, true};
        const auto verdict = [&] { return ValidateTests(command, id, required, report); };
        if (verdict() != V::Validated ||
            ValidateTests(command, id, {}, report) != V::InvalidEvidence ||
            ValidateTests(command, {2, 4}, required, report) != V::InvalidEvidence ||
            ValidateTests(command, {1, 3}, required, report) != V::InvalidEvidence)
            return false;
        report.Complete = false;
        if (verdict() != V::InvalidEvidence)
            return false;
        report.Complete = true;
        report.Cases = report.Cases.first(2);
        if (verdict() != V::MissingRequired)
            return false;
        report.Cases = cases;
        for (auto outcome : {Disabled, Skipped, Unknown, Failed, static_cast<ECaseOutcome>(99)})
        {
            cases.back().Outcome = outcome;
            if (verdict() == V::Validated)
                return false;
        }
        cases.back().Outcome = Passed;
        for (auto name : {""sv, "a"sv, "c"sv, "b\0"sv, "\xff"sv})
        {
            cases[1].Name = name;
            if (verdict() != V::InvalidEvidence)
                return false;
        }
        cases[1] = {"b", Failed};
        if (verdict() != V::Failed)
            return false;
        cases[1].Outcome = Passed;
        constexpr std::array duplicate{"a"sv, "a"sv};
        constexpr std::array reversed{"c"sv, "a"sv};
        if (ValidateTests(command, id, duplicate, report) != V::InvalidEvidence ||
            ValidateTests(command, id, reversed, report) != V::InvalidEvidence)
            return false;
        command.StopCause = EToolStopCause::OutputLimit;
        if (verdict() != V::CommandFailure)
            return false;
        const std::string name(MaximumRetainedOutput, 'a');
        for (const auto size : {MaximumRetainedOutput - 1, MaximumRetainedOutput})
        {
            const std::array names{std::string_view(name.data(), size)};
            const std::array rows{STestCase{names[0], Passed}};
            if ((ValidateTests(Success(), id, names, {id, rows, true}) == V::Validated) !=
                (size < MaximumRetainedOutput))
                return false;
        }
        return true;
    }

    struct Fixture
    {
        std::array<SToolResult, 4> Results{};
        unsigned Reads = 0;
        unsigned Begins = 0;
        unsigned Ends = 0;
        bool Admit = true;
        bool Stable = true;
        bool Held = false;
        bool Outside = false;
        bool DenyRead = false;

        explicit Fixture(std::size_t width)
        {
            const std::string id(width, 'a');
            const std::string other(width, 'b');
            const std::string zeros(width, '0');
            Results[0] = Success(id + "\n");
            Results[1] = Success("1 MM N... 100644 100644 100644 " + id + " " + other +
                                 std::string(" file\0? x\t\n\xff\0"sv));
            Results[2] =
                Success(":100644 100644 " + id + " " + other + std::string(" M\0file\0"sv));
            Results[3] =
                Success(":100644 100644 " + other + " " + zeros + std::string(" M\0file\0"sv));
        }

        static ue::TResult<SToolResult> Read(void* raw, EGitQuery query) noexcept
        {
            auto& fixture = *static_cast<Fixture*>(raw);
            ++fixture.Reads;
            fixture.Outside |= !fixture.Held;
            if (fixture.DenyRead)
                return std::unexpected(std::make_error_code(std::errc::permission_denied));
            return std::move(fixture.Results[static_cast<std::size_t>(query)]);
        }

        static bool Begin(void* raw) noexcept
        {
            auto& fixture = *static_cast<Fixture*>(raw);
            ++fixture.Begins;
            fixture.Held = fixture.Admit;
            return fixture.Held;
        }

        static bool End(void* raw) noexcept
        {
            auto& fixture = *static_cast<Fixture*>(raw);
            ++fixture.Ends;
            return std::exchange(fixture.Held, false) && fixture.Stable;
        }

        SGitReader Host(std::size_t width = 40) noexcept
        {
            return {this, width, Read, Begin, End};
        }
    };

    bool Git()
    {
        for (const std::size_t width : {40U, 64U})
        {
            Fixture f(width);
            const GitReadWindow read(f.Host(width));
            if (!read.Coherent() || read.Count() != 4 || read.At(4) || f.Outside || f.Held ||
                f.Reads != 4 || f.Begins != 1 || f.Ends != 1 ||
                read.At(0)->Revision() != std::string(width, 'a'))
                return false;
            unsigned seen = 0;
            const auto visit = [&](const SGitChange& item) noexcept
            {
                if ((item.Index == 'M' && item.WorkTree == 'M' && item.Path == "file") ||
                    (item.Index == '?' && item.Path == "x\t\n\xff"sv))
                    ++seen;
            };
            if (!read.At(1)->Changes(visit) || seen != 2)
                return false;
        }
        Fixture isolated(40);
        auto single = isolated.Host();
        single.Begin = nullptr;
        const GitObservation raw(single, EGitQuery::Staged);
        if (!raw.Complete() || isolated.Reads != 1 || isolated.Begins ||
            GitReadWindow(single).Count() || isolated.Reads != 1)
            return false;

        Fixture denied(40);
        denied.Admit = false;
        if (GitReadWindow(denied.Host()).Count() || denied.Reads || denied.Ends)
            return false;
        Fixture changed(40);
        changed.Stable = false;
        const GitReadWindow stale(changed.Host());
        if (stale.Coherent() || stale.Count() != 4 || !stale.At(3)->Complete() || changed.Ends != 1)
            return false;

        Fixture forbidden(40);
        forbidden.DenyRead = true;
        const GitReadWindow failed(forbidden.Host());
        if (failed.Coherent() || failed.Count() != 1 || failed.At(0)->Result() ||
            forbidden.Ends != 1 || forbidden.Reads != 1)
            return false;

        for (std::size_t index = 0; index < 4; ++index)
        {
            Fixture f(40);
            auto& output = f.Results[index].Stdout;
            output.Retained.pop_back();
            --output.Observed;
            const GitReadWindow partial(f.Host());
            unsigned visits = 0;
            if (partial.Coherent() || partial.Count() != index + 1 || f.Ends != 1 ||
                partial.At(index)->Complete() ||
                partial.At(index)->Changes([&](const SGitChange&) noexcept { ++visits; }) || visits)
                return false;
        }
        for (auto invalid : {"2 R. bad\0"sv, "u UU invalid\0"sv, "? \0"sv, "? x\0bad"sv,
                             "1 MM N... 000000 100644 100644 0 0 bad\0"sv})
        {
            Fixture f(40);
            f.Results[1] = Success(invalid);
            if (GitObservation(f.Host(), EGitQuery::Status).Complete())
                return false;
        }
        Fixture mismatch(64);
        if (GitObservation(mismatch.Host(), EGitQuery::Revision).Complete())
            return false;
        Fixture uncertain(40);
        uncertain.Results[2].Stderr.Truncated = true;
        if (GitReadWindow(uncertain.Host()).Coherent() || uncertain.Reads != 3 ||
            uncertain.Ends != 1)
            return false;
        Fixture invalidHost(40);
        if (GitReadWindow(invalidHost.Host(0)).Count() != 0 || invalidHost.Begins != 0 ||
            GitObservation(invalidHost.Host(), static_cast<EGitQuery>(100)).Complete() ||
            invalidHost.Reads != 0)
            return false;
        Fixture clean(40);
        clean.Results[1] = Success();
        clean.Results[2] = Success();
        clean.Results[3] = Success();
        return GitReadWindow(clean.Host()).Coherent();
    }
} // namespace

int main()
{
    return Commands() && Tests() && Git() ? EXIT_SUCCESS : EXIT_FAILURE;
}
