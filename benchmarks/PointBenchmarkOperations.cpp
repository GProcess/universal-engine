#include "PointBenchmarkOperations.hpp"

namespace ue::benchmarks::points
{
    bool Direct(const examples::points::SPrepared& fixture)
    {
        const auto& f = fixture.Fixture;
        // Specialized fixed association: the fixture never mutates this scope.
        // Match the prepared invocation, current availability and host admission.
        const contributions::SContributionRegistration candidate{
            f.First.Contribution, contributions::EContributionAvailability::Available};
        if (!f.Point.CheckAssociations() || !f.First.Binding.CheckAssociations() ||
            !examples::points::Allow(extension::EPointAction::Consume, f.Point, &candidate) ||
            !f.Point.CheckAssociations() || !f.First.Binding.CheckAssociations())
        {
            return false;
        }
        const auto result = invocation::Invoke(f.First.Binding, f.First.Endpoint, f.Inputs,
                                               examples::points::SFixture::InvocationPolicy);
        return result && examples::sequence::HasAnswer(result->Arguments(), 21);
    }

    bool Mediated(examples::points::SPrepared& fixture, const extension::PointBinding& binding)
    {
        const auto& f = fixture.Fixture;
        const auto result = fixture.Catalog.Invoke(binding, examples::points::Allow,
                                                   f.First.Endpoint, f.Inputs,
                                                   examples::points::SFixture::InvocationPolicy);
        return result && examples::sequence::HasAnswer(result->Arguments(), 21);
    }
} // namespace ue::benchmarks::points
