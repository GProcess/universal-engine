#include <ue/Version.hpp>
#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/contributions/ContributionCatalog.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <optional>
#include <span>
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

    using contributions::EContributionAvailability;
    using contributions::EResolutionEligibility;
    using contributions::SContributionRegistration;
    using contributions::SResolutionRequirements;

    static_assert(std::is_trivially_copyable_v<SResolutionRequirements>);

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
                       information::ContractId::Parse("example.operation").value(), {1, 0, 0})
                       .value(),
                   std::move(inputs), {})
            .value();
    }

    contributions::ContributionDescriptor MakeDescriptor(ue::SVersion version = {1, 0, 0},
                                                         std::string_view kind = "example.native")
    {
        return contributions::ContributionDescriptor::Create(
                   information::ContributionId::Parse("example.operation.native").value(), version,
                   information::ContributionKindId::Parse(kind).value())
            .value();
    }

    SContributionRegistration
    MakeRegistration(const contributions::ContributionDescriptor& descriptor,
                     std::optional<contracts::ContractView> contract,
                     EContributionAvailability availability = EContributionAvailability::Available)
    {
        return {contributions::ContributionView::Create(descriptor, contract).value(),
                availability};
    }

    struct SFixture
    {
        contracts::ContractSignature Signature = MakeSignature();
        contracts::ContractView Contract = contracts::ContractView::Create(Signature).value();
        contributions::ContributionDescriptor First = MakeDescriptor();
        contributions::ContributionDescriptor Second = MakeDescriptor({2, 0, 0});
        SContributionRegistration A = MakeRegistration(First, Contract);
        SContributionRegistration B = MakeRegistration(Second, Contract);
        SResolutionRequirements Requirements{Contract};
    };

    contracts::ContractDeclarations MakeDeclarations(const contracts::ContractSignature& signature)
    {
        const auto property = contracts::ContractProperty::Create(
                                  information::ContractPropertyId::Parse("example.support").value(),
                                  contracts::EContractPropertyKind::Guarantee,
                                  contracts::EPropertyRequirement::RequireSupport)
                                  .value();

        return contracts::ContractDeclarations::Create(signature.Descriptor(), {property}).value();
    }

    ue::TResult<contracts::SPropertyAssessment>
    AssessVersion(const SContributionRegistration& candidate, const contracts::ContractDescriptor&,
                  const contracts::ContractProperty&)
    {
        return contracts::SPropertyAssessment{
            .Supported = candidate.Contribution.Descriptor().Version().Major == 2};
    }

    ue::TResult<contracts::SPropertyAssessment>
    FailingAssessment(const SContributionRegistration&, const contracts::ContractDescriptor&,
                      const contracts::ContractProperty&)
    {
        return std::unexpected(std::make_error_code(std::errc::operation_not_supported));
    }

    ue::TResult<contracts::SPropertyAssessment>
    ThrowingAssessment(const SContributionRegistration&, const contracts::ContractDescriptor&,
                       const contracts::ContractProperty&)
    {
        throw std::runtime_error("Assessment failed");
    }

    bool TestExplicit()
    {
        const SFixture fixture;
        const std::array candidates{fixture.B, fixture.A};

        const auto first = contributions::ResolveExplicit(candidates, fixture.First.Id(), {1, 0, 0},
                                                          fixture.Requirements);
        const auto second = contributions::ResolveExplicit(candidates, fixture.First.Id(),
                                                           {2, 0, 0}, fixture.Requirements);

        return Check(first && second && &first->Contribution.Descriptor() == &fixture.First &&
                         &second->Contribution.Descriptor() == &fixture.Second,
                     "Exact version selection is independent of enumeration order");
    }

    bool TestMissing()
    {
        const SFixture fixture;
        const std::array candidates{fixture.A, fixture.B};

        return Check(HasError(contributions::ResolveExplicit(candidates, fixture.First.Id(),
                                                             {3, 0, 0}, fixture.Requirements),
                              ue::EErrorCode::NotFound) &&
                         HasError(contributions::ResolveExplicit({}, fixture.First.Id(), {1, 0, 0},
                                                                 fixture.Requirements),
                                  ue::EErrorCode::NotFound),
                     "Missing exact keys never select an alternative");
    }

    bool TestDuplicate()
    {
        const SFixture fixture;
        auto unavailable = fixture.A;
        unavailable.Availability = EContributionAvailability::Unavailable;
        const std::array candidates{fixture.A, unavailable};

        return Check(HasError(contributions::ResolveExplicit(candidates, fixture.First.Id(),
                                                             {1, 0, 0}, fixture.Requirements),
                              ue::EErrorCode::Ambiguous),
                     "Duplicate exact keys in a supplied scope are ambiguous");
    }

    bool TestAvailability()
    {
        const SFixture fixture;
        auto unknown = fixture.A;
        unknown.Availability = EContributionAvailability::Unknown;
        auto unavailable = fixture.B;
        unavailable.Availability = EContributionAvailability::Unavailable;
        const std::array candidates{unknown, fixture.B};

        return Check(contributions::AssessContribution(unknown, fixture.Requirements) ==
                             EResolutionEligibility::Unavailable &&
                         contributions::AssessContribution(unavailable, fixture.Requirements) ==
                             EResolutionEligibility::Unavailable &&
                         contributions::AssessContribution(fixture.A, fixture.Requirements) ==
                             EResolutionEligibility::Eligible &&
                         HasError(contributions::ResolveExplicit(candidates, fixture.First.Id(),
                                                                 {1, 0, 0}, fixture.Requirements),
                                  std::make_error_code(std::errc::operation_not_supported)),
                     "Unknown or unavailable entries are not substituted or promoted");
    }

    bool TestCriteria()
    {
        const SFixture fixture;
        auto requirements = fixture.Requirements;
        requirements.Query = {.Id = std::cref(fixture.First.Id()),
                              .Version = ue::SVersion{2, 0, 0},
                              .Kind = std::cref(fixture.First.Kind()),
                              .ContractIdentity = std::cref(fixture.Signature.Descriptor().Id()),
                              .ContractVersion = fixture.Signature.Descriptor().Version(),
                              .Availability = EContributionAvailability::Available};
        const std::array candidates{fixture.A, fixture.B};

        return Check(contributions::AssessContribution(fixture.A, requirements) ==
                             EResolutionEligibility::CriteriaMismatch &&
                         contributions::AssessContribution(fixture.B, requirements) ==
                             EResolutionEligibility::Eligible &&
                         HasError(contributions::ResolveExplicit(candidates, fixture.First.Id(),
                                                                 {1, 0, 0}, requirements),
                                  std::make_error_code(std::errc::operation_not_supported)),
                     "All query criteria remain mandatory during exact resolution");
    }

    bool TestMissingContract()
    {
        const SFixture fixture;
        const auto candidate = MakeRegistration(fixture.First, std::nullopt);

        return Check(contributions::AssessContribution(candidate, fixture.Requirements) ==
                         EResolutionEligibility::MissingContract,
                     "Metadata alone does not establish a contract");
    }

    bool TestCompatibility()
    {
        const SFixture fixture;
        const auto independent = fixture.Signature;
        const auto independentView = contracts::ContractView::Create(independent).value();
        const auto uncertain = MakeRegistration(fixture.First, independentView);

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
        const auto incompatibleSignature =
            MakeSignature({contracts::InformationRequirement::Create(
                               "value", representation, contracts::EInformationPresence::Required)
                               .value()});
        const auto incompatible = MakeRegistration(
            fixture.Second, contracts::ContractView::Create(incompatibleSignature).value());

        return Check(contributions::AssessContribution(uncertain, fixture.Requirements) ==
                             EResolutionEligibility::Undetermined &&
                         contributions::AssessContribution(incompatible, fixture.Requirements) ==
                             EResolutionEligibility::IncompatibleContract,
                     "Unproven compatibility and established incompatibility are distinct");
    }

    bool TestMandatory()
    {
        const SFixture fixture;
        const auto declarations = MakeDeclarations(fixture.Signature);
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();
        const auto first = MakeRegistration(fixture.First, contract);
        const auto second = MakeRegistration(fixture.Second, contract);

        return Check(contributions::AssessContribution(second, {contract}) ==
                             EResolutionEligibility::UnsatisfiedProperties &&
                         contributions::AssessContribution(first, {contract, {}, AssessVersion}) ==
                             EResolutionEligibility::UnsatisfiedProperties &&
                         contributions::AssessContribution(second, {contract, {}, AssessVersion}) ==
                             EResolutionEligibility::Eligible,
                     "Mandatory property assessment is candidate-specific and restrictive");
    }

    bool TestAssessmentFailure()
    {
        const SFixture fixture;
        const auto declarations = MakeDeclarations(fixture.Signature);
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();
        const auto candidate = MakeRegistration(fixture.Second, contract);
        const auto failure =
            contributions::AssessContribution(candidate, {contract, {}, FailingAssessment});
        auto unavailable = candidate;
        unavailable.Availability = EContributionAvailability::Unavailable;

        if (!Check(HasError(failure, std::make_error_code(std::errc::operation_not_supported)) &&
                       contributions::AssessContribution(unavailable,
                                                         {contract, {}, ThrowingAssessment}) ==
                           EResolutionEligibility::Unavailable,
                   "Evaluator errors are propagated; excluded candidates skip policy"))
        {
            return false;
        }

        try
        {
            const auto result =
                contributions::AssessContribution(candidate, {contract, {}, ThrowingAssessment});

            return Check(false, result.has_value()
                                    ? "Evaluator returned a value instead of throwing"
                                    : "Evaluator returned an error instead of throwing");
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
    }

    bool TestInvalidRequest()
    {
        const SFixture fixture;
        auto id = information::ContributionId::Parse("example.invalid").value();
        const auto movedId = std::move(id);
        auto requirements = fixture.Requirements;
        requirements.Query.Availability = static_cast<EContributionAvailability>(99);

        auto signature = MakeSignature();
        const auto view = contracts::ContractView::Create(signature).value();
        const auto movedSignature = std::move(signature);

        return Check(
            movedId.HasValue() && movedSignature.HasValue() &&
                HasError(contributions::ResolveExplicit({}, id, {1, 0, 0}, fixture.Requirements),
                         std::make_error_code(std::errc::invalid_argument)) &&
                HasError(contributions::AssessContribution(fixture.A, requirements),
                         std::make_error_code(std::errc::invalid_argument)) &&
                HasError(contributions::ResolveExplicit({}, fixture.First.Id(), {1, 0, 0}, {view}),
                         ue::EErrorCode::InvalidState),
            "Invalid requests fail even with an empty scope");
    }

    bool TestInvalidCandidate()
    {
        const SFixture fixture;
        auto invalidAvailability = fixture.A;
        invalidAvailability.Availability = static_cast<EContributionAvailability>(99);

        auto descriptor = MakeDescriptor();
        const auto invalid = MakeRegistration(descriptor, fixture.Contract);
        const auto moved = std::move(descriptor);
        const std::array candidates{fixture.B, invalid};

        return Check(moved.HasValue() &&
                         HasError(contributions::AssessContribution(invalidAvailability,
                                                                    fixture.Requirements),
                                  ue::EErrorCode::InvalidState) &&
                         HasError(contributions::ResolveExplicit(candidates, fixture.Second.Id(),
                                                                 {2, 0, 0}, fixture.Requirements),
                                  ue::EErrorCode::InvalidState),
                     "Invalid scope entries cannot silently disappear");
    }

    bool TestSnapshot()
    {
        const SFixture fixture;
        contributions::ContributionCatalog catalog;

        if (!catalog.Register(fixture.A.Contribution, EContributionAvailability::Available))
        {
            return false;
        }

        const auto selected = contributions::ResolveExplicit(catalog.Entries(), fixture.First.Id(),
                                                             {1, 0, 0}, fixture.Requirements);

        return Check(selected && catalog.Remove(fixture.First.Id(), {1, 0, 0}) &&
                         catalog.Entries().empty() &&
                         &selected->Contribution.Descriptor() == &fixture.First &&
                         selected->Availability == EContributionAvailability::Available,
                     "Selection copies a registration, not a catalog element address");
    }

    ue::TResult<std::weak_ordering> PreferHigherMajor(const SContributionRegistration& first,
                                                      const SContributionRegistration& second)
    {
        return std::weak_ordering{first.Contribution.Descriptor().Version().Major <=>
                                  second.Contribution.Descriptor().Version().Major};
    }

    ue::TResult<std::weak_ordering> FailingPreference(const SContributionRegistration&,
                                                      const SContributionRegistration&)
    {
        return std::unexpected(std::make_error_code(std::errc::io_error));
    }

    ue::TResult<std::weak_ordering> ThrowingPreference(const SContributionRegistration&,
                                                       const SContributionRegistration&)
    {
        throw std::runtime_error("Preference failed");
    }

    ue::TResult<contracts::SPropertyAssessment>
    FailSecondAssessment(const SContributionRegistration& candidate,
                         const contracts::ContractDescriptor&, const contracts::ContractProperty&)
    {
        if (candidate.Contribution.Descriptor().Version().Major == 2)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return contracts::SPropertyAssessment{.Supported = true};
    }

    bool TestAutomaticUnique()
    {
        const SFixture fixture;
        const std::array candidates{fixture.A};

        const auto result =
            contributions::ResolveAutomatic(candidates, fixture.Requirements, ThrowingPreference);

        return Check(result && &result->Contribution.Descriptor() == &fixture.First,
                     "One eligible candidate needs no preference comparison");
    }

    bool TestAutomaticNoMatch()
    {
        const SFixture fixture;
        auto unavailable = fixture.A;
        unavailable.Availability = EContributionAvailability::Unavailable;
        const std::array candidates{unavailable};
        auto requirements = fixture.Requirements;
        const auto otherKind = information::ContributionKindId::Parse("example.other").value();
        requirements.Query.Kind = std::cref(otherKind);

        return Check(HasError(contributions::ResolveAutomatic({}, fixture.Requirements),
                              ue::EErrorCode::NotFound) &&
                         HasError(contributions::ResolveAutomatic(candidates, requirements),
                                  ue::EErrorCode::NotFound) &&
                         HasError(contributions::ResolveAutomatic(candidates, fixture.Requirements),
                                  std::make_error_code(std::errc::operation_not_supported)),
                     "Empty, unmatched and rejected scopes have distinct results");
    }

    bool TestAutomaticAmbiguous()
    {
        const SFixture fixture;
        const std::array forward{fixture.A, fixture.B};
        const std::array reversed{fixture.B, fixture.A};
        const std::array duplicates{fixture.A, fixture.A};

        return Check(HasError(contributions::ResolveAutomatic(forward, fixture.Requirements),
                              ue::EErrorCode::Ambiguous) &&
                         HasError(contributions::ResolveAutomatic(reversed, fixture.Requirements),
                                  ue::EErrorCode::Ambiguous) &&
                         HasError(contributions::ResolveAutomatic(duplicates, fixture.Requirements),
                                  ue::EErrorCode::Ambiguous),
                     "No implicit version, registration order or duplicate preference");
    }

    bool TestAutomaticPreference()
    {
        const SFixture fixture;
        const std::array forward{fixture.A, fixture.B};
        const std::array reversed{fixture.B, fixture.A};
        const auto first =
            contributions::ResolveAutomatic(forward, fixture.Requirements, PreferHigherMajor);
        const auto second =
            contributions::ResolveAutomatic(reversed, fixture.Requirements, PreferHigherMajor);

        return Check(first && second && &first->Contribution.Descriptor() == &fixture.Second &&
                         &second->Contribution.Descriptor() == &fixture.Second,
                     "A stable preference selects the same winner in either order");
    }

    bool TestAutomaticTies()
    {
        const SFixture fixture;
        const std::array lowerTie{fixture.A, fixture.A, fixture.B};
        const std::array laterLowerTie{fixture.B, fixture.A, fixture.A};
        const auto sameRankDescriptor = MakeDescriptor({2, 1, 0});
        const auto sameRank = MakeRegistration(sameRankDescriptor, fixture.Contract);
        const std::array bestTie{fixture.A, fixture.B, sameRank};
        const std::array reversedBestTie{sameRank, fixture.B, fixture.A};

        const auto first =
            contributions::ResolveAutomatic(lowerTie, fixture.Requirements, PreferHigherMajor);
        const auto second =
            contributions::ResolveAutomatic(laterLowerTie, fixture.Requirements, PreferHigherMajor);

        return Check(first && second && &first->Contribution.Descriptor() == &fixture.Second &&
                         &second->Contribution.Descriptor() == &fixture.Second &&
                         HasError(contributions::ResolveAutomatic(bestTie, fixture.Requirements,
                                                                  PreferHigherMajor),
                                  ue::EErrorCode::Ambiguous) &&
                         HasError(contributions::ResolveAutomatic(
                                      reversedBestTie, fixture.Requirements, PreferHigherMajor),
                                  ue::EErrorCode::Ambiguous),
                     "Only ties at the final best rank cause ambiguity");
    }

    bool TestAutomaticFiltering()
    {
        const SFixture fixture;
        auto unavailable = fixture.B;
        unavailable.Availability = EContributionAvailability::Unavailable;
        const auto independent = fixture.Signature;
        const auto uncertain =
            MakeRegistration(fixture.Second, contracts::ContractView::Create(independent).value());
        const auto metadata = MakeRegistration(fixture.Second, std::nullopt);
        const std::array candidates{unavailable, uncertain, metadata, fixture.A};
        const auto selected =
            contributions::ResolveAutomatic(candidates, fixture.Requirements, ThrowingPreference);

        auto requirements = fixture.Requirements;
        requirements.Query.Version = ue::SVersion{1, 0, 0};
        const std::array alternatives{fixture.B, fixture.A};
        const auto filtered =
            contributions::ResolveAutomatic(alternatives, requirements, ThrowingPreference);

        return Check(selected && filtered &&
                         &selected->Contribution.Descriptor() == &fixture.First &&
                         &filtered->Contribution.Descriptor() == &fixture.First,
                     "Unavailable, incompatible or unmatched candidates never reach preference");
    }

    bool TestAutomaticMandatory()
    {
        const SFixture fixture;
        const auto declarations = MakeDeclarations(fixture.Signature);
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();
        const std::array candidates{MakeRegistration(fixture.First, contract),
                                    MakeRegistration(fixture.Second, contract)};

        const auto result = contributions::ResolveAutomatic(
            candidates, {contract, {}, AssessVersion}, ThrowingPreference);

        return Check(result && &result->Contribution.Descriptor() == &fixture.Second &&
                         HasError(contributions::ResolveAutomatic(candidates, {contract}),
                                  std::make_error_code(std::errc::operation_not_supported)),
                     "Mandatory properties are satisfied before comparing preferences");
    }

    bool TestAutomaticPolicyErrors()
    {
        const SFixture fixture;
        const std::array candidates{fixture.A, fixture.B};
        const auto declarations = MakeDeclarations(fixture.Signature);
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();
        const std::array assessmentCandidates{MakeRegistration(fixture.First, contract),
                                              MakeRegistration(fixture.First, contract),
                                              MakeRegistration(fixture.Second, contract)};

        if (!Check(HasError(contributions::ResolveAutomatic(candidates, fixture.Requirements,
                                                            FailingPreference),
                            std::make_error_code(std::errc::io_error)) &&
                       HasError(contributions::ResolveAutomatic(
                                    assessmentCandidates, {contract, {}, FailSecondAssessment}),
                                std::make_error_code(std::errc::io_error)),
                   "Policy errors propagate even after provisional selection or ambiguity"))
        {
            return false;
        }

        try
        {
            const auto result = contributions::ResolveAutomatic(candidates, fixture.Requirements,
                                                                ThrowingPreference);

            return Check(false, result.has_value()
                                    ? "Preference returned a value instead of throwing"
                                    : "Preference returned an error instead of throwing");
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
    }

    bool TestAutomaticInvalidState()
    {
        const SFixture fixture;
        auto requirements = fixture.Requirements;
        requirements.Query.Availability = static_cast<EContributionAvailability>(99);

        const auto declarations = MakeDeclarations(fixture.Signature);
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();
        const auto first = MakeRegistration(fixture.First, contract);
        auto invalid = MakeRegistration(fixture.Second, contract);
        invalid.Availability = static_cast<EContributionAvailability>(99);
        const std::array candidates{first, invalid};

        return Check(HasError(contributions::ResolveAutomatic({}, requirements),
                              std::make_error_code(std::errc::invalid_argument)) &&
                         HasError(contributions::ResolveAutomatic(
                                      candidates, {contract, {}, ThrowingAssessment}),
                                  ue::EErrorCode::InvalidState),
                     "Invalid request or scope is rejected before policy execution");
    }

    bool TestAutomaticSnapshot()
    {
        const SFixture fixture;
        contributions::ContributionCatalog catalog;

        if (!catalog.Register(fixture.A.Contribution, EContributionAvailability::Available) ||
            !catalog.Register(fixture.B.Contribution, EContributionAvailability::Available))
        {
            return false;
        }

        const auto result = contributions::ResolveAutomatic(catalog.Entries(), fixture.Requirements,
                                                            PreferHigherMajor);

        return Check(result && catalog.Remove(fixture.Second.Id(), {2, 0, 0}) &&
                         &result->Contribution.Descriptor() == &fixture.Second &&
                         result->Availability == EContributionAvailability::Available,
                     "Automatic selection copies the registration snapshot");
    }

    bool TestLargeResolutionScope()
    {
        constexpr std::size_t count = 1024;
        const SFixture fixture;
        std::vector<contributions::ContributionDescriptor> descriptors;
        descriptors.reserve(count);

        for (std::size_t i = 0; i < count; ++i)
        {
            descriptors.push_back(MakeDescriptor({static_cast<std::uint32_t>(i + 1), 0, 0}));
        }

        std::vector<SContributionRegistration> candidates;
        candidates.reserve(count);

        for (const auto& descriptor : descriptors)
        {
            candidates.push_back(MakeRegistration(descriptor, fixture.Contract));
        }

        const auto first =
            contributions::ResolveAutomatic(candidates, fixture.Requirements, PreferHigherMajor);

        const auto exact =
            contributions::ResolveExplicit(candidates, descriptors[count / 2].Id(),
                                           descriptors[count / 2].Version(), fixture.Requirements);

        if (!Check(first && exact && &first->Contribution.Descriptor() == &descriptors.back() &&
                       &exact->Contribution.Descriptor() == &descriptors[count / 2] &&
                       HasError(contributions::ResolveAutomatic(candidates, fixture.Requirements),
                                ue::EErrorCode::Ambiguous),
                   "Large scope preserves exact selection and best rank"))
        {
            return false;
        }

        std::reverse(candidates.begin(), candidates.end());

        const auto reversed =
            contributions::ResolveAutomatic(candidates, fixture.Requirements, PreferHigherMajor);

        candidates.front().Availability = EContributionAvailability::Unavailable;

        const auto next =
            contributions::ResolveAutomatic(candidates, fixture.Requirements, PreferHigherMajor);

        candidates.clear();

        return Check(reversed && next &&
                         &reversed->Contribution.Descriptor() == &descriptors.back() &&
                         &next->Contribution.Descriptor() == &descriptors[count - 2] &&
                         first->Availability == EContributionAvailability::Available &&
                         &first->Contribution.Descriptor() == &descriptors.back() &&
                         &exact->Contribution.Descriptor() == &descriptors[count / 2],
                     "Order and scope mutation preserve borrowed selection snapshots");
    }

    bool TestExplicitAuditPrecedence()
    {
        const SFixture fixture;
        const auto declarations = MakeDeclarations(fixture.Signature);
        const auto contract = contracts::ContractView::Create(
                                  fixture.Signature, {.Declarations = std::cref(declarations)})
                                  .value();

        const auto candidate = MakeRegistration(fixture.First, contract);
        const std::array duplicates{candidate, candidate};

        auto invalid = MakeRegistration(fixture.Second, contract);
        invalid.Availability = static_cast<EContributionAvailability>(99);
        const std::array invalidScope{candidate, candidate, invalid};

        const std::array unique{candidate};
        const std::array second{MakeRegistration(fixture.Second, contract)};
        const auto requirements = SResolutionRequirements{contract, {}, ThrowingAssessment};

        if (!Check(
                HasError(contributions::ResolveExplicit(duplicates, fixture.First.Id(), {1, 0, 0},
                                                        requirements),
                         ue::EErrorCode::Ambiguous) &&
                    HasError(contributions::ResolveExplicit(invalidScope, fixture.First.Id(),
                                                            {1, 0, 0}, requirements),
                             ue::EErrorCode::InvalidState) &&
                    HasError(contributions::ResolveExplicit(second, fixture.Second.Id(), {2, 0, 0},
                                                            {contract, {}, FailSecondAssessment}),
                             std::make_error_code(std::errc::io_error)) &&
                    HasError(contributions::ResolveExplicit(unique, fixture.First.Id(), {1, 0, 0},
                                                            {contract, {}, FailingAssessment}),
                             std::make_error_code(std::errc::operation_not_supported)),
                "Explicit ambiguity and invalid scope precede policy execution"))
        {
            return false;
        }

        try
        {
            const auto result =
                contributions::ResolveExplicit(unique, fixture.First.Id(), {1, 0, 0}, requirements);

            return Check(false, result.has_value()
                                    ? "Explicit assessment returned a value instead of throwing"
                                    : "Explicit assessment returned an error instead of throwing");
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
    }
} // namespace

int main()
{
    const std::array results{TestExplicit(),
                             TestMissing(),
                             TestDuplicate(),
                             TestAvailability(),
                             TestCriteria(),
                             TestMissingContract(),
                             TestCompatibility(),
                             TestMandatory(),
                             TestAssessmentFailure(),
                             TestInvalidRequest(),
                             TestInvalidCandidate(),
                             TestSnapshot(),
                             TestAutomaticUnique(),
                             TestAutomaticNoMatch(),
                             TestAutomaticAmbiguous(),
                             TestAutomaticPreference(),
                             TestAutomaticTies(),
                             TestAutomaticFiltering(),
                             TestAutomaticMandatory(),
                             TestAutomaticPolicyErrors(),
                             TestAutomaticInvalidState(),
                             TestAutomaticSnapshot(),
                             TestLargeResolutionScope(),
                             TestExplicitAuditPrecedence()};

    std::cout << "EResolutionEligibility: size=" << sizeof(EResolutionEligibility)
              << ", alignment=" << alignof(EResolutionEligibility) << " bytes\n";
    std::cout << "SResolutionRequirements: size=" << sizeof(SResolutionRequirements)
              << ", alignment=" << alignof(SResolutionRequirements) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contribution resolution tests passed.\n";

    return EXIT_SUCCESS;
}
