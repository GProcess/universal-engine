#include "SequenceBenchmarkOperations.hpp"

namespace ue::benchmarks::sequence
{
    // Match the same outer input/condition and two independently admitted node
    // calls. Specialized direct reference retains both output owners.
    bool Direct(const examples::sequence::SArithmeticFixture& fixture)
    {
        const auto outer = fixture.Interface.View;

        if (!examples::sequence::Admit(fixture.Definition, fixture.Inputs) ||
            !outer.CheckMandatoryProperties() || !outer.ValidateBefore(fixture.Inputs))
        {
            return false;
        }

        const auto first = invocation::Invoke(fixture.First.Binding, fixture.First.Endpoint,
                                             fixture.Inputs,
                                             {.Admit = examples::sequence::AdmitNode});

        if (!first || first->Find("output") == nullptr)
        {
            return false;
        }

        const std::array next{contract::SNamedArgument{"input", first->Find("output")->Value}};
        const auto second = invocation::Invoke(fixture.Second.Binding, fixture.Second.Endpoint, next,
                                              {.Admit = examples::sequence::AdmitNode});

        return second && outer.ValidateAfter(fixture.Inputs, second->Arguments()) &&
               examples::sequence::HasAnswer(second->Arguments(), 42);
    }

    bool Composed(const examples::sequence::SArithmeticFixture& fixture)
    {
        const auto result = fixture.Plan.Execute(fixture.Inputs, examples::sequence::Policy);
        return result && examples::sequence::HasAnswer(result->Arguments(), 42);
    }
} // namespace ue::benchmarks::sequence
