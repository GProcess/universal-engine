#include <ue/execution/ExecutionLifecycle.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

namespace
{
    using ue::execution::EExecutionState;
    using ue::execution::ExecutionLifecycle;
    using State = EExecutionState;
    using Operation = ue::TResult<void> (ExecutionLifecycle::*)() noexcept;

    static_assert(std::is_nothrow_default_constructible_v<ExecutionLifecycle>);
    static_assert(std::is_nothrow_destructible_v<ExecutionLifecycle>);
    static_assert(!std::is_copy_constructible_v<ExecutionLifecycle>);
    static_assert(!std::is_move_constructible_v<ExecutionLifecycle>);
    static_assert(!std::is_copy_assignable_v<ExecutionLifecycle>);
    static_assert(!std::is_move_assignable_v<ExecutionLifecycle>);
    static_assert(
        std::is_same_v<decltype(std::declval<const ExecutionLifecycle&>().State()), State>);
    static_assert(noexcept(std::declval<const ExecutionLifecycle&>().State()));
    static_assert(noexcept(std::declval<const ExecutionLifecycle&>().IsTerminal()));

    constexpr std::array<Operation, 5> Operations{
        &ExecutionLifecycle::Accept, &ExecutionLifecycle::Reject, &ExecutionLifecycle::MarkPending,
        &ExecutionLifecycle::Start, &ExecutionLifecycle::Terminate};

    struct SRow
    {
        State Initial;
        bool Terminal;
        std::array<std::optional<State>, Operations.size()> Expected;
    };

    constexpr std::array Rows{
        SRow{State::Requested,
             false,
             {State::Accepted, State::Rejected, std::nullopt, std::nullopt, std::nullopt}},
        SRow{State::Accepted,
             false,
             {std::nullopt, std::nullopt, State::Pending, State::Running, State::Terminated}},
        SRow{State::Pending,
             false,
             {std::nullopt, std::nullopt, std::nullopt, State::Running, State::Terminated}},
        SRow{State::Running,
             false,
             {std::nullopt, std::nullopt, std::nullopt, std::nullopt, State::Terminated}},
        SRow{State::Rejected,
             true,
             {std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt}},
        SRow{State::Terminated,
             true,
             {std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt}}};

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    bool ReachState(ExecutionLifecycle& lifecycle, State state)
    {
        switch (state)
        {
        case State::Requested:
            return true;
        case State::Accepted:
            return lifecycle.Accept().has_value();
        case State::Pending:
            return lifecycle.Accept() && lifecycle.MarkPending();
        case State::Running:
            return lifecycle.Accept() && lifecycle.Start();
        case State::Rejected:
            return lifecycle.Reject().has_value();
        case State::Terminated:
            return lifecycle.Accept() && lifecycle.Terminate();
        }

        return false;
    }

    bool TestTransitionMatrix()
    {
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);
        std::size_t allowed = 0;
        std::size_t refused = 0;

        for (const auto& row : Rows)
        {
            for (std::size_t index = 0; index < Operations.size(); ++index)
            {
                ExecutionLifecycle lifecycle;
                if (!Check(ReachState(lifecycle, row.Initial) && lifecycle.State() == row.Initial &&
                               lifecycle.IsTerminal() == row.Terminal,
                           "Reach the specified initial state"))
                {
                    return false;
                }

                const auto snapshot = lifecycle.State();
                const auto result = (lifecycle.*Operations[index])();
                const auto expected = row.Expected[index];
                const auto target = expected.value_or(row.Initial);
                const bool terminal = target == State::Rejected || target == State::Terminated;

                if (!Check(result.has_value() == expected.has_value(), "Transition permission") ||
                    !Check(lifecycle.State() == target, "Transition target or preserved state") ||
                    !Check(lifecycle.IsTerminal() == terminal, "Terminal classification") ||
                    !Check(snapshot == row.Initial, "Snapshot remains independent"))
                {
                    return false;
                }

                if (expected)
                {
                    ++allowed;
                }
                else
                {
                    if (!Check(result.error() == invalid, "Exact InvalidState error"))
                    {
                        return false;
                    }
                    ++refused;
                }
            }
        }

        if (!Check(allowed == 8 && refused == 22, "Exhaustive transition counts"))
        {
            return false;
        }

        std::cout << "Lifecycle transition matrix: " << allowed << " allowed, " << refused
                  << " refused\n";
        return true;
    }

    bool TestExecutionPaths()
    {
        ExecutionLifecycle direct;
        ExecutionLifecycle deferred;
        ExecutionLifecycle endedBeforeStart;
        ExecutionLifecycle independent;

        return Check(direct.Accept() && direct.Start() && direct.Terminate() && direct.IsTerminal(),
                     "Accepted execution can run immediately and terminate") &&
               Check(deferred.Accept() && deferred.MarkPending() && deferred.Start() &&
                         deferred.Terminate() && deferred.IsTerminal(),
                     "Deferred execution can start and terminate") &&
               Check(endedBeforeStart.Accept() && endedBeforeStart.MarkPending() &&
                         endedBeforeStart.Terminate() && endedBeforeStart.IsTerminal(),
                     "Pending execution can end without starting") &&
               Check(independent.State() == State::Requested && !independent.IsTerminal(),
                     "Independent records do not share state");
    }
} // namespace

int main()
{
    if (!TestTransitionMatrix() || !TestExecutionPaths())
    {
        return EXIT_FAILURE;
    }

    std::cout << "ExecutionLifecycle: size=" << sizeof(ExecutionLifecycle)
              << ", alignment=" << alignof(ExecutionLifecycle) << " bytes\n";
    std::cout << "All execution lifecycle tests passed.\n";
    return EXIT_SUCCESS;
}
