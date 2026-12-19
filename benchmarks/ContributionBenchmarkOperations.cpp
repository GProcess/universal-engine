#include "ContributionBenchmarkOperations.hpp"

#include <ue/Version.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionQuery.hpp>
#include <ue/foundation/Error.hpp>

#include <functional>

namespace ue::benchmarks
{
    bool RunContributionCase(EContributionCase operation,
                             contributions::ContributionCatalog& catalog,
                             contributions::ContributionView candidate,
                             const information::ContributionId& missing, std::size_t count,
                             std::size_t iteration)
    {
        using contributions::EContributionAvailability;

        const auto& descriptor = candidate.Descriptor();

        switch (operation)
        {
        case EContributionCase::FindHit:
        {
            const auto found = catalog.Find(descriptor.Id(), descriptor.Version());

            return found && &found->Contribution.Descriptor() == &descriptor;
        }

        case EContributionCase::FindMiss:
        {
            const auto found = catalog.Find(missing, descriptor.Version());

            return !found && found.error() == make_error_code(EErrorCode::NotFound);
        }

        case EContributionCase::DiscoverNone:
        {
            const auto matches = catalog.Discover({.Id = std::cref(missing)});

            return matches && matches->empty();
        }

        case EContributionCase::DiscoverOne:
        {
            const auto matches = catalog.Discover(
                {.Id = std::cref(descriptor.Id()), .Version = descriptor.Version()});

            return matches && matches->size() == 1 &&
                   &matches->front().Contribution.Descriptor() == &descriptor;
        }

        case EContributionCase::DiscoverAll:
        {
            const auto matches = catalog.Discover();

            return matches && matches->size() == count;
        }

        case EContributionCase::Duplicate:
        {
            const auto result = catalog.Register(candidate);

            return !result && result.error() == make_error_code(EErrorCode::AlreadyExists);
        }

        case EContributionCase::Availability:
        {
            const auto availability = iteration % 2 == 0 ? EContributionAvailability::Available
                                                         : EContributionAvailability::Unavailable;

            return catalog.SetAvailability(descriptor.Id(), descriptor.Version(), availability)
                .has_value();
        }

        case EContributionCase::RemoveAndRegister:
        {
            const auto first = catalog.Entries().front();
            const auto& firstDescriptor = first.Contribution.Descriptor();

            return catalog.Remove(firstDescriptor.Id(), firstDescriptor.Version()) &&
                   catalog.Register(first.Contribution, first.Availability) &&
                   catalog.Entries().size() == count &&
                   &catalog.Entries().back().Contribution.Descriptor() == &firstDescriptor;
        }

        case EContributionCase::ColdRegister:
        {
            contributions::ContributionCatalog fresh;

            return RegisterColdContribution(fresh, candidate) && fresh.Entries().size() == 1 &&
                   &fresh.Entries().front().Contribution.Descriptor() == &descriptor;
        }
        }

        return false;
    }
} // namespace ue::benchmarks
