#include "ControlFixture.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace
{
    namespace ctrl = ue::examples::control;
    namespace comp = ue::composition;

    static_assert(!std::is_copy_constructible_v<comp::ControlOutputs>);
    static_assert(std::is_nothrow_move_constructible_v<comp::ControlOutputs>);

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void TestConditional()
    {
        ctrl::SFixture f;
        Require(f.Predicate.State.Calls == 0 && f.Finalizer.State.Calls == 0 &&
                    f.Alternative.State.Calls == 0,
                "Pure plan construction");
        f.Initial.Value = 2;
        auto selected = f.Conditional.Execute(f.Inputs, ctrl::Policy);
        Require(selected && selected->SelectedBranch() == true &&
                    selected->CompletedInvocations() == 2 &&
                    ctrl::Answer(selected->Arguments())->Value == 2 &&
                    f.Finalizer.State.Calls == 1 && f.Alternative.State.Calls == 0,
                "Only true branch executes");
        f.Initial.Value = 4;
        const auto alternative = f.Conditional.Execute(f.Inputs, ctrl::Policy);
        Require(alternative && alternative->SelectedBranch() == false &&
                    ctrl::Answer(alternative->Arguments())->Value == 8 &&
                    f.Finalizer.State.Calls == 1 && f.Alternative.State.Calls == 1,
                "Only false branch executes");

        const auto denied = f.Conditional.Execute(f.Inputs, {});
        Require(!denied && denied.error().Phase == comp::EControlPhase::Admission &&
                    denied.error().CompletedInvocations == 0,
                "Outer admission required");
        f.Predicate.State.Fail = true;
        const auto failed = f.Conditional.Execute(f.Inputs, ctrl::Policy);
        Require(!failed && failed.error().Phase == comp::EControlPhase::Predicate &&
                    failed.error().Child && !failed.error().Branch &&
                    f.Finalizer.State.Calls == 1 && f.Alternative.State.Calls == 1,
                "Predicate failure does not select fallback");
        f.Predicate.State.Fail = false;
        f.Alternative.State.Fail = true;
        const auto branchFailure = f.Conditional.Execute(f.Inputs, ctrl::Policy);
        Require(!branchFailure && branchFailure.error().Phase == comp::EControlPhase::Branch &&
                    branchFailure.error().Branch == false &&
                    branchFailure.error().CompletedInvocations == 1 &&
                    branchFailure.error().Child->Invocation->BehaviorCalled(),
                "Preserve branch failure and progress");
        Require(!comp::ControlPlan::CreateConditional(f.ResultContract.View, f.Predicate.Child(),
                                                      f.Finalizer.Child(), f.Body.Child(),
                                                      f.Boolean, 2),
                "Incompatible unselected branch refused");
        const auto otherBoolean = ctrl::Representation<bool>("example.control.other_bool");
        Require(!comp::ControlPlan::CreateConditional(f.ResultContract.View, f.Predicate.Child(),
                                                      f.Finalizer.Child(), f.Alternative.Child(),
                                                      otherBoolean, 2),
                "Exact predicate association required");
        Require(!comp::ControlPlan::CreateConditional(f.ResultContract.View, f.Predicate.Child(),
                                                      f.Finalizer.Child(), f.Alternative.Child(),
                                                      f.Number, 2),
                "Non-boolean representation refused");
        Require(!comp::ControlPlan::CreateConditional(f.ResultContract.View, f.Predicate.Child(),
                                                      f.Finalizer.Child(), f.Alternative.Child(),
                                                      f.Boolean, 1),
                "Worst case invocation budget");
    }

    void TestRepetition()
    {
        for (const int initial : {3, 2, 0})
        {
            ctrl::SFixture f;
            f.Initial.Value = initial;
            unsigned int destroyed = 0;
            f.Body.State.Destroyed = &destroyed;
            f.Finalizer.State.Destroyed = &destroyed;
            const auto iterations = static_cast<std::size_t>(3 - initial);

            {
                auto result = f.Repetition.Execute(f.Inputs, ctrl::Policy);
                Require(result && !result->SelectedBranch() &&
                            result->CompletedIterations() == iterations &&
                            result->CompletedInvocations() == 2 * iterations + 2 &&
                            destroyed == 0 && f.Finalizer.State.Calls == 1,
                        "Zero, one and multiple iterations");
                auto moved = std::move(*result);
                const auto* number = ctrl::Answer(moved.Arguments());
                Require(number != nullptr && number->Value == 3 && result->Arguments().empty(),
                        "Owned final result after move");
                const auto* state = number->Previous;
                for (std::size_t i = 0; i < iterations; ++i)
                {
                    Require(state != nullptr && state->Value == 3 - static_cast<int>(i),
                            "Earlier noncloneable state remains alive");
                    state = state->Previous;
                }
                Require(state == &f.Initial && destroyed == 0, "Borrowed initial state unchanged");
            }

            Require(destroyed == iterations + 1, "Release all state owners");
        }

        ctrl::SFixture f;
        unsigned int destroyed = 0;
        f.Body.State.Destroyed = &destroyed;
        f.Predicate.State.Target = 10;
        const auto limited = f.Repetition.Execute(f.Inputs, ctrl::Policy);
        Require(!limited && limited.error().Phase == comp::EControlPhase::Limit &&
                    limited.error().CompletedIterations == 3 &&
                    limited.error().CompletedInvocations == 7 && f.Finalizer.State.Calls == 0 &&
                    destroyed == 3,
                "Limit refuses another body and releases states");
        const auto zero = comp::ControlPlan::CreateRepetition(
                              f.ResultContract.View, f.Predicate.Child(), f.Body.Child(),
                              f.Finalizer.Child(), f.Boolean, {0, 2})
                              .value();
        const auto zeroFailure = zero.Execute(f.Inputs, ctrl::Policy);
        Require(!zeroFailure && zeroFailure.error().Phase == comp::EControlPhase::Limit &&
                    zeroFailure.error().CompletedIterations == 0,
                "Zero budget with true predicate");
        f.Predicate.State.Target = 0;
        Require(zero.Execute(f.Inputs, ctrl::Policy).has_value(),
                "Zero budget false predicate finalizes");
        f.Predicate.State.Target = 3;
        Require(!comp::ControlPlan::CreateRepetition(f.ResultContract.View, f.Predicate.Child(),
                                                     f.Finalizer.Child(), f.Finalizer.Child(),
                                                     f.Boolean, {3, 8}),
                "Incompatible state name rejected");
        Require(!comp::ControlPlan::CreateRepetition(f.ResultContract.View, f.Predicate.Child(),
                                                     f.Body.Child(), f.Finalizer.Child(), f.Boolean,
                                                     {3, 7}),
                "Insufficient worst-case budget");
        constexpr auto max = std::numeric_limits<std::size_t>::max();
        Require(!comp::ControlPlan::CreateRepetition(f.ResultContract.View, f.Predicate.Child(),
                                                     f.Body.Child(), f.Finalizer.Child(), f.Boolean,
                                                     {max, max}),
                "Overflow refused");
        f.Finalizer.State.Fail = true;
        const auto finalFailure = f.Repetition.Execute(f.Inputs, ctrl::Policy);
        Require(!finalFailure && finalFailure.error().Phase == comp::EControlPhase::Finalizer &&
                    finalFailure.error().CompletedIterations == 3 && finalFailure.error().Child &&
                    destroyed == 6,
                "Finalizer failure retains progress without publication");
    }

    void TestBoundaries()
    {
        ctrl::SFixture f;
        std::stop_source stop;
        f.Body.State.Stop = &stop;
        const auto cancelled =
            f.Repetition.Execute(f.Inputs, ctrl::Policy, {.Stop = stop.get_token()});
        Require(!cancelled && cancelled.error().Phase == comp::EControlPhase::Body &&
                    cancelled.error().Error == std::errc::operation_canceled &&
                    cancelled.error().CompletedIterations == 0 &&
                    cancelled.error().CompletedInvocations == 2 && f.Finalizer.State.Calls == 0,
                "Cancelled child preserves completed invocation");
        const auto expired = f.Repetition.Execute(f.Inputs, ctrl::Policy,
                                                  {.Deadline = ue::execution::Deadline::min()});
        Require(!expired && expired.error().Phase == comp::EControlPhase::Boundary &&
                    expired.error().Error == std::errc::timed_out &&
                    expired.error().CompletedInvocations == 0,
                "Deadline before execution");
        f.Body.State.Stop = nullptr;
        f.Body.State.Fail = true;
        const auto failed = f.Repetition.Execute(f.Inputs, ctrl::Policy);
        Require(!failed && failed.error().Phase == comp::EControlPhase::Body &&
                    failed.error().CompletedIterations == 0 && failed.error().Child,
                "First body failure");
    }
} // namespace

int main()
{
    try
    {
        TestConditional();
        TestRepetition();
        TestBoundaries();
        std::cout << "Structured control: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
