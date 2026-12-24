#include "RecursiveBenchmarkOperations.hpp"

namespace ue::benchmarks::recursive
{
    bool Direct(const examples::recursive::SFixture& fixture)
    {
        const auto view = fixture.Control.ResultContract.View;
        const auto inputs = contract::ArgumentSequenceView{fixture.Control.Inputs};
        for (const auto* binding : {&fixture.Root.Binding, &fixture.Middle.Binding,
                                    &fixture.Leaf.Binding})
        {
            if (!binding->CheckAssociations() || !examples::control::Admit(view, inputs) ||
                !view.CheckMandatoryProperties() || !view.ValidateBefore(inputs))
            {
                return false;
            }
        }
        const auto result = fixture.Control.Repetition.ExecuteScoped(
            inputs, examples::control::Policy,
            std::get<composition::SControlScopes>(fixture.Scopes.front()));
        if (!result)
        {
            return false;
        }
        const auto* answer = examples::control::Answer(result->Arguments());
        for (int i = 0; i < 3; ++i)
        {
            if (!view.ValidateAfter(inputs, result->Arguments()))
            {
                return false;
            }
        }
        return answer != nullptr && answer->Value == 3 && result->CompletedInvocations() == 8;
    }

    bool Composed(const examples::recursive::SFixture& fixture)
    {
        const auto result = fixture.Execute();
        if (!result)
        {
            return false;
        }
        const auto* answer = examples::control::Answer(result->Arguments());
        return answer != nullptr && answer->Value == 3 && result->CompletedInvocations() == 8;
    }
}
