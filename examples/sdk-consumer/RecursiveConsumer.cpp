#include "RecursiveFixture.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace
{
    namespace rec = ue::examples::recursive;
    namespace comp = ue::composition;
    namespace ctrl = ue::examples::control;

    static_assert(!std::is_copy_constructible_v<comp::RecursiveOutputs>);
    static_assert(std::is_nothrow_move_constructible_v<comp::RecursiveOutputs>);

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void TestNested()
    {
        rec::SFixture f;
        ue::contributions::ContributionCatalog catalog;
        Require(catalog.Register(f.Root.View,
                                 ue::contributions::EContributionAvailability::Available).has_value(),
                "Register composition");
        const auto found = catalog.Find(f.Root.Descriptor.Id(), f.Root.Descriptor.Version());
        Require(found && &found->Contribution.Descriptor() == &f.Root.Descriptor,
                "Discover exact contribution");
        const auto binding = ue::contributions::ContributionBinding::Create(
            f.Control.ResultContract.View, found->Contribution);
        Require(binding.has_value(), "Bind composition");
        unsigned int destroyed = 0;
        f.Control.Body.State.Destroyed = &destroyed;
        f.Control.Finalizer.State.Destroyed = &destroyed;
        {
            auto result = comp::RecursiveExecution::Execute(
                *binding, f.RootEndpoint, f.Control.Inputs, ctrl::Policy, f.Scopes,
                rec::SFixture::Limits);
            Require(result && result->CompletedInvocations() == 8 && destroyed == 0,
                    "Nested repetition");
            auto moved = std::move(*result);
            const auto* number = ctrl::Answer(moved.Arguments());
            Require(number != nullptr && number->Value == 3 && result->Arguments().empty(),
                    "Moved nested result");
            Require(number->Previous != nullptr && number->Previous->Value == 3,
                    "Retained body state");
        }
        Require(destroyed == 4, "All nested owners released");
    }

    void TestRefusals()
    {
        rec::SFixture f;
        const auto depth = f.Execute({2, 32, 8});
        Require(!depth && depth.error().Error == std::errc::value_too_large &&
                    depth.error().Path.size() == 2,
                "Depth bound");
        Require(!f.Execute({3, 4, 8}) && !f.Execute({3, 32, 7}),
                "Aggregate activation and invocation bounds");
        Require(!comp::RecursiveExecution::Execute(
                    f.Leaf.Binding, f.RootEndpoint, f.Control.Inputs, ctrl::Policy, f.Scopes,
                    rec::SFixture::Limits),
                "Exact endpoint association");
        Require(!comp::RecursiveExecution::Execute(
                    f.Root.Binding, f.RootEndpoint, f.Control.Inputs, ctrl::Policy, {},
                    rec::SFixture::Limits),
                "Missing explicit scopes");
        f.MiddleSteps[0] = {0, f.Root.Binding, f.RootEndpoint, ctrl::Policy};
        const auto cycle = f.Execute();
        Require(!cycle && cycle.error().Error == std::errc::invalid_argument &&
                    cycle.error().Path.size() == 2 && f.Control.Predicate.State.Calls == 0,
                "Indirect cycle before callbacks");
        f.MiddleSteps[0] = {0, f.Leaf.Binding, f.LeafEndpoint, ctrl::Policy};
        f.Control.Finalizer.State.Fail = true;
        const auto failure = f.Execute();
        Require(!failure && failure.error().Path.size() == 2 &&
                    failure.error().CompletedInvocations == 7 &&
                    std::get<comp::SControlFailure>(failure.error().Child).Phase ==
                        comp::EControlPhase::Finalizer,
                "Original nested failure and progress");
        f.Control.Finalizer.State.Fail = false;
        std::stop_source stop;
        f.Control.Body.State.Stop = &stop;
        const auto cancelled = f.Execute(rec::SFixture::Limits, {.Stop = stop.get_token()});
        Require(!cancelled && cancelled.error().Error == std::errc::operation_canceled &&
                    cancelled.error().CompletedInvocations == 2,
                "Shared cancellation");
        const auto expired =
            f.Execute(rec::SFixture::Limits, {.Deadline = ue::execution::Deadline::min()});
        Require(!expired && expired.error().Error == std::errc::timed_out &&
                    expired.error().CompletedInvocations == 0,
                "Shared deadline");
    }
} // namespace

int main()
{
    try
    {
        TestNested();
        TestRefusals();
        std::cout << "Recursive composition tests passed.\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
