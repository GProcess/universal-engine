#include "CompositionFixture.hpp"

#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    namespace comp = ue::composition;
    namespace fixture = ue::examples::composition;
    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;

    using comp::EPortRole;
    using fixture::SContract;
    using EPresence = contracts::EInformationPresence;
    using EKind = contracts::EContractPropertyKind;
    using ERequirement = contracts::EPropertyRequirement;

    static_assert(!std::is_default_constructible_v<comp::CompositionDefinition>);
    static_assert(!std::is_copy_constructible_v<comp::CompositionDefinition>);
    static_assert(std::is_nothrow_move_constructible_v<comp::CompositionDefinition>);
    static_assert(!std::is_move_assignable_v<comp::CompositionDefinition>);

    template <typename T>
    concept CRvalueNodes = requires(T&& value) { std::move(value).Nodes(); };
    template <typename T>
    concept CRvalueConnections = requires(T&& value) { std::move(value).Connections(); };
    static_assert(!CRvalueNodes<comp::CompositionDefinition>);
    static_assert(!CRvalueConnections<comp::CompositionDefinition>);
    static_assert(std::is_same_v<decltype(std::declval<comp::CompositionDefinition>().Interface()),
                                 std::optional<contracts::ContractView>>);

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    template <typename T> bool HasError(const ue::TResult<T>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    constexpr comp::SPortReference Input{EPortRole::CompositionInput, "", "input"};
    constexpr comp::SPortReference Output{EPortRole::CompositionOutput, "", "output"};
    constexpr comp::SPortReference FirstIn{EPortRole::NodeInput, "first", "input"};
    constexpr comp::SPortReference FirstOut{EPortRole::NodeOutput, "first", "output"};
    constexpr comp::SPortReference SecondIn{EPortRole::NodeInput, "second", "input"};
    constexpr comp::SPortReference SecondOut{EPortRole::NodeOutput, "second", "output"};

    constexpr std::array Chain{comp::SConnectionSpec{Input, FirstIn},
                               comp::SConnectionSpec{FirstOut, SecondIn},
                               comp::SConnectionSpec{SecondOut, Output}};

    void TestStructure()
    {
        const auto representation = fixture::MakeRepresentation();
        const auto otherRepresentation = fixture::MakeRepresentation();
        const SContract composite{"example.composite", representation};
        const SContract operation{"example.operation", representation};
        const SContract other{"example.other", otherRepresentation};
        const SContract optional{"example.optional", representation, EPresence::Required,
                                 EPresence::Optional};
        const SContract optionalInput{"example.optional_input", representation, EPresence::Optional,
                                      EPresence::Required};
        std::string first = "first";
        std::array nodes{comp::SNodeSpec{first, operation.View},
                         comp::SNodeSpec{"second", operation.View}};

        auto definition =
            comp::CompositionDefinition::Create(composite.View, nodes, Chain, fixture::Limits);
        Require(definition && definition->HasValue() && definition->Nodes().size() == 2 &&
                    definition->Connections().size() == 3 && definition->Interface() &&
                    &definition->Interface()->Signature() == &composite.Signature &&
                    definition->Connections()[0].Source.Node == comp::NoNode &&
                    definition->Connections()[1].Source.Node == 0 &&
                    definition->Connections()[1].Target.Node == 1,
                "Valid named composition");
        first[0] = 'x';
        Require(definition->Nodes()[0].Name == "first", "Owned structural names");
        first[0] = 'f';

        const auto contributionDescriptor =
            contributions::ContributionDescriptor::Create(
                ue::information::ContributionId::Parse("example.operation.native").value(),
                {1, 0, 0}, ue::information::ContributionKindId::Parse("example.native").value())
                .value();
        const auto contribution =
            contributions::ContributionView::Create(contributionDescriptor, operation.View).value();
        const auto binding =
            contributions::ContributionBinding::Create(operation.View, contribution);
        Require(binding && definition->CheckBinding(0, *binding), "Exact explicit binding");
        const auto exactBudget = comp::CompositionDefinition::Create(
            composite.View, nodes, Chain, comp::SCompositionLimits{2, 3, 6, 4096, 0});
        Require(exactBudget && exactBudget->CheckBinding(0, *binding), "Exact structural budgets");

        const SContract equalIdentity{"example.operation", representation};
        const auto equalContribution =
            contributions::ContributionView::Create(contributionDescriptor, equalIdentity.View)
                .value();
        const auto equalBinding =
            contributions::ContributionBinding::Create(equalIdentity.View, equalContribution);
        Require(equalBinding && HasError(definition->CheckBinding(0, *equalBinding),
                                         std::make_error_code(std::errc::operation_not_supported)),
                "Equal identity and representation do not replace exact contract association");
        Require(HasError(definition->CheckBinding(2, *binding),
                         ue::make_error_code(ue::EErrorCode::NotFound)),
                "Unknown binding node");

        const auto otherContribution =
            contributions::ContributionView::Create(contributionDescriptor, other.View).value();
        const auto otherBinding =
            contributions::ContributionBinding::Create(other.View, otherContribution);
        Require(otherBinding && HasError(definition->CheckBinding(0, *otherBinding),
                                         std::make_error_code(std::errc::operation_not_supported)),
                "Wrong exact requested association");

        auto moved = std::move(*definition);
        Require(moved.HasValue() && !definition->HasValue() && !definition->Interface() &&
                    definition->Nodes().empty() && definition->Connections().empty() &&
                    HasError(definition->CheckBinding(0, *binding),
                             ue::make_error_code(ue::EErrorCode::InvalidState)),
                "Moved owner invalidation");

        const auto invalid =
            [&](std::span<const comp::SNodeSpec> n, std::span<const comp::SConnectionSpec> c)
        { return !comp::CompositionDefinition::Create(composite.View, n, c, fixture::Limits); };

        const std::array fanout{comp::SConnectionSpec{Input, FirstIn},
                                comp::SConnectionSpec{Input, SecondIn},
                                comp::SConnectionSpec{FirstOut, Output}};
        Require(!invalid(nodes, fanout), "Read-only fan-out and independent nodes");

        const std::array passthrough{comp::SConnectionSpec{Input, Output}};
        Require(!invalid({}, passthrough), "Explicit pass-through");

        auto links = Chain;
        links[0] = {SecondOut, FirstIn};
        Require(invalid(nodes, links), "Cycle rejected");
        links = Chain;
        links[0] = {FirstOut, FirstIn};
        Require(invalid(nodes, links), "Self-cycle rejected");
        links = Chain;
        links[1] = {FirstOut, FirstIn};
        Require(invalid(nodes, links), "Multiple producers rejected");
        links = Chain;
        links[1].Source.Role = EPortRole::NodeInput;
        Require(invalid(nodes, links), "Wrong direction rejected");
        links = Chain;
        links[1].Target.Port = "missing";
        Require(invalid(nodes, links), "Unknown port rejected");
        links = Chain;
        links[1].Target.Node = "missing";
        Require(invalid(nodes, links), "Unknown node rejected");
        links = Chain;
        links[0].Source.Node = "first";
        Require(invalid(nodes, links), "Invalid outer reference rejected");
        Require(invalid(nodes, std::span{Chain}.first(2)), "Missing required output rejected");
        Require(invalid(nodes, std::span{Chain}.last(2)), "Missing required node input rejected");

        const std::array duplicate{comp::SNodeSpec{"first", operation.View},
                                   comp::SNodeSpec{"first", operation.View}};
        const std::array malformed{comp::SNodeSpec{"FIRST", operation.View}};
        Require(invalid(duplicate, Chain) && invalid(malformed, Chain), "Invalid node names");
        const std::array incompatible{comp::SNodeSpec{"first", operation.View},
                                      comp::SNodeSpec{"second", other.View}};
        Require(invalid(incompatible, Chain),
                "Same metadata and C++ type are not exact association");

        const std::array optionalSource{comp::SNodeSpec{"first", optional.View},
                                        comp::SNodeSpec{"second", operation.View}};
        Require(invalid(optionalSource, Chain), "Optional to required rejected");
        const std::array optionalSink{comp::SNodeSpec{"first", optional.View},
                                      comp::SNodeSpec{"second", optionalInput.View}};
        Require(!invalid(optionalSink, Chain), "Optional to optional accepted");
        const std::array optionalUnconnected{comp::SConnectionSpec{Input, FirstIn},
                                             comp::SConnectionSpec{SecondOut, Output}};
        Require(!invalid(optionalSink, optionalUnconnected), "Optional missing input accepted");

        for (const auto limit :
             {comp::SCompositionLimits{1, 3, 6, 4096, 0},
              comp::SCompositionLimits{2, 2, 6, 4096, 0},
              comp::SCompositionLimits{2, 3, 5, 4096, 0}, comp::SCompositionLimits{2, 3, 6, 1, 0}})
        {
            Require(
                HasError(comp::CompositionDefinition::Create(composite.View, nodes, Chain, limit),
                         std::make_error_code(std::errc::value_too_large)),
                "Explicit structural limit");
        }

        Require(fixture::ValidationCalls == 0, "No content validation or invocation");
    }

    void TestAdditionalStructureRefusals()
    {
        const auto representation = fixture::MakeRepresentation();
        const SContract composite{"example.composite", representation};
        SContract operation{"example.operation", representation};
        const std::array nodes{comp::SNodeSpec{"first", operation.View}};
        const std::array links{comp::SConnectionSpec{Input, FirstIn},
                               comp::SConnectionSpec{FirstOut, Output}};
        const auto tooLarge = std::make_error_code(std::errc::value_too_large);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);
        // Composite contract charges its ID and both port names before nodes.
        auto budget = fixture::Limits;
        budget.MaxIdentifierBytes = composite.Signature.Descriptor().Id().Text().size();
        Require(HasError(comp::CompositionDefinition::Create(composite.View, nodes, links, budget),
                         tooLarge),
                "Individual requirement name consumes identifier budget");
        budget.MaxIdentifierBytes = composite.Signature.Descriptor().Id().Text().size() + 11;
        Require(HasError(comp::CompositionDefinition::Create(composite.View, nodes, links, budget),
                         tooLarge),
                "Node name consumes identifier budget");
        const auto bare = contracts::ContractView::Create(composite.Signature).value();
        Require(HasError(comp::CompositionDefinition::Create(bare, nodes, links, fixture::Limits),
                         std::make_error_code(std::errc::operation_not_supported)),
                "Missing declaration facet refused");
        auto malformed = links;
        malformed[0].Source.Port = "BAD";
        Require(HasError(comp::CompositionDefinition::Create(composite.View, nodes, malformed,
                                                             fixture::Limits),
                         invalid),
                "Malformed port name refused");
        malformed = links;
        malformed[0].Target.Node = "BAD";
        Require(HasError(comp::CompositionDefinition::Create(composite.View, nodes, malformed,
                                                             fixture::Limits),
                         invalid),
                "Malformed node reference refused");
        malformed = links;
        malformed[0].Target.Role = EPortRole::NodeOutput;
        Require(HasError(comp::CompositionDefinition::Create(composite.View, nodes, malformed,
                                                             fixture::Limits),
                         invalid),
                "Wrong target direction refused");
        const auto movedSignature = std::move(operation.Signature);
        Require(movedSignature.HasValue() &&
                    HasError(comp::CompositionDefinition::Create(composite.View, nodes, links,
                                                                 fixture::Limits),
                             ue::make_error_code(ue::EErrorCode::InvalidState)),
                "Invalid borrowed contract refused before graph processing");
        Require(fixture::ValidationCalls == 0, "No content validation on structural refusal");
    }

    void TestDeclarations()
    {
        const auto representation = fixture::MakeRepresentation();
        const SContract pure{"example.pure", representation};
        const SContract child{
            "example.child",
            representation,
            EPresence::Required,
            EPresence::Required,
            {fixture::MakeProperty(EKind::Effect, ERequirement::RequireVerification),
             fixture::MakeProperty(EKind::AuthorityRequirement, ERequirement::RequireEnforcement)}};
        const SContract weak{
            "example.weak",
            representation,
            EPresence::Required,
            EPresence::Required,
            {fixture::MakeProperty(EKind::Effect, ERequirement::RequireSupport),
             fixture::MakeProperty(EKind::AuthorityRequirement, ERequirement::RequireEnforcement)}};
        const SContract strong{
            "example.strong",
            representation,
            EPresence::Required,
            EPresence::Required,
            {fixture::MakeProperty(EKind::Effect, ERequirement::RequireVerificationAndEnforcement),
             fixture::MakeProperty(EKind::AuthorityRequirement, ERequirement::RequireEnforcement)}};
        const SContract incomplete{
            "example.incomplete", representation, EPresence::Required, EPresence::Required, {}, {}};
        const std::array nodes{comp::SNodeSpec{"first", child.View}};
        const std::array links{comp::SConnectionSpec{Input, FirstIn},
                               comp::SConnectionSpec{FirstOut, Output}};
        Require(
            !comp::CompositionDefinition::Create(pure.View, nodes, links, fixture::Limits) &&
                !comp::CompositionDefinition::Create(weak.View, nodes, links, fixture::Limits) &&
                !comp::CompositionDefinition::Create(incomplete.View, nodes, links,
                                                     fixture::Limits),
            "Missing, weaker or incomplete declarations refused");

        const auto valid =
            comp::CompositionDefinition::Create(strong.View, nodes, links, fixture::Limits);
        Require(valid.has_value(), "Conservative declared effect and authority coverage");
        const SContract effectOnly{
            "example.effect_only",
            representation,
            EPresence::Required,
            EPresence::Required,
            {fixture::MakeProperty(EKind::Effect,
                                   ERequirement::RequireVerificationAndEnforcement)}};
        const SContract authorityOnly{
            "example.authority_only",
            representation,
            EPresence::Required,
            EPresence::Required,
            {fixture::MakeProperty(EKind::AuthorityRequirement, ERequirement::RequireEnforcement)}};
        const std::array authorityNodes{comp::SNodeSpec{"first", authorityOnly.View}};
        Require(!comp::CompositionDefinition::Create(effectOnly.View, authorityNodes, links,
                                                     fixture::Limits),
                "Same property identifier with effect kind cannot substitute authority");
        Require(comp::CompositionDefinition::Create(authorityOnly.View, authorityNodes, links,
                                                    fixture::Limits)
                    .has_value(),
                "Exact authority declaration accepted structurally");
        Require(
            !comp::CompositionDefinition::Create(pure.View, authorityNodes, links, fixture::Limits),
            "Missing parent authority declaration refused");
        Require(fixture::ValidationCalls == 0, "Declaration checks never invoke content validator");
        const std::array incompleteNodes{comp::SNodeSpec{"first", incomplete.View}};
        Require(!comp::CompositionDefinition::Create(strong.View, incompleteNodes, links,
                                                     fixture::Limits),
                "Incomplete child declaration refused");

        auto limit = fixture::Limits;
        limit.MaxProperties = 3;
        Require(HasError(comp::CompositionDefinition::Create(strong.View, nodes, links, limit),
                         std::make_error_code(std::errc::value_too_large)),
                "Declaration budget");
    }
} // namespace

int main()
{
    try
    {
        TestStructure();
        TestAdditionalStructureRefusals();
        TestDeclarations();
        std::cout << "Composition contracts: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
