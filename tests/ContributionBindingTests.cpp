#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <array>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;

    using contributions::ContributionBinding;
    using contributions::EContributionAvailability;

    static_assert(!std::is_default_constructible_v<ContributionBinding>);
    static_assert(!std::is_constructible_v<ContributionBinding, contracts::ContractView,
                                           contributions::ContributionView>);
    static_assert(std::is_trivially_copyable_v<ContributionBinding>);
    static_assert(std::is_nothrow_copy_constructible_v<ContributionBinding>);
    static_assert(std::is_nothrow_move_constructible_v<ContributionBinding>);
    static_assert(!std::is_copy_assignable_v<ContributionBinding>);
    static_assert(!std::is_move_assignable_v<ContributionBinding>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ResultType>
    bool HasError(const ue::TResult<ResultType>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    contracts::ContractSignature
    MakeSignature(std::vector<contracts::InformationRequirement> inputs = {})
    {
        return contracts::ContractSignature::Create(
                   contracts::ContractDescriptor::Create(
                       information::ContractId::Parse("example.binding").value(), {1, 0, 0})
                       .value(),
                   std::move(inputs), {})
            .value();
    }

    struct SFixture
    {
        contracts::ContractSignature Signature = MakeSignature();
        contracts::ContractView Contract = contracts::ContractView::Create(Signature).value();
        contributions::ContributionDescriptor Descriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("example.binding.native").value(), {1, 0, 0},
                information::ContributionKindId::Parse("example.native").value())
                .value();
        contributions::ContributionView Contribution =
            contributions::ContributionView::Create(Descriptor, Contract).value();
    };

    bool TestDirectBinding()
    {
        const SFixture fixture;
        const auto binding = ContributionBinding::Create(fixture.Contract, fixture.Contribution);

        return Check(binding && binding->CheckAssociations() &&
                         &binding->RequestedContract().Signature() == &fixture.Signature &&
                         &binding->Contribution().Descriptor() == &fixture.Descriptor,
                     "Direct binding preserves both borrowed associations");
    }

    bool TestCopyAndMove()
    {
        const SFixture fixture;
        const auto original =
            ContributionBinding::Create(fixture.Contract, fixture.Contribution).value();
        auto copy = original;
        const auto moved = std::move(copy);

        return Check(original.CheckAssociations() && copy.CheckAssociations() &&
                         moved.CheckAssociations() &&
                         &moved.Contribution().Descriptor() == &fixture.Descriptor,
                     "Copy and move preserve lightweight borrowed views");
    }

    bool TestMissingAndIndependentContracts()
    {
        const SFixture fixture;
        const auto metadata = contributions::ContributionView::Create(fixture.Descriptor).value();
        const auto independent = fixture.Signature;
        const auto independentContract = contracts::ContractView::Create(independent).value();
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(
            HasError(ContributionBinding::Create(fixture.Contract, metadata), unsupported) &&
                HasError(ContributionBinding::Create(independentContract, fixture.Contribution),
                         unsupported),
            "Missing contract and unproven equivalence prevent direct binding");
    }

    bool TestIncompatibleContract()
    {
        const SFixture fixture;
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.integer").value(), {1, 0, 0})
                .value();
        const auto representation =
            information::NativeRepresentation::Create<int>(
                information::RepresentationDescriptor::Create(
                    information::RepresentationId::Parse("example.native").value(), {1, 0, 0},
                    semantic)
                    .value())
                .value();
        const auto required =
            MakeSignature({contracts::InformationRequirement::Create(
                               "value", representation, contracts::EInformationPresence::Required)
                               .value()});
        const auto offered =
            contributions::ContributionView::Create(
                fixture.Descriptor, contracts::ContractView::Create(required).value())
                .value();

        return Check(HasError(ContributionBinding::Create(fixture.Contract, offered),
                              std::make_error_code(std::errc::operation_not_supported)),
                     "Incompatible named information prevents direct binding");
    }

    bool TestFacetsAndMandatoryProperties()
    {
        const SFixture fixture;
        const auto property =
            contracts::ContractProperty::Create(
                information::ContractPropertyId::Parse("example.required").value(),
                contracts::EContractPropertyKind::Guarantee,
                contracts::EPropertyRequirement::RequireEnforcement)
                .value();
        const auto declarations =
            contracts::ContractDeclarations::Create(fixture.Signature.Descriptor(), {property})
                .value();
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();
        const auto contribution =
            contributions::ContributionView::Create(fixture.Descriptor, contract).value();
        const auto binding = ContributionBinding::Create(contract, contribution);
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(binding && binding->CheckAssociations() &&
                         HasError(contract.CheckMandatoryProperties(), unsupported) &&
                         HasError(ContributionBinding::Create(fixture.Contract, contribution),
                                  unsupported) &&
                         contributions::AssessContribution(
                             {contribution, EContributionAvailability::Available}, {contract}) ==
                             contributions::EResolutionEligibility::UnsatisfiedProperties,
                     "Structural binding does not establish mandatory property satisfaction");
    }

    bool TestResolutionAndCatalogLifetime()
    {
        const SFixture fixture;
        contributions::ContributionCatalog catalog;

        if (!catalog.Register(fixture.Contribution, EContributionAvailability::Available))
        {
            return false;
        }

        const auto explicitResult = contributions::ResolveExplicit(
            catalog.Entries(), fixture.Descriptor.Id(), {1, 0, 0}, {fixture.Contract});
        const auto automaticResult =
            contributions::ResolveAutomatic(catalog.Entries(), {fixture.Contract});

        if (!explicitResult || !automaticResult)
        {
            return false;
        }

        const auto first =
            ContributionBinding::Create(fixture.Contract, explicitResult->Contribution);
        const auto second =
            ContributionBinding::Create(fixture.Contract, automaticResult->Contribution);

        if (!first || !second ||
            !catalog.SetAvailability(fixture.Descriptor.Id(), {1, 0, 0},
                                     EContributionAvailability::Unavailable))
        {
            return false;
        }

        const auto rejected =
            contributions::ResolveAutomatic(catalog.Entries(), {fixture.Contract});

        return Check(HasError(rejected, std::make_error_code(std::errc::operation_not_supported)) &&
                         first->CheckAssociations() && second->CheckAssociations() &&
                         catalog.Remove(fixture.Descriptor.Id(), {1, 0, 0}) &&
                         catalog.Entries().empty() && first->CheckAssociations() &&
                         second->CheckAssociations(),
                     "Catalog changes do not revoke a structural binding");
    }

    bool TestInvalidDescriptor()
    {
        SFixture fixture;
        const auto binding =
            ContributionBinding::Create(fixture.Contract, fixture.Contribution).value();
        const auto moved = std::move(fixture.Descriptor);

        return Check(
            moved.HasValue() &&
                HasError(binding.CheckAssociations(), ue::EErrorCode::InvalidState) &&
                HasError(ContributionBinding::Create(fixture.Contract, fixture.Contribution),
                         ue::EErrorCode::InvalidState),
            "A moved-from live contribution descriptor is rejected");
    }

    bool TestInvalidSignature()
    {
        SFixture fixture;
        const auto binding =
            ContributionBinding::Create(fixture.Contract, fixture.Contribution).value();
        const auto moved = std::move(fixture.Signature);

        return Check(
            moved.HasValue() &&
                HasError(binding.CheckAssociations(), ue::EErrorCode::InvalidState) &&
                HasError(ContributionBinding::Create(fixture.Contract, fixture.Contribution),
                         ue::EErrorCode::InvalidState),
            "A moved-from live contract signature is rejected");
    }

    bool TestInvalidRepresentation()
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.integer").value(), {1, 0, 0})
                .value();
        auto representation =
            information::NativeRepresentation::Create<int>(
                information::RepresentationDescriptor::Create(
                    information::RepresentationId::Parse("example.native").value(), {1, 0, 0},
                    semantic)
                    .value())
                .value();
        const auto signature =
            MakeSignature({contracts::InformationRequirement::Create(
                               "value", representation, contracts::EInformationPresence::Required)
                               .value()});
        const SFixture fixture;
        const auto contract = contracts::ContractView::Create(signature).value();
        const auto contribution =
            contributions::ContributionView::Create(fixture.Descriptor, contract).value();
        const auto binding = ContributionBinding::Create(contract, contribution).value();
        const auto moved = std::move(representation);

        return Check(moved.HasValue() &&
                         HasError(binding.CheckAssociations(), ue::EErrorCode::InvalidState) &&
                         HasError(ContributionBinding::Create(contract, contribution),
                                  ue::EErrorCode::InvalidState),
                     "A moved-from live representation invalidates direct association");
    }

    bool TestInvalidBorrowedDeclarations()
    {
        const SFixture fixture;
        const auto property =
            contracts::ContractProperty::Create(
                information::ContractPropertyId::Parse("example.audit.support").value(),
                contracts::EContractPropertyKind::Guarantee,
                contracts::EPropertyRequirement::RequireSupport)
                .value();
        auto declarations =
            contracts::ContractDeclarations::Create(fixture.Signature.Descriptor(), {property})
                .value();
        const auto requested = contracts::ContractView::Create(
                                   fixture.Signature, {.Declarations = std::cref(declarations)})
                                   .value();
        const auto offered =
            contributions::ContributionView::Create(fixture.Descriptor, requested).value();
        const auto binding = ContributionBinding::Create(requested, offered).value();
        const auto metadata = contributions::ContributionView::Create(fixture.Descriptor).value();

        const auto moved = std::move(declarations);
        const auto invalidState = ue::make_error_code(ue::EErrorCode::InvalidState);

        return Check(moved.HasValue() && HasError(binding.CheckAssociations(), invalidState) &&
                         HasError(ContributionBinding::Create(requested, offered), invalidState) &&
                         HasError(ContributionBinding::Create(requested, metadata), invalidState),
                     "Invalid borrowed declarations precede missing contract rejection");
    }
} // namespace

int main()
{
    const std::array results{TestDirectBinding(),
                             TestCopyAndMove(),
                             TestMissingAndIndependentContracts(),
                             TestIncompatibleContract(),
                             TestFacetsAndMandatoryProperties(),
                             TestResolutionAndCatalogLifetime(),
                             TestInvalidDescriptor(),
                             TestInvalidSignature(),
                             TestInvalidRepresentation(),
                             TestInvalidBorrowedDeclarations()};

    std::cout << "ContributionBinding: size=" << sizeof(ContributionBinding)
              << ", alignment=" << alignof(ContributionBinding) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contribution binding tests passed.\n";

    return EXIT_SUCCESS;
}
