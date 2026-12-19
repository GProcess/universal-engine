#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using ue::TResult;

    using ue::contract::ContractDescriptor;
    using ue::contract::ContractSignature;
    using ue::contract::EInformationPresence;
    using ue::contract::InformationRequirement;

    using ue::information::ContractId;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;

    static_assert(!std::is_default_constructible_v<InformationRequirement>);

    static_assert(std::is_copy_constructible_v<InformationRequirement>);

    static_assert(std::is_nothrow_move_constructible_v<InformationRequirement>);

    static_assert(!std::is_copy_assignable_v<InformationRequirement>);

    static_assert(!std::is_move_assignable_v<InformationRequirement>);

    static_assert(!std::is_default_constructible_v<ContractSignature>);

    static_assert(std::is_copy_constructible_v<ContractSignature>);

    static_assert(std::is_nothrow_move_constructible_v<ContractSignature>);

    static_assert(!std::is_copy_assignable_v<ContractSignature>);

    static_assert(!std::is_move_assignable_v<ContractSignature>);

    template <typename RequirementType>
    concept CRvalueNameAccessible =
        requires(RequirementType&& requirement) { std::move(requirement).Name(); };

    template <typename SignatureType>
    concept CRvalueDescriptorAccessible =
        requires(SignatureType&& signature) { std::move(signature).Descriptor(); };

    template <typename SignatureType>
    concept CRvalueInputsAccessible =
        requires(SignatureType&& signature) { std::move(signature).Inputs(); };

    template <typename SignatureType>
    concept CRvalueOutputsAccessible =
        requires(SignatureType&& signature) { std::move(signature).Outputs(); };

    template <typename SignatureType>
    concept CRvalueInputLookupAccessible =
        requires(SignatureType&& signature) { std::move(signature).FindInput("value"); };

    template <typename SignatureType>
    concept CRvalueOutputLookupAccessible =
        requires(SignatureType&& signature) { std::move(signature).FindOutput("value"); };

    template <typename RepresentationType>
    concept CTemporaryRepresentationAccepted = requires(RepresentationType&& representation) {
        InformationRequirement::Create("value", std::move(representation),
                                       EInformationPresence::Required);
    };

    static_assert(!CRvalueNameAccessible<InformationRequirement>);

    static_assert(!CRvalueDescriptorAccessible<ContractSignature>);

    static_assert(!CRvalueInputsAccessible<ContractSignature>);

    static_assert(!CRvalueOutputsAccessible<ContractSignature>);

    static_assert(!CRvalueInputLookupAccessible<ContractSignature>);

    static_assert(!CRvalueOutputLookupAccessible<ContractSignature>);

    static_assert(!CTemporaryRepresentationAccepted<NativeRepresentation>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ResultType> bool HasInvalidArgument(const TResult<ResultType>& result)
    {
        return !result && result.error() == std::make_error_code(std::errc::invalid_argument);
    }

    ContractDescriptor MakeContract()
    {
        return ContractDescriptor::Create(ContractId::Parse("example.range.length").value(),
                                          {1, 0, 0})
            .value();
    }

    NativeRepresentation MakeRepresentation()
    {
        const auto semantic = SemanticTypeDescriptor::Create(
                                  SemanticTypeId::Parse("example.integer").value(), {1, 0, 0})
                                  .value();

        const auto representation =
            RepresentationDescriptor::Create(
                RepresentationId::Parse("example.native_integer").value(), {1, 0, 0}, semantic)
                .value();

        return NativeRepresentation::Create<int>(representation).value();
    }

    InformationRequirement
    MakeRequirement(std::string_view name, const NativeRepresentation& representation,
                    EInformationPresence presence = EInformationPresence::Required)
    {
        return InformationRequirement::Create(name, representation, presence).value();
    }

    bool TestRequirements()
    {
        const auto representation = MakeRepresentation();

        const auto required =
            InformationRequirement::Create("start", representation, EInformationPresence::Required);

        const auto optional = InformationRequirement::Create("unit_2", representation,
                                                             EInformationPresence::Optional);

        if (!Check(required && optional, "Valid requirements are created"))
        {
            return false;
        }

        return Check(required->Name() == "start" && required->IsRequired(),
                     "Required information is preserved") &&
               Check(optional->Name() == "unit_2" && !optional->IsRequired() &&
                         optional->Presence() == EInformationPresence::Optional,
                     "Optional information is preserved") &&
               Check(required->Representation() == &representation &&
                         optional->Representation() == &representation,
                     "Requirements preserve exact associations");
    }

    bool TestInvalidNames()
    {
        const auto representation = MakeRepresentation();

        constexpr std::string_view InvalidNames[]{
            "",       "_value",  "1value",  "Value",    "a.b",
            "a-b",    "a/b",     "a:b",     "a b",      " value",
            "value ", "value\n", "value\t", "\xC3\xA9", std::string_view{"a\0b", 3}};

        for (const auto name : InvalidNames)
        {
            const auto result = InformationRequirement::Create(name, representation,
                                                               EInformationPresence::Required);

            if (!Check(HasInvalidArgument(result), "Non-canonical information name is rejected"))
            {
                return false;
            }
        }

        return true;
    }

    bool TestInvalidRequirement()
    {
        auto representation = MakeRepresentation();

        const auto invalidPresence = InformationRequirement::Create(
            "value", representation, static_cast<EInformationPresence>(-1));

        const auto transferred = std::move(representation);

        const auto invalidAssociation =
            InformationRequirement::Create("value", representation, EInformationPresence::Required);

        return Check(HasInvalidArgument(invalidPresence),
                     "Unknown presence enumerator is rejected") &&
               Check(transferred.HasValue() && !representation.HasValue(),
                     "Representation transfer invalidates source") &&
               Check(HasInvalidArgument(invalidAssociation), "Invalid representation is rejected");
    }

    bool TestRequirementOwnership()
    {
        const auto representation = MakeRepresentation();

        std::string source{"original"};

        auto requirement = MakeRequirement(source, representation);

        source[0] = 'x';

        if (!Check(requirement.Name() == "original", "Requirement owns its name"))
        {
            return false;
        }

        auto copied = requirement;

        const auto transferred = std::move(copied);

        return Check(requirement.HasValue(), "Copy preserves the original requirement") &&
               Check(!copied.HasValue() && copied.Name().empty() &&
                         copied.Representation() == nullptr && !copied.IsRequired(),
                     "Moved requirement becomes empty") &&
               Check(transferred.Name() == "original" && transferred.IsRequired() &&
                         transferred.Representation() == &representation,
                     "Transfer preserves requirement metadata");
    }

    bool TestEmptySignature()
    {
        const auto signature = ContractSignature::Create(MakeContract(), {}, {});

        return Check(signature.has_value(), "Empty signature is valid") &&
               Check(signature->HasValue() && signature->Inputs().empty() &&
                         signature->Outputs().empty(),
                     "Zero inputs and outputs are supported") &&
               Check(signature->FindInput("value") == nullptr &&
                         signature->FindOutput("value") == nullptr,
                     "Empty signature has no named requirements");
    }

    bool TestOrderedSignature()
    {
        const auto representation = MakeRepresentation();

        const auto independent = representation;

        const auto signature = ContractSignature::Create(
            MakeContract(),
            {MakeRequirement("start", representation), MakeRequirement("end", representation),
             MakeRequirement("unit", independent, EInformationPresence::Optional)},
            {MakeRequirement("length", independent),
             MakeRequirement("unit", representation, EInformationPresence::Optional)});

        if (!Check(signature.has_value(), "Multiple inputs and outputs are accepted"))
        {
            return false;
        }

        const auto inputs = signature->Inputs();
        const auto outputs = signature->Outputs();

        if (!Check(inputs.size() == 3 && outputs.size() == 2, "Signature retains both sequences"))
        {
            return false;
        }

        return Check(inputs[0].Name() == "start" && inputs[1].Name() == "end" &&
                         inputs[2].Name() == "unit",
                     "Declaration order is preserved") &&
               Check(signature->FindInput("unit") == &inputs[2] &&
                         signature->FindOutput("unit") == &outputs[1],
                     "Input and output names are independent") &&
               Check(signature->FindOutput("length") == &outputs[0],
                     "Output can be found by name") &&
               Check(signature->FindInput("unknown") == nullptr &&
                         signature->FindOutput("start") == nullptr,
                     "Unknown names are not resolved") &&
               Check(inputs[2].Representation() == &independent &&
                         outputs[1].Representation() == &representation,
                     "Independent associations remain distinct") &&
               Check(!inputs[2].IsRequired() && !outputs[1].IsRequired(),
                     "Optional inputs and outputs are supported");
    }

    bool TestDuplicateNames()
    {
        const auto representation = MakeRepresentation();
        const auto independent = representation;

        const auto duplicateInputs = ContractSignature::Create(
            MakeContract(),
            {MakeRequirement("value", representation),
             MakeRequirement("value", independent, EInformationPresence::Optional)},
            {});

        const auto duplicateOutputs = ContractSignature::Create(
            MakeContract(), {},
            {MakeRequirement("result", representation), MakeRequirement("result", representation)});

        return Check(HasInvalidArgument(duplicateInputs), "Duplicate input names are rejected") &&
               Check(HasInvalidArgument(duplicateOutputs), "Duplicate output names are rejected");
    }

    bool TestInvalidSignature()
    {
        const auto representation = MakeRepresentation();

        auto descriptor = MakeContract();

        const auto transferredDescriptor = std::move(descriptor);

        const auto invalidDescriptor = ContractSignature::Create(descriptor, {}, {});

        auto requirement = MakeRequirement("value", representation);

        const auto transferredRequirement = std::move(requirement);

        const auto invalidInput = ContractSignature::Create(MakeContract(), {requirement}, {});

        const auto invalidOutput = ContractSignature::Create(MakeContract(), {}, {requirement});

        auto association = MakeRepresentation();

        const auto borrowed = MakeRequirement("borrowed", association);

        const auto transferredAssociation = std::move(association);

        const auto invalidBorrow = ContractSignature::Create(MakeContract(), {borrowed}, {});

        return Check(transferredDescriptor.HasValue() && HasInvalidArgument(invalidDescriptor),
                     "Invalid contract descriptor is rejected") &&
               Check(transferredRequirement.HasValue() && HasInvalidArgument(invalidInput),
                     "Invalid input requirement is rejected") &&
               Check(HasInvalidArgument(invalidOutput), "Invalid output requirement is rejected") &&
               Check(transferredAssociation.HasValue() && HasInvalidArgument(invalidBorrow),
                     "Moved-from association is rejected");
    }

    bool TestSignatureOwnership()
    {
        const auto representation = MakeRepresentation();

        std::vector<InformationRequirement> inputs;

        inputs.emplace_back(MakeRequirement("value", representation));

        auto signature = ContractSignature::Create(MakeContract(), inputs, {}).value();

        inputs.clear();

        auto copied = signature;

        const auto transferred = std::move(copied);

        if (!Check(signature.Inputs().size() == 1 && transferred.Inputs().size() == 1,
                   "Signatures retain owned requirements"))
        {
            return false;
        }

        return Check(signature.Inputs().data() != transferred.Inputs().data(),
                     "Signature copy owns independent storage") &&
               Check(!copied.HasValue() && copied.Inputs().empty() && copied.Outputs().empty() &&
                         copied.FindInput("value") == nullptr,
                     "Moved signature exposes no requirements") &&
               Check(transferred.Descriptor().Id() == signature.Descriptor().Id(),
                     "Transfer preserves contract identity") &&
               Check(transferred.Inputs()[0].Representation() == &representation,
                     "Copy and move preserve borrowed association");
    }

    bool TestExtendedSignature()
    {
        const auto representation = MakeRepresentation();

        constexpr std::size_t RequirementCount = 128;

        std::vector<InformationRequirement> inputs;

        inputs.reserve(RequirementCount + 1);

        for (std::size_t i = 0; i < RequirementCount; ++i)
        {
            const auto name = std::string{"field_"} + std::to_string(i);

            inputs.emplace_back(MakeRequirement(name, representation));
        }

        std::string longName{"extended_"};

        longName.append(4096, 'a');

        inputs.emplace_back(MakeRequirement(longName, representation));

        const auto signature = ContractSignature::Create(MakeContract(), std::move(inputs), {});

        if (!Check(signature.has_value(), "Extended signature is accepted"))
        {
            return false;
        }

        const auto requirements = signature->Inputs();

        return Check(requirements.size() == RequirementCount + 1,
                     "Signature has no small fixed arity limit") &&
               Check(signature->FindInput("field_127") == &requirements[127],
                     "Extended named lookup succeeds") &&
               Check(requirements.back().Name() == longName &&
                         signature->FindInput(longName) == &requirements.back(),
                     "Long canonical name is preserved");
    }
} // namespace

