#include "ControlBenchmarkOperations.hpp"

namespace ue::benchmarks::control
{
    // Specialized checked reference, with the same child sequences and
    // retained states. It does not construct or check arbitrary block plans.
    bool Direct(const examples::control::SFixture& fixture)
    {
        const auto outer = fixture.ResultContract.View;
        if (!examples::control::Admit(outer, fixture.Inputs) || !outer.CheckMandatoryProperties() ||
            !outer.ValidateBefore(fixture.Inputs))
        {
            return false;
        }

        std::vector<composition::SequenceOutputs> owners;
        owners.reserve(4);
        auto state = contract::ArgumentSequenceView{fixture.Inputs};
        for (std::size_t i = 0; i <= 3; ++i)
        {
            const auto condition =
                fixture.Predicate.Plan.Execute(state, examples::sequence::Policy);
            if (!condition || condition->Arguments().size() != 1)
            {
                return false;
            }
            const auto* decision = condition->Arguments()[0].Value.NativeView().TryGet<bool>();
            if (decision == nullptr)
            {
                return false;
            }
            if (!*decision)
            {
                auto final = fixture.Finalizer.Plan.Execute(state, examples::sequence::Policy);
                if (!final)
                {
                    return false;
                }
                owners.push_back(std::move(*final));
                const auto* answer = examples::control::Answer(owners.back().Arguments());
                return answer != nullptr && answer->Value == 3 &&
                       outer.ValidateAfter(fixture.Inputs, owners.back().Arguments());
            }
            if (i == 3)
            {
                return false;
            }
            auto next = fixture.Body.Plan.Execute(state, examples::sequence::Policy);
            if (!next)
            {
                return false;
            }
            owners.push_back(std::move(*next));
            state = owners.back().Arguments();
        }
        return false;
    }

    bool Composed(const examples::control::SFixture& fixture)
    {
        const auto result = fixture.Repetition.Execute(fixture.Inputs, examples::control::Policy);
        if (!result)
        {
            return false;
        }
        const auto* answer = examples::control::Answer(result->Arguments());
        return answer != nullptr && answer->Value == 3 && result->CompletedIterations() == 3;
    }
} // namespace ue::benchmarks::control
