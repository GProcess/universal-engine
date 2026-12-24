#include "RecursiveBenchmarkOperations.hpp"

namespace ue::benchmarks::recursive
{
    bool Direct(const examples::recursive::SFixture& fixture)
    {
        const auto view = fixture.Control.ResultContract.View;
        const auto inputs = contract::ArgumentSequenceView{fixture.Control.Inputs};
        const std::array bindings{&fixture.Root.Binding, &fixture.Middle.Binding,
                                  &fixture.Leaf.Binding};
        const std::array endpoints{&fixture.RootEndpoint, &fixture.MiddleEndpoint,
                                   &fixture.LeafEndpoint};
        for (std::size_t i = 0; i < bindings.size(); ++i)
        {
            if (!bindings[i]->CheckAssociations() ||
                !examples::recursive::Admit(*bindings[i], *endpoints[i], inputs, {}) ||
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
} // namespace ue::benchmarks::recursive