int main()
{
    const bool requirementsPassed = TestRequirements();

    const bool namesPassed = TestInvalidNames();

    const bool invalidRequirementPassed = TestInvalidRequirement();

    const bool requirementOwnershipPassed = TestRequirementOwnership();

    const bool emptyPassed = TestEmptySignature();

    const bool orderedPassed = TestOrderedSignature();

    const bool duplicatesPassed = TestDuplicateNames();

    const bool invalidSignaturePassed = TestInvalidSignature();

    const bool signatureOwnershipPassed = TestSignatureOwnership();

    const bool extendedPassed = TestExtendedSignature();

    std::cout << "EInformationPresence: size=" << sizeof(EInformationPresence)
              << ", alignment=" << alignof(EInformationPresence) << " bytes\n";

    std::cout << "InformationRequirement: size=" << sizeof(InformationRequirement)
              << ", alignment=" << alignof(InformationRequirement) << " bytes\n";

    std::cout << "ContractSignature: size=" << sizeof(ContractSignature)
              << ", alignment=" << alignof(ContractSignature) << " bytes\n";

    if (!requirementsPassed || !namesPassed || !invalidRequirementPassed ||
        !requirementOwnershipPassed || !emptyPassed || !orderedPassed || !duplicatesPassed ||
        !invalidSignaturePassed || !signatureOwnershipPassed || !extendedPassed)
    {
        return EXIT_FAILURE;
    }

    std::cout << "All contract signature tests passed.\n";

    return EXIT_SUCCESS;
}
