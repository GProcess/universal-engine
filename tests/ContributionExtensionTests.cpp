#include <ue/Version.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionQuery.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <optional>
#include <string_view>

namespace
{
    using ue::SVersion;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::ContractView;
    using ue::contributions::ContributionCatalog;
    using ue::contributions::ContributionDescriptor;
    using ue::contributions::ContributionView;
    using ue::contributions::EContributionAvailability;
    using ue::information::ContractId;
    using ue::information::ContributionId;
    using ue::information::ContributionKindId;
    using ue::information::ExtensionId;

    struct SCacheContribution
    {
        ContributionDescriptor Descriptor;
        std::size_t MaximumEntries;
    };

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    SCacheContribution MakeCache(std::size_t maximumEntries)
    {
        return {ContributionDescriptor::Create(
                    ContributionId::Parse("consumer.cache.local").value(), {1, 0, 0},
                    ContributionKindId::Parse("consumer.cache_policy").value(),
                    std::optional{ExtensionId::Parse("consumer.cache_extension").value()})
                    .value(),
                maximumEntries};
    }

    ContributionDescriptor MakeBehavior(std::string_view id, SVersion version)
    {
        return ContributionDescriptor::Create(
                   ContributionId::Parse(id).value(), version,
                   ContributionKindId::Parse("consumer.behavior").value())
            .value();
    }

    ContractSignature MakeSignature()
    {
        return ContractSignature::Create(
                   ContractDescriptor::Create(ContractId::Parse("consumer.operation").value(),
                                              {3, 0, 0})
                       .value(),
                   {}, {})
            .value();
    }

    bool TestConsumerDefinedMetadata()
    {
        const auto first = MakeCache(128);
        const auto second = MakeCache(512);

        ContributionCatalog local;
        ContributionCatalog remote;

        if (!Check(local.Register(ContributionView::Create(first.Descriptor).value()).has_value() &&
                       remote
                           .Register(ContributionView::Create(second.Descriptor).value(),
                                     EContributionAvailability::Available)
                           .has_value(),
                   "Custom metadata can be published in independent scopes"))
        {
            return false;
        }

        const auto a = local.Discover({.Kind = std::cref(first.Descriptor.Kind())});
        const auto b = remote.Discover({.Kind = std::cref(first.Descriptor.Kind())});

        return Check(a && a->size() == 1 && b && b->size() == 1 &&
                         &a->front().Contribution.Descriptor() == &first.Descriptor &&
                         &b->front().Contribution.Descriptor() == &second.Descriptor &&
                         !a->front().Contribution.Contract() && !b->front().Contribution.Contract(),
                     "Exact borrowed definitions preserve consumer-selected scope") &&
               Check(first.Descriptor.Id() == second.Descriptor.Id() &&
                         first.MaximumEntries == 128 && second.MaximumEntries == 512 &&
                         first.Descriptor.Origin() &&
                         first.Descriptor.Origin()->Text() == "consumer.cache_extension",
                     "Custom payload remains external to common discovery metadata");
    }

    bool TestHeterogeneousDiscovery()
    {
        const auto cache = MakeCache(256);
        const auto native = MakeBehavior("consumer.operation.native", {1, 0, 0});
        const auto alternative = MakeBehavior("consumer.operation.alternative", {2, 0, 0});
        const auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(ContributionView::Create(cache.Descriptor).value(),
                                    EContributionAvailability::Available)
                           .has_value() &&
                       catalog
                           .Register(ContributionView::Create(native, contract).value(),
                                     EContributionAvailability::Available)
                           .has_value() &&
                       catalog
                           .Register(ContributionView::Create(alternative, contract).value(),
                                     EContributionAvailability::Available)
                           .has_value(),
                   "Heterogeneous contributions coexist in one catalog"))
        {
            return false;
        }

        const auto all = catalog.Discover();
        const auto behaviors =
            catalog.Discover({.ContractIdentity = std::cref(signature.Descriptor().Id()),
                              .ContractVersion = SVersion{3, 0, 0},
                              .Availability = EContributionAvailability::Available});

        if (!Check(all && all->size() == 3 && behaviors && behaviors->size() == 2 &&
                       &(*all)[0].Contribution.Descriptor() == &cache.Descriptor &&
                       &(*behaviors)[0].Contribution.Descriptor() == &native &&
                       &(*behaviors)[1].Contribution.Descriptor() == &alternative &&
                       &(*behaviors)[0].Contribution.Contract()->Signature() == &signature &&
                       &(*behaviors)[1].Contribution.Contract()->Signature() == &signature,
                   "Discovery preserves multiple candidates and their exact associations"))
        {
            return false;
        }

        return Check(
            catalog.Remove(cache.Descriptor.Id(), cache.Descriptor.Version()).has_value() &&
                catalog.Entries().size() == 2 &&
                &all->front().Contribution.Descriptor() == &cache.Descriptor &&
                cache.MaximumEntries == 256,
            "Removing registration does not destroy custom payload");
    }

    bool TestMatchingMetadataIsNotBinding()
    {
        const auto a = MakeBehavior("consumer.operation.first", {1, 0, 0});
        const auto b = MakeBehavior("consumer.operation.second", {1, 0, 0});
        const auto first = MakeSignature();
        const auto second = MakeSignature();

        ContributionCatalog catalog;

        if (!Check(
                catalog.Register(
                           ContributionView::Create(a, ContractView::Create(first).value()).value())
                        .has_value() &&
                    catalog
                        .Register(ContributionView::Create(b, ContractView::Create(second).value())
                                      .value())
                        .has_value(),
                "Distinct contract definitions may declare matching metadata"))
        {
            return false;
        }

        const auto matches =
            catalog.Discover({.ContractIdentity = std::cref(first.Descriptor().Id()),
                              .ContractVersion = first.Descriptor().Version()});

        return Check(matches && matches->size() == 2 &&
                         &(*matches)[0].Contribution.Contract()->Signature() == &first &&
                         &(*matches)[1].Contribution.Contract()->Signature() == &second &&
                         &first != &second,
                     "Matching contract identity and version do not merge definitions or bind");
    }
} // namespace

int main()
{
    const std::array results{TestConsumerDefinedMetadata(), TestHeterogeneousDiscovery(),
                             TestMatchingMetadataIsNotBinding()};

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contribution extension tests passed.\n";

    return EXIT_SUCCESS;
}
