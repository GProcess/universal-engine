#pragma once

#include <ue/composition/CompositionDefinition.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <functional>
#include <string_view>
#include <utility>
#include <vector>

namespace ue::examples::composition
{
    namespace contracts = ue::contract;

    inline constexpr contracts::SContractDeclarationCoverage Complete{
        contracts::EDeclarationCoverage::Complete, contracts::EDeclarationCoverage::Complete};

    inline constexpr ue::composition::SCompositionLimits Limits{256, 512, 2048, 65536, 1024};

    inline int ValidationCalls = 0;

    inline TResult<void> ValidateNumber(const int&)
    {
        ++ValidationCalls;
        return {};
    }

    inline information::NativeRepresentation MakeRepresentation()
    {
        const auto semantic = information::SemanticTypeDescriptor::Create(
                                  information::SemanticTypeId::Parse("example.number").value(),
                                  {1, 0, 0})
                                  .value();

        return information::NativeRepresentation::CreateValidated<int, ValidateNumber>(
                   information::RepresentationDescriptor::Create(
                       information::RepresentationId::Parse("example.number.native").value(),
                       {1, 0, 0}, semantic)
                       .value())
            .value();
    }

    inline contracts::ContractProperty MakeProperty(contracts::EContractPropertyKind kind,
                                                     contracts::EPropertyRequirement requirement)
    {
        return contracts::ContractProperty::Create(
                   information::ContractPropertyId::Parse("example.effect").value(), kind,
                   requirement)
            .value();
    }

    struct SContract
    {
        using EPresence = contracts::EInformationPresence;

        SContract(std::string_view id, const information::NativeRepresentation& representation,
                  EPresence input = EPresence::Required, EPresence output = EPresence::Required,
                  std::vector<contracts::ContractProperty> properties = {},
                  contracts::SContractDeclarationCoverage coverage = Complete)
            : Signature(contracts::ContractSignature::Create(
                            contracts::ContractDescriptor::Create(
                                information::ContractId::Parse(id).value(), {1, 0, 0})
                                .value(),
                            {contracts::InformationRequirement::Create("input", std::cref(representation),
                                                                       input)
                                 .value()},
                            {contracts::InformationRequirement::Create("output", std::cref(representation),
                                                                       output)
                                 .value()})
                            .value()),
              Declarations(contracts::ContractDeclarations::Create(
                               Signature.Descriptor(), std::move(properties), coverage)
                               .value()),
              View(contracts::ContractView::Create(Signature, {.Declarations = std::cref(Declarations)})
                       .value())
        {
        }

        SContract(const SContract&) = delete;
        SContract& operator=(const SContract&) = delete;

        contracts::ContractSignature Signature;
        contracts::ContractDeclarations Declarations;
        contracts::ContractView View;
    };
} // namespace ue::examples::composition
