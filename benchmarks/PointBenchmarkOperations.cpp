#include "PointBenchmarkOperations.hpp"

namespace ue::benchmarks::points
{
    bool Direct(const examples::points::SPrepared& fixture)
    {
        const auto& f = fixture.Fixture;
        const auto candidates = fixture.Catalog.Discover(fixture.Point);
        if (!candidates || candidates->size() != 1 ||
            candidates->front().Availability != contributions::EContributionAvailability::Available)
        {
            return false;
        }
        const auto& candidate = candidates->front();
        if (!examples::points::Allow(extension::EPointAction::Consume, f.Point, &candidate))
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
