#pragma once

#include "BoundedRequest.hpp"
#include "CompositionPlan.hpp"

#include <variant>

namespace ue::host
{
    // All association text is owned by the parsed document. Reacquire views
    // after moving it; no view may outlive the immutable owner.
    struct SBoundedAssociation
    {
        std::string Semantic;
        SVersion SemanticVersion;
        interop::ERepresentation Representation = interop::ERepresentation::Bytes;
        SVersion RepresentationVersion;

        [[nodiscard]] interop::SExpectedValue View() const& noexcept
        {
            return {Semantic, SemanticVersion, Representation, RepresentationVersion};
        }

        interop::SExpectedValue View() const&& = delete;
    };

    struct SBoundedOfferSelection
    {
        EBoundedRoute Route = EBoundedRoute::Native;
        SPlanOffer Offer;
    };

    struct SBoundedAdapterSelection
    {
        std::string Id;
        SVersion Version;
        SBoundedAssociation Source;
        SBoundedAssociation Target;

        [[nodiscard]] interop::SAdapterSelection View() const& noexcept
        {
            return {Id, Version, Source.View(), Target.View()};
        }

        interop::SAdapterSelection View() const&& = delete;
    };

    struct SBoundedNode
    {
        std::string Name;
        std::optional<SBoundedOfferSelection> Offer;
        std::optional<SBoundedAdapterSelection> Adapter;
        std::string Definition;
    };

    struct SBoundedDefinition
    {
        std::string Name;
        std::vector<SBoundedNode> Nodes;
    };

    struct SBoundedSite
    {
        std::size_t Definition;
        std::size_t Node;
    };

    // The parser verifies named edges and expands reusable definitions in
    // sequence order. Sites contain indices, never pointers into owned data.
    struct SBoundedPlan
    {
        PlanId Id;
        SVersion Version;
        std::string Entry;
        std::vector<SBoundedDefinition> Definitions;
        std::vector<SBoundedSite> Sites;
    };

    [[nodiscard]] TResult<SBoundedPlan> ParseBoundedPlan(std::string_view bytes) noexcept;

    using ValidationPlan = std::variant<SCompositionPlan, SBoundedPlan>;

    // Once a syntactically valid root selects schema 2, preserve that
    // selection even when its bounded grammar is subsequently refused.
    [[nodiscard]] TResult<ValidationPlan> ParseValidationPlan(std::string_view bytes,
                                                              bool& bounded) noexcept;
} // namespace ue::host
