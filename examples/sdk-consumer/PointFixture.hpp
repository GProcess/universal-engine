#pragma once

#include "SequenceFixture.hpp"

#include <ue/extension/ExtensionPoints.hpp>

#include <array>

namespace ue::examples::points
{
    namespace ext = ue::extension;
    namespace seq = ue::examples::sequence;
    using contributions::EContributionAvailability;

    inline TResult<void> Allow(ext::EPointAction, const ext::SPointDefinition&,
                               const contributions::SContributionRegistration*)
    {
        return {};
    }

    inline TResult<void> Deny(ext::EPointAction, const ext::SPointDefinition&,
                              const contributions::SContributionRegistration*)
    {
        return std::unexpected(std::make_error_code(std::errc::permission_denied));
    }

    struct SFixture
    {
        information::NativeRepresentation Representation = seq::fixture::MakeRepresentation();
        seq::fixture::SContract Contract{"example.point.contract", Representation};
        seq::fixture::SContract OtherContract{"example.point.other", Representation};
        seq::SOperation Owner{"example.point.owner", Contract, Representation, false};
        seq::SOperation First{"example.point.first", Contract, Representation, false};
        seq::SOperation Second{"example.point.second", Contract, Representation, true};
        seq::SOperation Other{"example.point.other", OtherContract, Representation, false};
        ext::SPointDefinition Point{
            information::ExtensionPointId::Parse("example.extension.arithmetic").value(),
            {1, 0, 0},
            Owner.Contribution,
            Contract.View};
        ext::SPointDefinition Another{
            information::ExtensionPointId::Parse("example.extension.alternative").value(),
            {1, 0, 0},
            Owner.Contribution,
            Contract.View};
        int InputValue = 20;
        std::array<contract::SNamedArgument, 1> Inputs{contract::SNamedArgument{
            "input", information::SemanticValueView::Bind(
                         Representation, information::ValueView::Borrow(InputValue))
                         .value()}};
        static constexpr invocation::SInvocationPolicy InvocationPolicy{.Admit = seq::AdmitNode};
    };

    struct SPrepared
    {
        SFixture Fixture;
        ext::PointCatalog Catalog{{2, 4}};
        ext::PointHandle Point = Catalog.RegisterPoint(std::cref(Fixture.Point), Allow).value();

        SPrepared()
        {
            Catalog
                .Associate(Point, Fixture.First.Contribution, EContributionAvailability::Available,
                           Allow)
                .value();
        }
    };
} // namespace ue::examples::points
