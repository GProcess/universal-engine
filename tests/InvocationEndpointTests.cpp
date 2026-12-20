#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractConditions.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionBinding.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>

#include <array>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <stdexcept>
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
    namespace invocation = ue::invocation;

    using contributions::ContributionBinding;
    using invocation::CheckInvocationAdmission;
    using invocation::InvocationEndpoint;

    constexpr contracts::SContractDeclarationCoverage CompleteCoverage{
        .Effects = contracts::EDeclarationCoverage::Complete,
        .Authority = contracts::EDeclarationCoverage::Complete};

    static_assert(!std::is_default_constructible_v<InvocationEndpoint>);
    static_assert(std::is_trivially_copyable_v<InvocationEndpoint>);
    static_assert(std::is_nothrow_copy_constructible_v<InvocationEndpoint>);
    static_assert(std::is_nothrow_move_constructible_v<InvocationEndpoint>);
    static_assert(!std::is_copy_assignable_v<InvocationEndpoint>);
    static_assert(!std::is_move_assignable_v<InvocationEndpoint>);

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

    ue::TResult<void> UnexpectedContent(const int&)
    {
        throw std::runtime_error("Content validation must not run during admission");
    }

    ue::TResult<void> UnexpectedCondition(const contracts::SConditionContext&)
    {
        throw std::runtime_error("Condition must not run during admission");
    }

    ue::TResult<void> UnexpectedExecution(information::ValueView, contracts::ArgumentSequenceView,
                                          invocation::InvocationOutputWriter&)
    {
        throw std::runtime_error("Behavior must not run during admission");
    }

    struct SAdmissionProbe
    {
        mutable unsigned int Calls = 0;
        std::error_code Failure;
    };

    ue::TResult<void> Admit(const ContributionBinding& binding, const InvocationEndpoint& endpoint,
                            contracts::ArgumentSequenceView inputs,
                            contracts::SArgumentValidationPolicy policy)
    {
        const auto* probe = endpoint.State().TryGet<SAdmissionProbe>();

        if (probe == nullptr || endpoint.Operation() != UnexpectedExecution ||
            &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor() ||
            inputs.size() != 1 || inputs.front().Name != "value")
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (policy.RequireContentValidation && !inputs.front().Value.Association()->CanValidate())
        {
            return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
        }

        ++probe->Calls;

        if (probe->Failure)
        {
            return std::unexpected(probe->Failure);
        }

        return {};
    }

    ue::TResult<void> ZeroFailure(const ContributionBinding&, const InvocationEndpoint&,
                                  contracts::ArgumentSequenceView,
                                  contracts::SArgumentValidationPolicy)
    {
        return std::unexpected(std::error_code{});
    }

    ue::TResult<void> ThrowingAdmission(const ContributionBinding&, const InvocationEndpoint&,
                                        contracts::ArgumentSequenceView,
                                        contracts::SArgumentValidationPolicy)
    {
        throw std::runtime_error("Host admission failure");
    }

    information::RepresentationDescriptor MakeRepresentationDescriptor()
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.integer").value(), {1, 0, 0})
                .value();

        return information::RepresentationDescriptor::Create(
                   information::RepresentationId::Parse("example.integer.native").value(),
                   {1, 0, 0}, semantic)
            .value();
    }

    contracts::ContractSignature
    MakeSignature(const information::NativeRepresentation& representation)
    {
        return contracts::ContractSignature::Create(
                   contracts::ContractDescriptor::Create(
                       information::ContractId::Parse("example.invocation").value(), {1, 0, 0})
                       .value(),
                   {contracts::InformationRequirement::Create(
                        "value", representation, contracts::EInformationPresence::Required)
                        .value()},
                   {})
            .value();
    }

    contributions::ContributionDescriptor MakeDescriptor()
    {
        return contributions::ContributionDescriptor::Create(
                   information::ContributionId::Parse("example.invocation.native").value(),
                   {1, 0, 0}, information::ContributionKindId::Parse("example.native").value())
            .value();
    }

    contracts::ContractProperty MakeProperty(
        contracts::EContractPropertyKind kind,
        contracts::EPropertyRequirement requirement = contracts::EPropertyRequirement::Descriptive)
    {
        return contracts::ContractProperty::Create(
                   information::ContractPropertyId::Parse("example.property").value(), kind,
                   requirement)
            .value();
    }

    struct SFixture
    {
        information::NativeRepresentation Representation =
            information::NativeRepresentation::CreateValidated<int, UnexpectedContent>(
                MakeRepresentationDescriptor())
                .value();
        contracts::ContractSignature Signature = MakeSignature(Representation);
        contracts::ContractConditions Conditions =
            contracts::ContractConditions::Create(
                Signature,
                {contracts::ContractCondition::Create(
                     "pre", contracts::EConditionPhase::Precondition, UnexpectedCondition)
                     .value()})
                .value();
        contracts::ContractDeclarations Declarations =
            contracts::ContractDeclarations::Create(Signature.Descriptor(), {}, CompleteCoverage)
                .value();
        contracts::ContractView Contract =
            contracts::ContractView::Create(Signature, {.Conditions = std::cref(Conditions),
                                                        .Declarations = std::cref(Declarations)})
                .value();
        contributions::ContributionDescriptor Descriptor = MakeDescriptor();
        contributions::ContributionView Contribution =
            contributions::ContributionView::Create(Descriptor, Contract).value();
        ContributionBinding Binding = ContributionBinding::Create(Contract, Contribution).value();
        int Input = 7;
        std::array<contracts::SNamedArgument, 1> Arguments{contracts::SNamedArgument{
            "value", information::SemanticValueView::Bind(Representation,
                                                          information::ValueView::Borrow(Input))
                         .value()}};
        SAdmissionProbe Probe{};
        InvocationEndpoint Endpoint =
            InvocationEndpoint::Create(Contribution, UnexpectedExecution,
                                       information::ValueView::Borrow(Probe))
                .value();
    };

    ue::TResult<void> AdmitWithContract(const SFixture& fixture, contracts::ContractView contract)
    {
        const auto contribution =
            contributions::ContributionView::Create(fixture.Descriptor, contract).value();
        const auto binding = ContributionBinding::Create(contract, contribution).value();
        const auto endpoint =
            InvocationEndpoint::Create(contribution, UnexpectedExecution,
                                       information::ValueView::Borrow(fixture.Probe))
                .value();

        return CheckInvocationAdmission(binding, endpoint, fixture.Arguments, Admit);
    }

    bool TestEndpoint()
    {
        const SFixture fixture;
        const auto copy = fixture.Endpoint;
        const auto stateless =
            InvocationEndpoint::Create(fixture.Contribution, UnexpectedExecution);

        return Check(copy.CheckAssociations() && copy.CheckBinding(fixture.Binding) &&
                         copy.Operation() == UnexpectedExecution &&
                         copy.State().TryGet<SAdmissionProbe>() == &fixture.Probe &&
                         copy.State().TryGet<int>() == nullptr && stateless &&
                         !stateless->State().HasValue() &&
                         stateless->CheckBinding(fixture.Binding) && fixture.Probe.Calls == 0,
                     "Checked callable association preserves borrowed state");
    }

    bool TestInvalidCreation()
    {
        SFixture fixture;
        const auto metadata = contributions::ContributionView::Create(fixture.Descriptor).value();
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        if (!Check(HasError(InvocationEndpoint::Create(fixture.Contribution, nullptr), invalid) &&
                       HasError(InvocationEndpoint::Create(metadata, UnexpectedExecution),
                                unsupported),
                   "Reject null operations and metadata-only contributions"))
        {
            return false;
        }

        const auto moved = std::move(fixture.Descriptor);

        return Check(
            moved.HasValue() &&
                HasError(InvocationEndpoint::Create(fixture.Contribution, UnexpectedExecution),
                         ue::make_error_code(ue::EErrorCode::InvalidState)),
            "Detect invalid live contribution definitions");
    }

    bool TestExactAssociation()
    {
        const SFixture fixture;
        const auto duplicate = MakeDescriptor();
        const auto otherContribution =
            contributions::ContributionView::Create(duplicate, fixture.Contract).value();
        const auto otherEndpoint =
            InvocationEndpoint::Create(otherContribution, UnexpectedExecution).value();

        const auto declarations = fixture.Declarations;
        const auto otherContract =
            contracts::ContractView::Create(fixture.Signature,
                                            {.Conditions = std::cref(fixture.Conditions),
                                             .Declarations = std::cref(declarations)})
                .value();
        const auto otherFacet =
            contributions::ContributionView::Create(fixture.Descriptor, otherContract).value();
        const auto otherFacetEndpoint =
            InvocationEndpoint::Create(otherFacet, UnexpectedExecution).value();

        const auto signature = fixture.Signature;
        const auto independent =
            contributions::ContributionView::Create(
                fixture.Descriptor, contracts::ContractView::Create(signature).value())
                .value();
        const auto independentEndpoint =
            InvocationEndpoint::Create(independent, UnexpectedExecution).value();
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(HasError(otherEndpoint.CheckBinding(fixture.Binding), unsupported) &&
                         HasError(otherFacetEndpoint.CheckBinding(fixture.Binding), unsupported) &&
                         HasError(independentEndpoint.CheckBinding(fixture.Binding), unsupported) &&
                         fixture.Endpoint.CheckBinding(fixture.Binding),
                     "Equal metadata cannot substitute an executable association");
    }

    bool TestAdmission()
    {
        const SFixture fixture;
        const contracts::SArgumentValidationPolicy policy{.RequireContentValidation = true};

        return Check(
            CheckInvocationAdmission(fixture.Binding, fixture.Endpoint, fixture.Arguments, Admit,
                                     policy) &&
                CheckInvocationAdmission(fixture.Binding, fixture.Endpoint, fixture.Arguments,
                                         Admit, policy) &&
                fixture.Probe.Calls == 2,
            "Host admission runs per request without content, condition or business calls");
    }

    bool TestMissingAdmission()
    {
        const SFixture fixture;

        return Check(
            HasError(CheckInvocationAdmission(fixture.Binding, fixture.Endpoint, fixture.Arguments),
                     std::make_error_code(std::errc::permission_denied)) &&
                fixture.Probe.Calls == 0,
            "Missing admission policy is denied");
    }

    bool TestIncompleteCoverage()
    {
        const SFixture fixture;
        const auto unspecified =
            contracts::ContractDeclarations::Create(fixture.Signature.Descriptor(), {}).value();
        const auto partial = contracts::ContractDeclarations::Create(
                                 fixture.Signature.Descriptor(),
                                 {MakeProperty(contracts::EContractPropertyKind::Effect)},
                                 {.Effects = contracts::EDeclarationCoverage::Partial,
                                  .Authority = contracts::EDeclarationCoverage::Complete})
                                 .value();
        const auto noDeclarations = contracts::ContractView::Create(fixture.Signature).value();
        const auto unspecifiedContract =
            contracts::ContractView::Create(fixture.Signature,
                                            {.Declarations = std::cref(unspecified)})
                .value();
        const auto partialContract =
            contracts::ContractView::Create(fixture.Signature, {.Declarations = std::cref(partial)})
                .value();
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(HasError(AdmitWithContract(fixture, noDeclarations), unsupported) &&
                         HasError(AdmitWithContract(fixture, unspecifiedContract), unsupported) &&
                         HasError(AdmitWithContract(fixture, partialContract), unsupported) &&
                         fixture.Probe.Calls == 0,
                     "Unknown or partial declaration coverage fails before admission");
    }

    bool TestDeclaredProperties()
    {
        const SFixture fixture;
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        for (const auto kind : {contracts::EContractPropertyKind::Effect,
                                contracts::EContractPropertyKind::AuthorityRequirement})
        {
            const auto declarations =
                contracts::ContractDeclarations::Create(fixture.Signature.Descriptor(),
                                                        {MakeProperty(kind)}, CompleteCoverage)
                    .value();
            const auto contract = contracts::ContractView::Create(
                                      fixture.Signature, {.Declarations = std::cref(declarations)})
                                      .value();

            if (!Check(HasError(AdmitWithContract(fixture, contract), unsupported),
                       "Declared effects or authority requirements are out of scope"))
            {
                return false;
            }
        }

        return Check(fixture.Probe.Calls == 0, "Declaration refusal precedes host admission");
    }

    bool TestMandatoryGuaranteeBoundary()
    {
        const SFixture fixture;
        const auto declarations =
            contracts::ContractDeclarations::Create(
                fixture.Signature.Descriptor(),
                {MakeProperty(contracts::EContractPropertyKind::Guarantee,
                              contracts::EPropertyRequirement::RequireEnforcement)},
                CompleteCoverage)
                .value();
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();

        return Check(AdmitWithContract(fixture, contract) &&
                         HasError(contract.CheckMandatoryProperties(),
                                  std::make_error_code(std::errc::operation_not_supported)) &&
                         fixture.Probe.Calls == 1,
                     "Admission is not mandatory guarantee satisfaction");
    }

    bool TestInvalidInputs()
    {
        const SFixture fixture;
        const auto otherRepresentation = fixture.Representation;
        const auto other = information::SemanticValueView::Bind(
                               otherRepresentation, information::ValueView::Borrow(fixture.Input))
                               .value();
        const std::array wrong{contracts::SNamedArgument{"value", other}};
        const std::array unknown{
            contracts::SNamedArgument{"other", fixture.Arguments.front().Value}};
        const std::array duplicate{fixture.Arguments.front(), fixture.Arguments.front()};
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(
            HasError(CheckInvocationAdmission(fixture.Binding, fixture.Endpoint, {}, Admit),
                     invalid) &&
                HasError(CheckInvocationAdmission(fixture.Binding, fixture.Endpoint, wrong, Admit),
                         invalid) &&
                HasError(
                    CheckInvocationAdmission(fixture.Binding, fixture.Endpoint, unknown, Admit),
                    invalid) &&
                HasError(
                    CheckInvocationAdmission(fixture.Binding, fixture.Endpoint, duplicate, Admit),
                    invalid) &&
                fixture.Probe.Calls == 0,
            "Input structure is checked before any host callback");
    }

    bool TestPolicyFailures()
    {
        SFixture fixture;
        fixture.Probe.Failure = std::make_error_code(std::errc::io_error);

        if (!Check(HasError(CheckInvocationAdmission(fixture.Binding, fixture.Endpoint,
                                                     fixture.Arguments, Admit),
                            fixture.Probe.Failure) &&
                       HasError(CheckInvocationAdmission(fixture.Binding, fixture.Endpoint,
                                                         fixture.Arguments, ZeroFailure),
                                ue::make_error_code(ue::EErrorCode::InvalidState)) &&
                       fixture.Probe.Calls == 1,
                   "Preserve policy errors and reject a zero error failure"))
        {
            return false;
        }

        try
        {
            const auto result = CheckInvocationAdmission(fixture.Binding, fixture.Endpoint,
                                                         fixture.Arguments, ThrowingAdmission);

            return Check(false, result.has_value()
                                    ? "Admission returned success instead of throwing"
                                    : "Admission returned an error instead of throwing");
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
    }

    bool TestInvalidLiveAssociations()
    {
        SFixture fixture;
        const auto moved = std::move(fixture.Declarations);
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);

        return Check(moved.HasValue() && HasError(fixture.Endpoint.CheckAssociations(), invalid) &&
                         HasError(CheckInvocationAdmission(fixture.Binding, fixture.Endpoint,
                                                           fixture.Arguments, Admit),
                                  invalid) &&
                         fixture.Probe.Calls == 0,
                     "Invalid live borrowed declarations refuse admission");
    }
} // namespace

int main()
{
    const std::array results{TestEndpoint(),
                             TestInvalidCreation(),
                             TestExactAssociation(),
                             TestAdmission(),
                             TestMissingAdmission(),
                             TestIncompleteCoverage(),
                             TestDeclaredProperties(),
                             TestMandatoryGuaranteeBoundary(),
                             TestInvalidInputs(),
                             TestPolicyFailures(),
                             TestInvalidLiveAssociations()};

    for (const bool result : results)
    {
        if (!result)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "InvocationEndpoint: size=" << sizeof(InvocationEndpoint)
              << ", alignment=" << alignof(InvocationEndpoint) << '\n';

    return EXIT_SUCCESS;
}
