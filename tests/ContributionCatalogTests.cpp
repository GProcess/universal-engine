#include <ue/Version.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::EErrorCode;
    using ue::SVersion;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::ContractView;
    using ue::contributions::ContributionCatalog;
    using ue::contributions::ContributionDescriptor;
    using ue::contributions::ContributionView;
    using ue::contributions::SContributionRegistration;
    using ue::information::ContractId;
    using ue::information::ContributionId;
    using ue::information::ContributionKindId;

    template <typename CatalogType>
    concept CRvalueEntriesAccessible =
        requires(CatalogType&& catalog) { std::move(catalog).Entries(); };

    static_assert(std::is_default_constructible_v<ContributionCatalog>);
    static_assert(!std::is_copy_constructible_v<ContributionCatalog>);
    static_assert(!std::is_move_constructible_v<ContributionCatalog>);
    static_assert(!std::is_copy_assignable_v<ContributionCatalog>);
    static_assert(!std::is_move_assignable_v<ContributionCatalog>);
    static_assert(!CRvalueEntriesAccessible<ContributionCatalog>);
    static_assert(std::is_trivially_copyable_v<SContributionRegistration>);
    static_assert(std::is_nothrow_move_assignable_v<SContributionRegistration>);
    static_assert(std::is_nothrow_destructible_v<SContributionRegistration>);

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

    ContractSignature MakeSignature()
    {
        return ContractSignature::Create(
                   ContractDescriptor::Create(ContractId::Parse("example.operation").value(),
                                              {3, 0, 0})
                       .value(),
                   {}, {})
            .value();
    }

    bool TestEmptyCatalog()
    {
        const auto id = ContributionId::Parse("example.missing").value();
        const auto missing = ue::make_error_code(EErrorCode::NotFound);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        ContributionCatalog catalog;

        return Check(catalog.Entries().empty(), "New catalog is empty") &&
               Check(HasError(catalog.Find(id, {1, 0, 0}), missing) &&
                         HasError(catalog.Remove(id, {1, 0, 0}), missing),
                     "Missing exact key is reported") &&
               Check(HasError(catalog.Find({}, {}), invalid) &&
                         HasError(catalog.Remove({}, {}), invalid),
                     "Empty lookup and removal identities are rejected") &&
               Check(catalog.Entries().empty(), "Rejected operations preserve empty state");
    }

    bool TestRegistrationAndCollision()
    {
        const auto first = MakeDescriptor("example.operation.native");
        const auto duplicate =
            MakeDescriptor("example.operation.native", {1, 0, 0}, "consumer.other");
        const auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();
        const auto view = ContributionView::Create(first, contract).value();
        const auto independent = ContributionView::Create(duplicate).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(view).has_value(), "First registration succeeds"))
        {
            return false;
        }

        const auto collision = ue::make_error_code(EErrorCode::AlreadyExists);
        const auto found = catalog.Find(first.Id(), first.Version());

        return Check(HasError(catalog.Register(view), collision) &&
                         HasError(catalog.Register(independent), collision),
                     "Exact key collision rejects identical and different descriptions") &&
               Check(catalog.Entries().size() == 1 && found &&
                         &found->Contribution.Descriptor() == &first &&
                         found->Contribution.Contract() &&
                         &found->Contribution.Contract()->Signature() == &signature &&
                         &catalog.Entries().front().Contribution.Descriptor() == &first,
                     "Collision preserves the original registration");
    }

    bool TestExactVersions()
    {
        const auto a = MakeDescriptor("example.operation", {1, 0, 0});
        const auto b = MakeDescriptor("example.operation", {2, 0, 0});
        const auto c = MakeDescriptor("example.operation", {1, 1, 0});
        const auto d = MakeDescriptor("example.operation", {1, 0, 1});
        const auto e = MakeDescriptor("example.operation", {0, 0, 0});

        ContributionCatalog catalog;

        for (const auto* descriptor : {&a, &b, &c, &d, &e})
        {
            if (!Check(catalog.Register(ContributionView::Create(*descriptor).value()).has_value(),
                       "Distinct exact versions are accepted"))
            {
                return false;
            }
        }

        const auto found = catalog.Find(d.Id(), d.Version());

        return Check(catalog.Entries().size() == 5 && found &&
                         &found->Contribution.Descriptor() == &d,
                     "Exact lookup does not select the newest version") &&
               Check(HasError(catalog.Find(a.Id(), {1, 1, 1}),
                              ue::make_error_code(EErrorCode::NotFound)),
                     "Unregistered combination is not found");
    }

    bool TestIndependentScopes()
    {
        const auto descriptor = MakeDescriptor("example.shared");
        const auto view = ContributionView::Create(descriptor).value();

        ContributionCatalog first;
        ContributionCatalog second;

        return Check(first.Register(view).has_value() && second.Register(view).has_value(),
                     "Independent catalogs accept the same key") &&
               Check(first.Remove(descriptor.Id(), descriptor.Version()).has_value() &&
                         first.Entries().empty() && second.Entries().size() == 1 &&
                         second.Find(descriptor.Id(), descriptor.Version()).has_value(),
                     "Removal is scoped to the selected catalog");
    }

    bool TestRemovalAndOrder()
    {
        const auto a = MakeDescriptor("example.a");
        const auto b = MakeDescriptor("example.b");
        const auto c = MakeDescriptor("example.c");

        const auto first = ContributionView::Create(a).value();
        const auto second = ContributionView::Create(b).value();
        const auto third = ContributionView::Create(c).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(first).has_value() && catalog.Register(second).has_value() &&
                       catalog.Register(third).has_value(),
                   "Three contributions registered in order"))
        {
            return false;
        }

        const auto saved = catalog.Find(b.Id(), b.Version()).value();

        if (!Check(catalog.Remove(b.Id(), b.Version()).has_value() &&
                       catalog.Entries().size() == 2 &&
                       &catalog.Entries()[0].Contribution.Descriptor() == &a &&
                       &catalog.Entries()[1].Contribution.Descriptor() == &c &&
                       saved.Contribution.CheckAssociations().has_value() &&
                       &saved.Contribution.Descriptor() == &b,
                   "Removal preserves order and externally owned definitions"))
        {
            return false;
        }

        return Check(HasError(catalog.Remove(b.Id(), b.Version()),
                              ue::make_error_code(EErrorCode::NotFound)) &&
                         catalog.Register(second).has_value() && catalog.Entries().size() == 3 &&
                         &catalog.Entries().back().Contribution.Descriptor() == &b,
                     "Explicit re-registration appends a new entry");
    }

    bool TestInvalidCandidate()
    {
        const auto valid = MakeDescriptor("example.valid");
        auto invalid = MakeDescriptor("example.invalid");
        const auto invalidView = ContributionView::Create(invalid).value();
        const auto transferred = std::move(invalid);

        ContributionCatalog catalog;

        return Check(catalog.Register(ContributionView::Create(valid).value()).has_value() &&
                         transferred.HasValue() &&
                         HasError(catalog.Register(invalidView),
                                  ue::make_error_code(EErrorCode::InvalidState)) &&
                         catalog.Entries().size() == 1 &&
                         &catalog.Entries().front().Contribution.Descriptor() == &valid,
                     "Invalid live candidate cannot alter existing registrations");
    }

    bool TestInvalidContractRemoval()
    {
        const auto descriptor = MakeDescriptor("example.invalid_contract");
        auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();
        const auto view = ContributionView::Create(descriptor, contract).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(view).has_value(), "Initial association is valid"))
        {
            return false;
        }

        const auto transferred = std::move(signature);

        return Check(transferred.HasValue() &&
                         HasError(catalog.Find(descriptor.Id(), descriptor.Version()),
                                  ue::make_error_code(EErrorCode::InvalidState)),
                     "Lookup rejects an invalid live contract association") &&
               Check(catalog.Remove(descriptor.Id(), descriptor.Version()).has_value() &&
                         catalog.Entries().empty(),
                     "Exact removal remains possible while the key is valid");
    }

    bool TestInvalidStoredIdentity()
    {
        auto descriptor = MakeDescriptor("example.moved");
        const auto other = MakeDescriptor("example.other");

        ContributionCatalog catalog;

        if (!Check(catalog.Register(ContributionView::Create(descriptor).value()).has_value(),
                   "Initial registration succeeds"))
        {
            return false;
        }

        const auto transferred = std::move(descriptor);
        const auto invalidState = ue::make_error_code(EErrorCode::InvalidState);

        return Check(
            transferred.HasValue() &&
                HasError(catalog.Find(transferred.Id(), transferred.Version()), invalidState) &&
                HasError(catalog.Remove(transferred.Id(), transferred.Version()), invalidState) &&
                HasError(catalog.Register(ContributionView::Create(other).value()), invalidState) &&
                catalog.Entries().size() == 1,
            "Invalid live stored key prevents key-based operations without mutation");
    }
} // namespace

int main()
{
    const std::array results{TestEmptyCatalog(),           TestRegistrationAndCollision(),
                             TestExactVersions(),          TestIndependentScopes(),
                             TestRemovalAndOrder(),        TestInvalidCandidate(),
                             TestInvalidContractRemoval(), TestInvalidStoredIdentity()};

    std::cout << "SContributionRegistration: size=" << sizeof(SContributionRegistration)
              << ", alignment=" << alignof(SContributionRegistration) << " bytes\n";

    std::cout << "ContributionCatalog: size=" << sizeof(ContributionCatalog)
              << ", alignment=" << alignof(ContributionCatalog) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contribution catalog tests passed.\n";

    return EXIT_SUCCESS;
}
