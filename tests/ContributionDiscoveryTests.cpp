#include <ue/Version.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionQuery.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using ue::EErrorCode;
    using ue::SVersion;
    using ue::contract::ContractCondition;
    using ue::contract::ContractConditions;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::ContractView;
    using ue::contract::EConditionPhase;
    using ue::contract::SConditionContext;
    using ue::contributions::ContributionCatalog;
    using ue::contributions::ContributionDescriptor;
    using ue::contributions::ContributionView;
    using ue::contributions::EContributionAvailability;
    using ue::contributions::SContributionQuery;
    using ue::contributions::SContributionRegistration;
    using ue::information::ContractId;
    using ue::information::ContributionId;
    using ue::information::ContributionKindId;

    static_assert(std::is_aggregate_v<SContributionQuery>);
    static_assert(std::is_trivially_copyable_v<SContributionRegistration>);
    static_assert(std::is_nothrow_copy_assignable_v<SContributionRegistration>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    bool HasError(const ue::TResult<ValueType>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    ContributionDescriptor MakeDescriptor(std::string_view id, SVersion version = {1, 0, 0},
                                          std::string_view kind = "example.behavior")
    {
        return ContributionDescriptor::Create(ContributionId::Parse(id).value(), version,
                                              ContributionKindId::Parse(kind).value())
            .value();
    }

    ContractSignature MakeSignature(SVersion version = {3, 0, 0})
    {
        return ContractSignature::Create(
                   ContractDescriptor::Create(ContractId::Parse("example.operation").value(),
                                              version)
                       .value(),
                   {}, {})
            .value();
    }

    ue::TResult<void> UnexpectedCondition(const SConditionContext&)
    {
        throw std::runtime_error("Discovery executed a condition");
    }

    bool TestAvailabilityLifecycle()
    {
        const auto descriptor = MakeDescriptor("example.shared");
        const auto view = ContributionView::Create(descriptor).value();

        ContributionCatalog first;
        ContributionCatalog second;

        if (!Check(first.Register(view).has_value() &&
                       second.Register(view, EContributionAvailability::Unavailable).has_value(),
                   "Independent scopes may report different availability"))
        {
            return false;
        }

        const auto previous = first.Find(descriptor.Id(), descriptor.Version()).value();

        if (!Check(previous.Availability == EContributionAvailability::Unknown &&
                       first
                           .SetAvailability(descriptor.Id(), descriptor.Version(),
                                            EContributionAvailability::Available)
                           .has_value(),
                   "Default unknown and explicit availability update"))
        {
            return false;
        }

        const auto updated = first.Find(descriptor.Id(), descriptor.Version());
        const auto independent = second.Find(descriptor.Id(), descriptor.Version());

        return Check(updated && updated->Availability == EContributionAvailability::Available &&
                         independent &&
                         independent->Availability == EContributionAvailability::Unavailable &&
                         previous.Availability == EContributionAvailability::Unknown,
                     "Availability belongs to the scope and copied results are snapshots") &&
               Check(first.SetAvailability(descriptor.Id(), descriptor.Version(),
                                           EContributionAvailability::Unknown)
                             .has_value() &&
                         first.Entries().front().Availability == EContributionAvailability::Unknown,
                     "Reported availability can become unknown again") &&
               Check(first.Remove(descriptor.Id(), descriptor.Version()).has_value() &&
                         first.Register(view).has_value() &&
                         first.Entries().front().Availability == EContributionAvailability::Unknown,
                     "Re-registration has a new default availability");
    }

    bool TestInvalidAvailability()
    {
        const auto descriptor = MakeDescriptor("example.operation");
        const auto view = ContributionView::Create(descriptor).value();
        constexpr auto Invalid = static_cast<EContributionAvailability>(99);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        const auto missing = ue::make_error_code(EErrorCode::NotFound);

        ContributionCatalog catalog;

        if (!Check(HasError(catalog.Register(view, Invalid), invalid) &&
                       catalog.Entries().empty() &&
                       HasError(catalog.SetAvailability(descriptor.Id(), descriptor.Version(),
                                                        EContributionAvailability::Available),
                                missing) &&
                       catalog.Register(view).has_value(),
                   "Invalid initial availability and missing exact key are rejected"))
        {
            return false;
        }

        return Check(
            HasError(catalog.SetAvailability(descriptor.Id(), descriptor.Version(), Invalid),
                     invalid) &&
                HasError(catalog.SetAvailability({}, {}, EContributionAvailability::Available),
                         invalid) &&
                HasError(catalog.Register(view, EContributionAvailability::Available),
                         ue::make_error_code(EErrorCode::AlreadyExists)) &&
                catalog.Entries().size() == 1 &&
                catalog.Entries().front().Availability == EContributionAvailability::Unknown,
            "Rejected updates and collisions preserve the previous state");
    }

    bool TestMetadataFilters()
    {
        const auto a = MakeDescriptor("example.operation");
        const auto b = MakeDescriptor("example.operation", {2, 0, 0});
        const auto c = MakeDescriptor("example.custom", {1, 0, 0}, "consumer.custom");

        ContributionCatalog catalog;

        const auto empty = catalog.Discover();

        if (!Check(empty && empty->empty() &&
                       catalog
                           .Register(ContributionView::Create(a).value(),
                                     EContributionAvailability::Available)
                           .has_value() &&
                       catalog.Register(ContributionView::Create(b).value()).has_value() &&
                       catalog
                           .Register(ContributionView::Create(c).value(),
                                     EContributionAvailability::Unavailable)
                           .has_value(),
                   "Empty discovery succeeds and fixtures are registered"))
        {
            return false;
        }

        const auto all = catalog.Discover();
        const auto byId = catalog.Discover({.Id = std::cref(a.Id())});
        const auto byVersion = catalog.Discover({.Version = SVersion{2, 0, 0}});
        const auto byKind = catalog.Discover({.Kind = std::cref(c.Kind())});
        const auto unknown = catalog.Discover({.Availability = EContributionAvailability::Unknown});
        const auto available =
            catalog.Discover({.Availability = EContributionAvailability::Available});
        const auto unavailable =
            catalog.Discover({.Availability = EContributionAvailability::Unavailable});

        return Check(all && all->size() == 3 && &(*all)[0].Contribution.Descriptor() == &a &&
                         &(*all)[1].Contribution.Descriptor() == &b &&
                         &(*all)[2].Contribution.Descriptor() == &c,
                     "Unfiltered enumeration preserves insertion order") &&
               Check(byId && byId->size() == 2 && &(*byId)[0].Contribution.Descriptor() == &a &&
                         &(*byId)[1].Contribution.Descriptor() == &b && byVersion &&
                         byVersion->size() == 1 &&
                         &byVersion->front().Contribution.Descriptor() == &b && byKind &&
                         byKind->size() == 1 && &byKind->front().Contribution.Descriptor() == &c,
                     "Identity, exact version and open kind filters") &&
               Check(unknown && unknown->size() == 1 &&
                         &unknown->front().Contribution.Descriptor() == &b && available &&
                         available->size() == 1 &&
                         &available->front().Contribution.Descriptor() == &a && unavailable &&
                         unavailable->size() == 1 &&
                         &unavailable->front().Contribution.Descriptor() == &c,
                     "All three reported availability states are independently discoverable");
    }

    bool TestContractFilters()
    {
        const auto a = MakeDescriptor("example.a");
        const auto b = MakeDescriptor("example.b");
        const auto c = MakeDescriptor("example.c");
        const auto signature = MakeSignature();
        const auto newer = MakeSignature({3, 1, 0});

        const auto conditions =
            ContractConditions::Create(
                signature, {ContractCondition::Create("never_called", EConditionPhase::Invariant,
                                                      UnexpectedCondition)
                                .value()})
                .value();

        const auto first =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();
        const auto second = ContractView::Create(newer).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(ContributionView::Create(a, first).value()).has_value() &&
                       catalog.Register(ContributionView::Create(b, second).value()).has_value() &&
                       catalog.Register(ContributionView::Create(c).value()).has_value(),
                   "Contract-associated and metadata-only contributions coexist"))
        {
            return false;
        }

        const auto byId =
            catalog.Discover({.ContractIdentity = std::cref(signature.Descriptor().Id())});
        const auto byVersion = catalog.Discover({.ContractVersion = SVersion{3, 1, 0}});
        const auto exact =
            catalog.Discover({.ContractIdentity = std::cref(signature.Descriptor().Id()),
                              .ContractVersion = SVersion{3, 0, 0}});

        return Check(byId && byId->size() == 2 && &(*byId)[0].Contribution.Descriptor() == &a &&
                         &(*byId)[1].Contribution.Descriptor() == &b && byVersion &&
                         byVersion->size() == 1 &&
                         &byVersion->front().Contribution.Descriptor() == &b && exact &&
                         exact->size() == 1 && &exact->front().Contribution.Descriptor() == &a,
                     "Contract filters exclude absent contracts and execute no conditions");
    }

    bool TestCombinedFilters()
    {
        const auto a = MakeDescriptor("example.operation");
        const auto b = MakeDescriptor("example.operation", {2, 0, 0});
        const auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(ContributionView::Create(a, contract).value(),
                                    EContributionAvailability::Available)
                           .has_value() &&
                       catalog
                           .Register(ContributionView::Create(b, contract).value(),
                                     EContributionAvailability::Unavailable)
                           .has_value(),
                   "Combined filter fixtures are registered"))
        {
            return false;
        }

        SContributionQuery query{.Id = std::cref(a.Id()),
                                 .Version = SVersion{1, 0, 0},
                                 .Kind = std::cref(a.Kind()),
                                 .ContractIdentity = std::cref(signature.Descriptor().Id()),
                                 .ContractVersion = SVersion{3, 0, 0},
                                 .Availability = EContributionAvailability::Available};

        const auto matches = catalog.Discover(query);

        query.Version = SVersion{2, 0, 0};
        const auto none = catalog.Discover(query);

        return Check(matches && matches->size() == 1 &&
                         &matches->front().Contribution.Descriptor() == &a && none && none->empty(),
                     "Every supplied criterion must match; no match is not an error") &&
               Check(catalog.Remove(a.Id(), a.Version()).has_value() &&
                         matches->front().Contribution.CheckAssociations().has_value() &&
                         matches->front().Availability == EContributionAvailability::Available,
                     "Copied discovery results survive removal while definitions remain valid");
    }

    bool TestInvalidQuery()
    {
        const ContributionId id;
        const ContributionKindId kind;
        const ContractId contract;
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        ContributionCatalog catalog;

        return Check(
            HasError(catalog.Discover({.Id = std::cref(id)}), invalid) &&
                HasError(catalog.Discover({.Kind = std::cref(kind)}), invalid) &&
                HasError(catalog.Discover({.ContractIdentity = std::cref(contract)}), invalid) &&
                HasError(
                    catalog.Discover({.Availability = static_cast<EContributionAvailability>(99)}),
                    invalid),
            "Invalid supplied filters are rejected even in an empty catalog");
    }

    bool TestInvalidLiveAssociation()
    {
        const auto a = MakeDescriptor("example.valid");
        const auto b = MakeDescriptor("example.invalid");
        auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(ContributionView::Create(a).value(),
                                    EContributionAvailability::Available)
                           .has_value() &&
                       catalog.Register(ContributionView::Create(b, contract).value()).has_value(),
                   "Initial definitions are valid"))
        {
            return false;
        }

        const auto transferred = std::move(signature);
        const auto invalidState = ue::make_error_code(EErrorCode::InvalidState);

        return Check(transferred.HasValue() && HasError(catalog.Discover(), invalidState) &&
                         HasError(catalog.Discover({.Id = std::cref(a.Id())}), invalidState) &&
                         HasError(catalog.SetAvailability(b.Id(), b.Version(),
                                                          EContributionAvailability::Available),
                                  invalidState) &&
                         catalog.Entries().size() == 2 &&
                         catalog.Entries().back().Availability ==
                             EContributionAvailability::Unknown,
                     "Invalid live association is not silently hidden or updated") &&
               Check(catalog.Remove(b.Id(), b.Version()).has_value() &&
                         catalog.Discover().value().size() == 1,
                     "Explicit removal restores discoverable catalog state");
    }

    bool TestCatalogGrowthAndMutation()
    {
        constexpr std::size_t Count = 257;
        const auto kind = ContributionKindId::Parse("consumer.audit").value();
        const auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();

        std::vector<ContributionDescriptor> descriptors;
        descriptors.reserve(Count);

        for (std::size_t i = 0; i < Count; ++i)
        {
            descriptors.push_back(
                ContributionDescriptor::Create(
                    ContributionId::Parse("audit.contribution.item_" + std::to_string(i)).value(),
                    {1, 0, 0}, kind)
                    .value());
        }

        ContributionCatalog catalog;

        const auto availabilityFor = [](std::size_t i)
        {
            return i % 2 == 0 ? EContributionAvailability::Available
                              : EContributionAvailability::Unavailable;
        };

        if (!Check(catalog
                       .Register(ContributionView::Create(descriptors.front(), contract).value(),
                                 availabilityFor(0))
                       .has_value(),
                   "Initial registration succeeds"))
        {
            return false;
        }

        const auto saved =
            catalog.Find(descriptors.front().Id(), descriptors.front().Version()).value();

        for (std::size_t i = 1; i < Count; ++i)
        {
            if (!Check(catalog
                           .Register(ContributionView::Create(descriptors[i], contract).value(),
                                     availabilityFor(i))
                           .has_value(),
                       "Catalog growth preserves externally owned definitions"))
            {
                return false;
            }
        }

        const auto original = catalog.Discover();

        if (!Check(original && original->size() == Count &&
                       &saved.Contribution.Descriptor() == &descriptors.front() &&
                       saved.Contribution.CheckAssociations().has_value(),
                   "Copied registration survives catalog growth"))
        {
            return false;
        }

        for (std::size_t i = 0; i < Count; ++i)
        {
            if (!Check(&(*original)[i].Contribution.Descriptor() == &descriptors[i] &&
                           (*original)[i].Availability == availabilityFor(i),
                       "Initial discovery preserves registration order and reports"))
            {
                return false;
            }
        }

        for (std::size_t i = 0; i < Count; i += 3)
        {
            if (!Check(catalog.Remove(descriptors[i].Id(), descriptors[i].Version()).has_value(),
                       "Every third registration can be removed"))
            {
                return false;
            }
        }

        const auto remaining = catalog.Discover();
        std::size_t position = 0;

        if (!Check(remaining && remaining->size() == Count - (Count + 2) / 3,
                   "Removal count is exact"))
        {
            return false;
        }

        for (std::size_t i = 0; i < Count; ++i)
        {
            if (i % 3 != 0)
            {
                if (!Check(&(*remaining)[position].Contribution.Descriptor() == &descriptors[i] &&
                               (*remaining)[position].Availability == availabilityFor(i),
                           "Compaction preserves relative order and availability"))
                {
                    return false;
                }

                ++position;
            }
        }

        for (std::size_t i = Count; i > 0; --i)
        {
            const auto index = i - 1;

            if (index % 3 == 0)
            {
                if (!Check(catalog
                               .Register(
                                   ContributionView::Create(descriptors[index], contract).value(),
                                   EContributionAvailability::Unknown)
                               .has_value(),
                           "Removed keys can be registered again"))
                {
                    return false;
                }
            }
        }

        const auto final = catalog.Discover();

        if (!Check(final && final->size() == Count, "Re-registration restores the original count"))
        {
            return false;
        }

        for (std::size_t i = 0; i < position; ++i)
        {
            if (!Check(&(*final)[i].Contribution.Descriptor() ==
                               &(*remaining)[i].Contribution.Descriptor() &&
                           (*final)[i].Availability == (*remaining)[i].Availability,
                       "Retained registrations precede re-registered entries"))
            {
                return false;
            }
        }

        for (std::size_t i = Count; i > 0; --i)
        {
            const auto index = i - 1;

            if (index % 3 == 0)
            {
                if (!Check(&(*final)[position].Contribution.Descriptor() == &descriptors[index] &&
                               (*final)[position].Availability ==
                                   EContributionAvailability::Unknown,
                           "Re-registration appends entries in the requested order"))
                {
                    return false;
                }

                ++position;
            }
        }

        for (std::size_t i = 0; i < Count; ++i)
        {
            const auto found = catalog.Find(descriptors[i].Id(), descriptors[i].Version());
            const auto expected =
                i % 3 == 0 ? EContributionAvailability::Unknown : availabilityFor(i);

            if (!Check(found && &found->Contribution.Descriptor() == &descriptors[i] &&
                           found->Availability == expected && found->Contribution.Contract() &&
                           &found->Contribution.Contract()->Signature() == &signature &&
                           &(*original)[i].Contribution.Descriptor() == &descriptors[i] &&
                           (*original)[i].Availability == availabilityFor(i),
                       "Exact lookup and original snapshots remain consistent"))
            {
                return false;
            }
        }

        return Check(position == Count && saved.Availability == availabilityFor(0) &&
                         catalog.Discover({.Availability = EContributionAvailability::Unknown})
                                 .value()
                                 .size() == (Count + 2) / 3,
                     "Only re-registered entries have unknown availability");
    }

    bool TestMovedQueryIdentity()
    {
        const auto descriptor = MakeDescriptor("example.query");
        auto identity = ContributionId::Parse("example.query").value();
        const SContributionQuery query{.Id = std::cref(identity)};

        ContributionCatalog catalog;

        if (!Check(catalog.Register(ContributionView::Create(descriptor).value()).has_value() &&
                       catalog.Discover(query).value().size() == 1,
                   "Borrowed query identity initially matches"))
        {
            return false;
        }

        const auto transferred = std::move(identity);

        return Check(transferred.HasValue() &&
                         HasError(catalog.Discover(query),
                                  std::make_error_code(std::errc::invalid_argument)) &&
                         catalog.Entries().size() == 1 &&
                         catalog.Discover({.Id = std::cref(transferred)}).value().size() == 1,
                     "Invalid live query identity is rejected without changing the catalog");
    }

    bool TestLateInvalidStoredIdentity()
    {
        const auto first = MakeDescriptor("example.first");
        const auto second = MakeDescriptor("example.second");
        auto last = MakeDescriptor("example.last");

        ContributionCatalog catalog;

        for (const auto* descriptor :
             std::array<const ContributionDescriptor*, 3>{&first, &second, &last})
        {
            if (!Check(catalog.Register(ContributionView::Create(*descriptor).value()).has_value(),
                       "Audit fixtures are registered"))
            {
                return false;
            }
        }

        const auto saved = catalog.Discover({.Id = std::cref(first.Id())}).value();
        const auto transferred = std::move(last);
        const auto invalidState = ue::make_error_code(EErrorCode::InvalidState);

        return Check(transferred.HasValue() && HasError(catalog.Discover(), invalidState) &&
                         HasError(catalog.Discover({.Id = std::cref(first.Id())}), invalidState) &&
                         HasError(catalog.Find(first.Id(), first.Version()), invalidState) &&
                         HasError(catalog.SetAvailability(first.Id(), first.Version(),
                                                          EContributionAvailability::Available),
                                  invalidState),
                     "Late invalid stored identity prevents returning partial discovery or "
                     "mutation") &&
               Check(catalog.Entries().size() == 3 &&
                         catalog.Entries().front().Availability ==
                             EContributionAvailability::Unknown &&
                         saved.size() == 1 &&
                         saved.front().Contribution.CheckAssociations().has_value() &&
                         &saved.front().Contribution.Descriptor() == &first,
                     "Rejected operations preserve catalog storage and earlier valid copies");
    }
} // namespace

int main()
{
    const std::array results{TestAvailabilityLifecycle(),  TestInvalidAvailability(),
                             TestMetadataFilters(),        TestContractFilters(),
                             TestCombinedFilters(),        TestInvalidQuery(),
                             TestInvalidLiveAssociation(), TestCatalogGrowthAndMutation(),
                             TestMovedQueryIdentity(),     TestLateInvalidStoredIdentity()};

    std::cout << "EContributionAvailability: size=" << sizeof(EContributionAvailability)
              << ", alignment=" << alignof(EContributionAvailability) << " bytes\n";

    std::cout << "SContributionQuery: size=" << sizeof(SContributionQuery)
              << ", alignment=" << alignof(SContributionQuery) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contribution discovery tests passed.\n";

    return EXIT_SUCCESS;
}
