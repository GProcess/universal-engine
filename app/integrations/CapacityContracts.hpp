#pragma once

#include <ue/contract/ContractView.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <array>
#include <functional>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::host::capacity
{
    template <typename T> T Require(TResult<T> result)
    {
        if (!result)
            throw std::system_error(result.error());
        return std::move(*result);
    }

    inline TResult<void> ValidateScalar(const std::uint64_t&)
    {
        return {};
    }

    inline information::NativeRepresentation Representation()
    {
        using namespace information;
        const auto semantic = Require(SemanticTypeDescriptor::Create(
            Require(SemanticTypeId::Parse("ue.capacity.scalar")), {1, 0, 0}));
        return Require(NativeRepresentation::CreateValidated<std::uint64_t, ValidateScalar>(
            Require(RepresentationDescriptor::Create(
                Require(RepresentationId::Parse("ue.capacity.u64")), {1, 0, 0}, semantic))));
    }

    inline contract::ContractSignature Signature(std::string_view identity,
                                                 const information::NativeRepresentation& rep)
    {
        using namespace contract;
        auto descriptor = Require(ContractDescriptor::Create(
            Require(information::ContractId::Parse(identity)), {1, 0, 0}));
        std::vector<InformationRequirement> inputs;
        std::vector<InformationRequirement> outputs;
        inputs.push_back(Require(InformationRequirement::Create(
            "input", std::cref(rep), EInformationPresence::Required)));
        outputs.push_back(Require(InformationRequirement::Create(
            "output", std::cref(rep), EInformationPresence::Required)));
        return Require(ContractSignature::Create(std::move(descriptor), std::move(inputs),
                                                 std::move(outputs)));
    }

    inline contract::ContractDeclarations Declarations(const contract::ContractSignature& signature)
    {
        using namespace contract;
        return Require(ContractDeclarations::Create(
            std::cref(signature.Descriptor()), {},
            {EDeclarationCoverage::Complete, EDeclarationCoverage::Complete}));
    }

    // One stable representation for M07 association checks. The versioned
    // contracts define the units and direction; this is not dimensional typing.
    struct Definitions
    {
        information::NativeRepresentation Rep = Representation();
        contract::ContractSignature BlocksSignature = Signature("ue.capacity.bytes_to_blocks", Rep);
        contract::ContractSignature CapacitySignature = Signature("ue.capacity.blocks_to_bytes", Rep);
        contract::ContractDeclarations BlocksDeclarations = Declarations(BlocksSignature);
        contract::ContractDeclarations CapacityDeclarations = Declarations(CapacitySignature);
        contract::ContractView Blocks = Require(contract::ContractView::Create(
            std::cref(BlocksSignature), {std::nullopt, std::cref(BlocksDeclarations)}));
        contract::ContractView Capacity = Require(contract::ContractView::Create(
            std::cref(CapacitySignature), {std::nullopt, std::cref(CapacityDeclarations)}));
        std::array<contract::ContractView, 2> Views{Blocks, Capacity};

        Definitions() = default;
        Definitions(const Definitions&) = delete;
        Definitions& operator=(const Definitions&) = delete;
    };
} // namespace ue::host::capacity
