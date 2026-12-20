#include <ue/Version.hpp>
#include <ue/contract/ArgumentValidation.hpp>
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
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>
#include <ue/invocation/InvocationOutputs.hpp>

#include <array>
#include <compare>
#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using contributions::ContributionBinding;
    using contributions::EContributionAvailability;
    using contributions::ResolveAutomatic;
    using contributions::ResolveExplicit;
    using invocation::EInvocationPhase;
    using invocation::FindInvocationEndpoint;
    using invocation::InvocationEndpoint;
    using invocation::Invoke;
    using invocation::SInvocationPolicy;

    constexpr contracts::SContractDeclarationCoverage CompleteCoverage{
        .Effects = contracts::EDeclarationCoverage::Complete,
        .Authority = contracts::EDeclarationCoverage::Complete};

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

    struct SStep
    {
        const information::NativeRepresentation* Representation;
        int Increment;
        mutable unsigned int Calls = 0;
        mutable unsigned int Admissions = 0;
        mutable unsigned int Assessments = 0;
        bool Allowed = true;
        bool Evidence = true;
    };

    ue::TResult<void> Execute(information::ValueView state, contracts::ArgumentSequenceView inputs,
                              invocation::InvocationOutputWriter& writer)
    {
        const auto* step = state.TryGet<SStep>();

        if (step == nullptr || inputs.size() != 1 || inputs.front().Name != "value")
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        const auto* input = inputs.front().Value.NativeView().TryGet<int>();

        if (input == nullptr || *input < 0 || *input > 1000 || step->Increment < 0 ||
            step->Increment > 1000)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        ++step->Calls;

        auto value = information::SemanticValue::Bind(
            *step->Representation, information::Value::Make<int>(*input + step->Increment));

        if (!value)
        {
            return std::unexpected(value.error());
        }

        return writer.Add("value", std::move(*value));
    }

    ue::TResult<void> Admit(const ContributionBinding& binding, const InvocationEndpoint& endpoint,
                            contracts::ArgumentSequenceView, contracts::SArgumentValidationPolicy)
    {
        const auto* step = endpoint.State().TryGet<SStep>();

        if (step == nullptr || endpoint.Operation() != Execute ||
            &binding.Contribution().Descriptor() != &endpoint.Contribution().Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        ++step->Admissions;

        if (!step->Allowed)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    ue::TResult<contracts::SPropertyAssessment>
    AssessInvocation(const InvocationEndpoint& endpoint, const contracts::ContractDescriptor&,
                     const contracts::ContractProperty&, contracts::ArgumentSequenceView)
    {
        const auto* step = endpoint.State().TryGet<SStep>();

        if (step == nullptr)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        ++step->Assessments;

        return contracts::SPropertyAssessment{.Supported = step->Evidence};
    }

    ue::TResult<contracts::SPropertyAssessment>
    AssessResolution(const contributions::SContributionRegistration&,
                     const contracts::ContractDescriptor&, const contracts::ContractProperty&)
    {
        return contracts::SPropertyAssessment{.Supported = true};
    }

    ue::TResult<std::weak_ordering>
    PreferVersion(const contributions::SContributionRegistration& first,
                  const contributions::SContributionRegistration& second)
    {
        const std::weak_ordering order = first.Contribution.Descriptor().Version().Major <=>
                                         second.Contribution.Descriptor().Version().Major;

        return order;
    }

    constexpr SInvocationPolicy Policy{.Admit = Admit, .AssessProperty = AssessInvocation};

    information::RepresentationDescriptor MakeRepresentationDescriptor()
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.step").value(), {1, 0, 0})
                .value();

        return information::RepresentationDescriptor::Create(
                   information::RepresentationId::Parse("example.step.native").value(), {1, 0, 0},
                   semantic)
            .value();
    }

    contributions::ContributionDescriptor MakeDescriptor(ue::SVersion version)
    {
        return contributions::ContributionDescriptor::Create(
                   information::ContributionId::Parse("example.step.native").value(), version,
                   information::ContributionKindId::Parse("example.native").value())
            .value();
    }

    struct SFixture
    {
        information::NativeRepresentation Representation =
            information::NativeRepresentation::Create<int>(MakeRepresentationDescriptor()).value();
        contracts::ContractSignature Signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    information::ContractId::Parse("example.step").value(), {1, 0, 0})
                    .value(),
                {contracts::InformationRequirement::Create(
                     "value", Representation, contracts::EInformationPresence::Required)
                     .value()},
                {contracts::InformationRequirement::Create(
                     "value", Representation, contracts::EInformationPresence::Required)
                     .value()})
                .value();
        contracts::ContractDeclarations Declarations =
            contracts::ContractDeclarations::Create(
                Signature.Descriptor(),
                {contracts::ContractProperty::Create(
                     information::ContractPropertyId::Parse("example.step.support").value(),
                     contracts::EContractPropertyKind::Guarantee,
                     contracts::EPropertyRequirement::RequireSupport)
                     .value()},
                CompleteCoverage)
                .value();
        contracts::ContractView Contract =
            contracts::ContractView::Create(Signature, {.Declarations = std::cref(Declarations)})
                .value();
        contributions::ContributionDescriptor First = MakeDescriptor({1, 0, 0});
        contributions::ContributionDescriptor Second = MakeDescriptor({2, 0, 0});
        contributions::ContributionView FirstView =
            contributions::ContributionView::Create(First, Contract).value();
        contributions::ContributionView SecondView =
            contributions::ContributionView::Create(Second, Contract).value();
        ContributionBinding FirstBinding = ContributionBinding::Create(Contract, FirstView).value();
        ContributionBinding SecondBinding =
            ContributionBinding::Create(Contract, SecondView).value();
        SStep FirstStep{&Representation, 1};
        SStep SecondStep{&Representation, 2};
        InvocationEndpoint FirstEndpoint =
            InvocationEndpoint::Create(FirstView, Execute,
                                       information::ValueView::Borrow(FirstStep))
                .value();
        InvocationEndpoint SecondEndpoint =
            InvocationEndpoint::Create(SecondView, Execute,
                                       information::ValueView::Borrow(SecondStep))
                .value();
        std::array<InvocationEndpoint, 2> Endpoints{SecondEndpoint, FirstEndpoint};
        contributions::ContributionCatalog Catalog;
        contributions::SResolutionRequirements Requirements{.Contract = Contract,
                                                            .AssessProperty = AssessResolution};
        int Input = 3;
        std::array<contracts::SNamedArgument, 1> Arguments{contracts::SNamedArgument{
            "value", information::SemanticValueView::Bind(Representation,
                                                          information::ValueView::Borrow(Input))
                         .value()}};

        SFixture()
        {
            Catalog.Register(FirstView, EContributionAvailability::Available).value();
            Catalog.Register(SecondView, EContributionAvailability::Available).value();
        }
    };

    bool HasValue(const invocation::InvocationResult& result, int expected)
    {
        if (!result || result->Arguments().size() != 1)
        {
            return false;
        }

        const auto* argument = result->Find("value");
        const auto* value =
            argument == nullptr ? nullptr : argument->Value.NativeView().TryGet<int>();

        return value != nullptr && *value == expected;
    }

    bool TestExplicit()
    {
        const SFixture fixture;
        const auto selected = ResolveExplicit(fixture.Catalog.Entries(), fixture.Second.Id(),
                                              fixture.Second.Version(), fixture.Requirements);

        if (!selected)
        {
            return false;
        }

        const auto binding = ContributionBinding::Create(fixture.Contract, selected->Contribution);

        if (!binding)
        {
            return false;
        }

        const auto endpoint = FindInvocationEndpoint(*binding, fixture.Endpoints);

        if (!endpoint)
        {
            return false;
        }

        const auto result = Invoke(*binding, *endpoint, fixture.Arguments, Policy);

        return Check(endpoint->State().TryGet<SStep>() == &fixture.SecondStep &&
                         HasValue(result, 5) && fixture.FirstStep.Calls == 0 &&
                         fixture.SecondStep.Calls == 1 && fixture.SecondStep.Admissions == 1 &&
                         fixture.SecondStep.Assessments == 1,
                     "Exact resolved contribution executes its associated endpoint");
    }

    bool TestAutomatic()
    {
        SFixture fixture;
        const auto ambiguous = ResolveAutomatic(fixture.Catalog.Entries(), fixture.Requirements);
        const auto selected =
            ResolveAutomatic(fixture.Catalog.Entries(), fixture.Requirements, PreferVersion);

        if (!Check(HasError(ambiguous, ue::make_error_code(ue::EErrorCode::Ambiguous)) &&
                       selected && &selected->Contribution.Descriptor() == &fixture.Second,
                   "Automatic resolution honors explicit preference"))
        {
            return false;
        }

        if (!fixture.Catalog.SetAvailability(fixture.Second.Id(), fixture.Second.Version(),
                                             EContributionAvailability::Unavailable))
        {
            return false;
        }

        const auto available =
            ResolveAutomatic(fixture.Catalog.Entries(), fixture.Requirements, PreferVersion);

        if (!available)
        {
            return false;
        }

        const auto binding = ContributionBinding::Create(fixture.Contract, available->Contribution);

        if (!binding)
        {
            return false;
        }

        const auto endpoint = FindInvocationEndpoint(*binding, fixture.Endpoints);

        if (!endpoint)
        {
            return false;
        }

        return Check(
            &available->Contribution.Descriptor() == &fixture.First &&
                HasValue(Invoke(*binding, *endpoint, fixture.Arguments, Policy), 4) &&
                fixture.FirstStep.Calls == 1 && fixture.SecondStep.Calls == 0,
            "Unavailable contributions are excluded by resolution, not by endpoint lookup");
    }

    bool TestEndpointScope()
    {
        const SFixture fixture;
        const auto duplicateDescriptor = MakeDescriptor({2, 0, 0});
        const auto duplicateView =
            contributions::ContributionView::Create(duplicateDescriptor, fixture.Contract).value();
        const auto unrelated = InvocationEndpoint::Create(duplicateView, Execute).value();
        const auto declarations = fixture.Declarations;
        const auto otherContract = contracts::ContractView::Create(
                                       fixture.Signature, {.Declarations = std::cref(declarations)})
                                       .value();
        const auto otherView =
            contributions::ContributionView::Create(fixture.Second, otherContract).value();
        const auto otherFacet = InvocationEndpoint::Create(otherView, Execute).value();
        const std::array misses{fixture.FirstEndpoint, unrelated, otherFacet};
        const std::array duplicates{fixture.SecondEndpoint, fixture.SecondEndpoint};

        return Check(
            HasError(FindInvocationEndpoint(fixture.SecondBinding, {}),
                     ue::make_error_code(ue::EErrorCode::NotFound)) &&
                HasError(FindInvocationEndpoint(fixture.SecondBinding, misses),
                         ue::make_error_code(ue::EErrorCode::NotFound)) &&
                HasError(FindInvocationEndpoint(fixture.SecondBinding, duplicates),
                         ue::make_error_code(ue::EErrorCode::Ambiguous)) &&
                FindInvocationEndpoint(fixture.SecondBinding, fixture.Endpoints) &&
                fixture.FirstStep.Admissions == 0 && fixture.SecondStep.Admissions == 0 &&
                fixture.FirstStep.Calls == 0 && fixture.SecondStep.Calls == 0,
            "Lookup checks exact associations, never substitutes and invokes no callbacks");
    }

    bool TestInvalidScope()
    {
        SFixture fixture;
        const std::array endpoints{fixture.FirstEndpoint, fixture.FirstEndpoint,
                                   fixture.SecondEndpoint};
        const auto moved = std::move(fixture.Second);
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);

        return Check(
            moved.HasValue() &&
                HasError(FindInvocationEndpoint(fixture.FirstBinding, endpoints), invalid) &&
                HasError(FindInvocationEndpoint(fixture.SecondBinding, {}), invalid),
            "Invalid live associations take precedence over ambiguity or absence");
    }

    bool TestIndependentPolicies()
    {
        SFixture fixture;
        const auto selected =
            ResolveAutomatic(fixture.Catalog.Entries(), fixture.Requirements, PreferVersion);

        if (!selected)
        {
            return false;
        }

        const auto binding = ContributionBinding::Create(fixture.Contract, selected->Contribution);

        if (!binding)
        {
            return false;
        }

        const auto endpoint = FindInvocationEndpoint(*binding, fixture.Endpoints);

        if (!endpoint)
        {
            return false;
        }

        const auto denied = Invoke(*binding, *endpoint, fixture.Arguments);
        auto policy = Policy;
        policy.AssessProperty = nullptr;
        const auto unassessed = Invoke(*binding, *endpoint, fixture.Arguments, policy);
        fixture.SecondStep.Evidence = false;
        const auto refused = Invoke(*binding, *endpoint, fixture.Arguments, Policy);

        return Check(
            !denied && denied.error().Phase == EInvocationPhase::Admission && !unassessed &&
                unassessed.error().Phase == EInvocationPhase::MandatoryProperties && !refused &&
                refused.error().Phase == EInvocationPhase::MandatoryProperties &&
                !refused.error().BehaviorCalled() && fixture.SecondStep.Admissions == 2 &&
                fixture.SecondStep.Assessments == 1 && fixture.SecondStep.Calls == 0,
            "Resolution evidence never replaces per-call admission or assessment");
    }

    bool TestNoFallback()
    {
        SFixture fixture;
        fixture.SecondStep.Allowed = false;
        const auto endpoint = FindInvocationEndpoint(fixture.SecondBinding, fixture.Endpoints);

        if (!endpoint)
        {
            return false;
        }

        const auto denied = Invoke(fixture.SecondBinding, *endpoint, fixture.Arguments, Policy);

        return Check(!denied && denied.error().Phase == EInvocationPhase::Admission &&
                         denied.error().Error ==
                             std::make_error_code(std::errc::permission_denied) &&
                         !denied.error().BehaviorCalled() && fixture.SecondStep.Admissions == 1 &&
                         fixture.SecondStep.Calls == 0 && fixture.FirstStep.Admissions == 0 &&
                         fixture.FirstStep.Calls == 0,
                     "Admission refusal never falls back to another contribution");
    }

    bool TestComposition()
    {
        const SFixture fixture;
        const auto firstEndpoint = FindInvocationEndpoint(fixture.FirstBinding, fixture.Endpoints);
        const auto secondEndpoint =
            FindInvocationEndpoint(fixture.SecondBinding, fixture.Endpoints);

        if (!firstEndpoint || !secondEndpoint)
        {
            return false;
        }

        const auto first = Invoke(fixture.FirstBinding, *firstEndpoint, fixture.Arguments, Policy);

        if (!HasValue(first, 4))
        {
            return false;
        }

        const auto* original = first->Arguments().front().Value.NativeView().TryGet<int>();
        const auto second =
            Invoke(fixture.SecondBinding, *secondEndpoint, first->Arguments(), Policy);

        return Check(HasValue(second, 6) && HasValue(first, 4) && original != nullptr &&
                         first->Arguments().front().Value.NativeView().TryGet<int>() == original &&
                         fixture.FirstStep.Calls == 1 && fixture.SecondStep.Calls == 1 &&
                         fixture.FirstStep.Admissions == 1 && fixture.SecondStep.Admissions == 1,
                     "Explicit composition borrows live owned outputs without cloning");
    }

    bool TestCompositionMismatch()
    {
        const SFixture fixture;
        const auto first =
            Invoke(fixture.FirstBinding, fixture.FirstEndpoint, fixture.Arguments, Policy);

        if (!HasValue(first, 4))
        {
            return false;
        }

        const std::array renamed{
            contracts::SNamedArgument{"other", first->Arguments().front().Value}};
        const auto rejected =
            Invoke(fixture.SecondBinding, fixture.SecondEndpoint, renamed, Policy);

        return Check(!rejected && rejected.error().Phase == EInvocationPhase::Admission &&
                         rejected.error().Error ==
                             std::make_error_code(std::errc::invalid_argument) &&
                         !rejected.error().BehaviorCalled() && fixture.SecondStep.Admissions == 0 &&
                         fixture.SecondStep.Calls == 0 && HasValue(first, 4),
                     "Composition never guesses names or consumes the preceding result");
    }

    bool TestLargeEndpointScope()
    {
        const SFixture fixture;
        std::vector endpoints(1023, fixture.FirstEndpoint);
        endpoints.push_back(fixture.SecondEndpoint);

        const auto selected = FindInvocationEndpoint(fixture.SecondBinding, endpoints);

        if (!Check(selected && selected->State().TryGet<SStep>() == &fixture.SecondStep,
                   "Find the unique exact endpoint at the end of a large scope"))
        {
            return false;
        }

        endpoints.pop_back();

        if (!Check(HasError(FindInvocationEndpoint(fixture.SecondBinding, endpoints),
                            ue::make_error_code(ue::EErrorCode::NotFound)),
                   "A large scope without an exact association is not a match"))
        {
            return false;
        }

        endpoints.push_back(fixture.SecondEndpoint);
        endpoints.push_back(fixture.SecondEndpoint);

        if (!Check(HasError(FindInvocationEndpoint(fixture.SecondBinding, endpoints),
                            ue::make_error_code(ue::EErrorCode::Ambiguous)),
                   "Duplicate exact endpoints remain ambiguous at scale"))
        {
            return false;
        }

        endpoints.clear();

        return Check(
            HasValue(Invoke(fixture.SecondBinding, *selected, fixture.Arguments, Policy), 5) &&
                fixture.FirstStep.Calls == 0 && fixture.SecondStep.Calls == 1,
            "The returned endpoint copy does not borrow scope storage");
    }
} // namespace

int main()
{
    const std::array results{
        TestExplicit(),     TestAutomatic(),           TestEndpointScope(),
        TestInvalidScope(), TestIndependentPolicies(), TestNoFallback(),
        TestComposition(),  TestCompositionMismatch(), TestLargeEndpointScope()};

    for (const bool result : results)
    {
        if (!result)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All resolved invocation tests passed.\n";

    return EXIT_SUCCESS;
}
