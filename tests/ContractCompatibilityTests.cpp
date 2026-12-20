#include <ue/Version.hpp>
#include <ue/contract/ContractCompatibility.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <array>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using ue::contract::CompareContracts;
    using ue::contract::ContractCondition;
    using ue::contract::ContractConditions;
    using ue::contract::ContractDeclarations;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractProperty;
    using ue::contract::ContractSignature;
    using ue::contract::ContractView;
    using ue::contract::EConditionPhase;
    using ue::contract::EContractPropertyKind;
    using ue::contract::EInformationPresence;
    using ue::contract::EPropertyRequirement;
    using ue::contract::InformationRequirement;
    using ue::contract::SConditionContext;
    using ue::contract::SContractComparison;
    using ue::information::ECompatibility;
    using ue::information::NativeRepresentation;

    static_assert(std::is_trivially_copyable_v<SContractComparison>);
    static_assert(noexcept(CompareContracts(std::declval<ContractView>(),
                                            std::declval<ContractView>())));

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType> NativeRepresentation MakeRepresentation()
    {
        using ue::information::RepresentationDescriptor;
        using ue::information::RepresentationId;
        using ue::information::SemanticTypeDescriptor;
        using ue::information::SemanticTypeId;

        const auto semantic = SemanticTypeDescriptor::Create(
                                  SemanticTypeId::Parse("example.integer").value(), {1, 0, 0})
                                  .value();

        return NativeRepresentation::Create<ValueType>(
                   RepresentationDescriptor::Create(
                       RepresentationId::Parse("example.integer.native").value(), {1, 0, 0},
                       semantic)
                       .value())
            .value();
    }

    ContractSignature MakeSignature(std::vector<InformationRequirement> inputs = {},
                                    std::vector<InformationRequirement> outputs = {},
                                    std::string_view id = "example.operation",
                                    ue::SVersion version = {1, 0, 0})
    {
        return ContractSignature::Create(
                   ContractDescriptor::Create(ue::information::ContractId::Parse(id).value(),
                                              version)
                       .value(),
                   std::move(inputs), std::move(outputs))
            .value();
    }

    InformationRequirement Req(std::string_view name, const NativeRepresentation& representation,
                               EInformationPresence presence = EInformationPresence::Required)
    {
        return InformationRequirement::Create(name, representation, presence).value();
    }

    SContractComparison Compare(const ContractSignature& requested,
                                const ContractSignature& offered)
    {
        return CompareContracts(ContractView::Create(requested).value(),
                                ContractView::Create(offered).value())
            .value();
    }

    ue::TResult<void> UnexpectedCondition(const SConditionContext&)
    {
        throw std::runtime_error("Comparison executed a condition");
    }

    bool TestDefault()
    {
        const SContractComparison comparison;

        return Check(!comparison.HasMatchingAssociations() && !comparison.HasMatchingMetadata() &&
                         comparison.InputCompatibility == ECompatibility::Undetermined &&
                         comparison.OutputCompatibility == ECompatibility::Undetermined &&
                         comparison.DirectCompatibility == ECompatibility::Undetermined,
                     "Default comparison makes no compatibility claim");
    }

    bool TestSameAssociation()
    {
        const auto representation = MakeRepresentation<int>();
        const auto signature = MakeSignature({Req("value", representation)});
        const auto conditions =
            ContractConditions::Create(
                signature, {ContractCondition::Create("never_called", EConditionPhase::Invariant,
                                                      UnexpectedCondition)
                                .value()})
                .value();
        const auto property =
            ContractProperty::Create(
                ue::information::ContractPropertyId::Parse("example.required").value(),
                EContractPropertyKind::Guarantee, EPropertyRequirement::RequireEnforcement)
                .value();
        const auto declarations =
            ContractDeclarations::Create(signature.Descriptor(), {property}).value();
        const auto view = ContractView::Create(signature, {.Conditions = std::cref(conditions),
                                                           .Declarations = std::cref(declarations)})
                              .value();

        const auto comparison = CompareContracts(view, view).value();

        return Check(comparison.HasMatchingAssociations() && comparison.HasMatchingMetadata() &&
                         comparison.InputCompatibility == ECompatibility::Compatible &&
                         comparison.OutputCompatibility == ECompatibility::Compatible &&
                         comparison.DirectCompatibility == ECompatibility::Compatible,
                     "Exact facets match without executing conditions or assessing properties");
    }

    bool TestIndependentSignatures()
    {
        const auto representation = MakeRepresentation<int>();
        const auto requested = MakeSignature({Req("value", representation)});
        const auto offered = requested;
        const auto comparison = Compare(requested, offered);

        return Check(!comparison.SameSignature && comparison.HasMatchingMetadata() &&
                         comparison.InputCompatibility == ECompatibility::Compatible &&
                         comparison.DirectCompatibility == ECompatibility::Undetermined,
                     "Equal signature metadata is not semantic equivalence");
    }

    bool TestDifferentFacets()
    {
        const auto signature = MakeSignature();
        const auto conditions = ContractConditions::Create(signature, {}).value();
        const auto declarations = ContractDeclarations::Create(signature.Descriptor(), {}).value();
        const auto plain = ContractView::Create(signature).value();
        const auto withConditions =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();
        const auto withDeclarations =
            ContractView::Create(signature, {.Declarations = std::cref(declarations)}).value();
        const auto first = CompareContracts(plain, withConditions).value();
        const auto second = CompareContracts(plain, withDeclarations).value();

        return Check(first.SameSignature && !first.SameConditions && first.SameDeclarations &&
                         second.SameSignature && second.SameConditions &&
                         !second.SameDeclarations &&
                         first.DirectCompatibility == ECompatibility::Undetermined &&
                         second.DirectCompatibility == ECompatibility::Undetermined,
                     "Different facets do not establish incompatibility or equivalence");
    }

    bool TestIndependentIdentities()
    {
        const auto requested = MakeSignature();
        const auto differentId = MakeSignature({}, {}, "example.other");
        const auto differentVersion = MakeSignature({}, {}, "example.operation", {2, 0, 0});
        const auto first = Compare(requested, differentId);
        const auto second = Compare(requested, differentVersion);

        return Check(!first.IdentityMatches && first.VersionMatches && second.IdentityMatches &&
                         !second.VersionMatches &&
                         first.DirectCompatibility == ECompatibility::Undetermined &&
                         second.DirectCompatibility == ECompatibility::Undetermined,
                     "Neither identity nor version implies compatibility");
    }

    bool TestInputDirection()
    {
        const auto representation = MakeRepresentation<int>();
        const auto required = MakeSignature({Req("value", representation)});
        const auto optional =
            MakeSignature({Req("value", representation, EInformationPresence::Optional)});
        const auto empty = MakeSignature();
        const auto extra =
            MakeSignature({Req("value", representation),
                           Req("extra", representation, EInformationPresence::Optional)});

        return Check(
            Compare(required, optional).InputCompatibility == ECompatibility::Compatible &&
                Compare(optional, required).InputCompatibility == ECompatibility::Incompatible &&
                Compare(required, empty).DirectCompatibility == ECompatibility::Incompatible &&
                Compare(empty, required).DirectCompatibility == ECompatibility::Incompatible &&
                Compare(required, extra).InputCompatibility == ECompatibility::Compatible &&
                Compare(extra, required).InputCompatibility == ECompatibility::Incompatible,
            "All allowed request inputs must be accepted by the offer");
    }

    bool TestOutputDirection()
    {
        const auto representation = MakeRepresentation<int>();
        const auto required = MakeSignature({}, {Req("value", representation)});
        const auto optional =
            MakeSignature({}, {Req("value", representation, EInformationPresence::Optional)});
        const auto empty = MakeSignature();

        return Check(
            Compare(optional, required).OutputCompatibility == ECompatibility::Compatible &&
                Compare(required, optional).DirectCompatibility == ECompatibility::Incompatible &&
                Compare(empty, required).OutputCompatibility == ECompatibility::Incompatible &&
                Compare(required, empty).OutputCompatibility == ECompatibility::Incompatible,
            "All offered success outputs must satisfy the request");
    }

    bool TestNativeMismatch()
    {
        const auto integers = MakeRepresentation<int>();
        const auto decimals = MakeRepresentation<double>();
        const auto requested = MakeSignature({Req("value", integers)}, {Req("value", integers)});
        const auto offered = MakeSignature({Req("value", decimals)}, {Req("value", decimals)});
        const auto comparison = Compare(requested, offered);

        return Check(comparison.InputCompatibility == ECompatibility::Incompatible &&
                         comparison.OutputCompatibility == ECompatibility::Incompatible &&
                         comparison.DirectCompatibility == ECompatibility::Incompatible,
                     "Different native types reject direct structural compatibility");
    }

    bool TestIndependentRepresentations()
    {
        const auto first = MakeRepresentation<int>();
        const auto second = first;
        const auto requested = MakeSignature({Req("value", first)});
        const auto offered = MakeSignature({Req("value", second)});
        const auto comparison = Compare(requested, offered);

        return Check(comparison.InputCompatibility == ECompatibility::Undetermined &&
                         comparison.DirectCompatibility == ECompatibility::Undetermined,
                     "Matching representation metadata does not establish direct compatibility");
    }

    bool TestInvalidSignature()
    {
        auto signature = MakeSignature();
        const auto view = ContractView::Create(signature).value();
        const auto moved = std::move(signature);
        const auto valid = ContractView::Create(moved).value();
        const auto first = CompareContracts(view, valid);
        const auto second = CompareContracts(valid, view);

        return Check(!first && !second &&
                         first.error() == ue::make_error_code(ue::EErrorCode::InvalidState) &&
                         second.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Moved-from signatures are rejected on either side");
    }

    bool TestInvalidRepresentation()
    {
        auto representation = MakeRepresentation<int>();
        const auto signature = MakeSignature({Req("value", representation)});
        const auto view = ContractView::Create(signature).value();
        const auto moved = std::move(representation);
        const auto comparison = CompareContracts(view, view);

        return Check(moved.HasValue() && !comparison &&
                         comparison.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Even exact signature identity requires live representations");
    }

    bool TestInvalidFacets()
    {
        const auto signature = MakeSignature();
        auto conditions = ContractConditions::Create(signature, {}).value();
        const auto view =
            ContractView::Create(signature, {.Conditions = std::cref(conditions)}).value();
        const auto moved = std::move(conditions);
        const auto valid = ContractView::Create(signature).value();
        const auto first = CompareContracts(view, valid);
        const auto second = CompareContracts(valid, view);

        return Check(moved.HasValue() && !first && !second &&
                         first.error() == ue::make_error_code(ue::EErrorCode::InvalidState) &&
                         second.error() == ue::make_error_code(ue::EErrorCode::InvalidState),
                     "Moved-from facets are rejected on either side");
    }
} // namespace

int main()
{
    const std::array results{
        TestDefault(),          TestSameAssociation(),       TestIndependentSignatures(),
        TestDifferentFacets(),  TestIndependentIdentities(), TestInputDirection(),
        TestOutputDirection(),  TestNativeMismatch(),        TestIndependentRepresentations(),
        TestInvalidSignature(), TestInvalidRepresentation(), TestInvalidFacets()};

    std::cout << "SContractComparison: size=" << sizeof(SContractComparison)
              << ", alignment=" << alignof(SContractComparison) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contract compatibility tests passed.\n";

    return EXIT_SUCCESS;
}
