#include <ue/Version.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::contract::ContractCondition;
    using ue::contract::ContractConditions;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::ContractView;
    using ue::contract::EConditionPhase;
    using ue::contract::SConditionContext;
    using ue::contributions::ContributionDescriptor;
    using ue::contributions::ContributionView;
    using ue::information::ContractId;
    using ue::information::ContributionId;
    using ue::information::ContributionKindId;

    static_assert(!std::is_default_constructible_v<ContributionView>);
    static_assert(std::is_trivially_copyable_v<ContributionView>);
    static_assert(std::is_nothrow_copy_constructible_v<ContributionView>);
    static_assert(std::is_nothrow_move_constructible_v<ContributionView>);
    static_assert(!std::is_constructible_v<std::reference_wrapper<const ContributionDescriptor>,
                                           ContributionDescriptor&&>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    ContributionDescriptor MakeDescriptor(std::string_view id, ue::SVersion version = {1, 0, 0},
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

    ue::TResult<void> UnexpectedCondition(const SConditionContext&)
    {
        throw std::runtime_error("Inspection executed a condition");
    }

    bool TestMetadataOnly()
    {
        const auto descriptor = MakeDescriptor("example.custom", {1, 0, 0}, "consumer.custom");

        const auto view = ContributionView::Create(descriptor);

        return Check(view.has_value() && view->CheckAssociations().has_value() &&
                         &view->Descriptor() == &descriptor && !view->Contract(),
                     "Open contribution kind requires no contract");
    }

    bool TestContractAssociation()
    {
        const auto descriptor = MakeDescriptor("example.operation.native");
        const auto signature = MakeSignature();
        const auto conditions =
            ContractConditions::Create(
                signature, {ContractCondition::Create("never_called", EConditionPhase::Invariant,
                                                      UnexpectedCondition)
                                .value()})
                .value();
        const auto contract =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();

        const auto view = ContributionView::Create(descriptor, contract).value();
        auto copied = view;
        const auto transferred = std::move(copied);
        const auto associated = transferred.Contract();

        return Check(view.CheckAssociations().has_value() &&
                         copied.CheckAssociations().has_value() &&
                         transferred.CheckAssociations().has_value(),
                     "Copy and move preserve borrowed handles without executing conditions") &&
               Check(&transferred.Descriptor() == &descriptor && associated &&
                         &associated->Signature() == &signature &&
                         associated->Conditions() == &conditions,
                     "Exact contract associations are preserved");
    }

    bool TestPlurality()
    {
        const auto first = MakeDescriptor("example.operation.native");
        const auto second = MakeDescriptor("example.operation.native", {2, 0, 0});
        const auto third = MakeDescriptor("example.operation.alternative");
        const auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();

        const auto a = ContributionView::Create(first, contract).value();
        const auto b = ContributionView::Create(second, contract).value();
        const auto c = ContributionView::Create(third, contract).value();

        return Check(a.Descriptor().Id() == b.Descriptor().Id() &&
                         a.Descriptor().Version().Major != b.Descriptor().Version().Major &&
                         c.Descriptor().Id() != a.Descriptor().Id() &&
                         &a.Contract()->Signature() == &signature &&
                         &b.Contract()->Signature() == &signature &&
                         &c.Contract()->Signature() == &signature &&
                         signature.Descriptor().Version().Major == 3,
                     "Independent contribution versions and identities share one contract");
    }

    bool TestInvalidDescriptor()
    {
        auto descriptor = MakeDescriptor("example.invalid");
        const auto view = ContributionView::Create(descriptor).value();
        const auto transferred = std::move(descriptor);
        const auto rejected = ContributionView::Create(descriptor);
        const auto checked = view.CheckAssociations();

        return Check(transferred.HasValue() && !rejected &&
                         rejected.error() == std::make_error_code(std::errc::invalid_argument) &&
                         !checked &&
                         checked.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Invalid live descriptor is rejected at creation and inspection");
    }

    bool TestInvalidContract()
    {
        const auto descriptor = MakeDescriptor("example.invalid");
        auto signature = MakeSignature();
        const auto contract = ContractView::Create(signature).value();
        const auto view = ContributionView::Create(descriptor, contract).value();
        const auto transferred = std::move(signature);
        const auto rejected = ContributionView::Create(descriptor, contract);
        const auto checked = view.CheckAssociations();

        return Check(transferred.HasValue() && !rejected &&
                         rejected.error() == std::make_error_code(std::errc::invalid_argument) &&
                         !checked &&
                         checked.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Invalid live contract association is rejected");
    }
} // namespace

int main()
{
    const std::array results{TestMetadataOnly(), TestContractAssociation(), TestPlurality(),
                             TestInvalidDescriptor(), TestInvalidContract()};

    std::cout << "ContributionView: size=" << sizeof(ContributionView)
              << ", alignment=" << alignof(ContributionView) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contribution view tests passed.\n";

    return EXIT_SUCCESS;
}
