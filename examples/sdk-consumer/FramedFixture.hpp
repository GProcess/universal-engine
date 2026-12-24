#pragma once

#include "FramedCodec.hpp"
#include "PointFixture.hpp"

namespace ue::examples::framed
{
    namespace ext = ue::extension;
    namespace seq = ue::examples::sequence;
    using Bytes = ext::InteractionBytes;

    struct SParticipantState
    {
        const information::NativeRepresentation* Representation;
        mutable unsigned int Calls = 0;
        bool Reverse = false;
        bool Fail = false;
        ext::PointCatalog* Catalog = nullptr;
        const ext::PointHandle* Point = nullptr;
        mutable bool ReentryRefused = false;
    };

    TResult<void> Participant(information::ValueView state, contract::ArgumentSequenceView inputs,
                              invocation::InvocationOutputWriter& writer);

    template <typename T>
    information::NativeRepresentation Representation(std::string_view name, std::string_view native)
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse(name).value(), ext::InteractionVersion)
                .value();
        return information::NativeRepresentation::Create<T>(
                   information::RepresentationDescriptor::Create(
                       information::RepresentationId::Parse(native).value(),
                       ext::InteractionVersion, semantic)
                       .value())
            .value();
    }

    struct SFixture
    {
        information::NativeRepresentation Payload =
            Representation<Bytes>("ue.interaction.payload", "ue.interaction.payload.native");
        information::NativeRepresentation Request = Representation<ext::SFrameRequest>(
            "ue.interaction.codec_request", "ue.interaction.codec_request.native");
        information::NativeRepresentation Result = Representation<Bytes>(
            "ue.interaction.codec_result", "ue.interaction.codec_result.native");
        contract::ContractSignature Signature =
            contract::ContractSignature::Create(
                contract::ContractDescriptor::Create(
                    information::ContractId::Parse(ext::InteractionContractIdentity).value(),
                    ext::InteractionVersion)
                    .value(),
                {contract::InformationRequirement::Create("frame", std::cref(Request),
                                                          contract::EInformationPresence::Required)
                     .value()},
                {contract::InformationRequirement::Create("bytes", std::cref(Result),
                                                          contract::EInformationPresence::Required)
                     .value()})
                .value();
        contract::ContractDeclarations Declarations =
            contract::ContractDeclarations::Create(Signature.Descriptor(), {},
                                                   seq::fixture::Complete)
                .value();
        contract::ContractView View =
            contract::ContractView::Create(Signature, {.Declarations = std::cref(Declarations)})
                .value();
        contributions::ContributionDescriptor Provider = Descriptor("example.frame.codec");
        contributions::ContributionView ProviderView =
            contributions::ContributionView::Create(Provider, View).value();
        contributions::ContributionBinding ProviderBinding =
            contributions::ContributionBinding::Create(View, ProviderView).value();
        SCodecState CodecState{&Result};
        invocation::InvocationEndpoint CodecEndpoint =
            invocation::InvocationEndpoint::Create(ProviderView, Codec,
                                                   information::ValueView::Borrow(CodecState))
                .value();
        seq::fixture::SContract ParticipantContract;
        contributions::ContributionDescriptor First = Descriptor("example.frame.initiator");
        contributions::ContributionView FirstView =
            contributions::ContributionView::Create(First, ParticipantContract.View).value();
        contributions::ContributionBinding FirstBinding =
            contributions::ContributionBinding::Create(ParticipantContract.View, FirstView).value();
        SParticipantState FirstState{&Payload};
        invocation::InvocationEndpoint FirstEndpoint =
            invocation::InvocationEndpoint::Create(FirstView, Participant,
                                                   information::ValueView::Borrow(FirstState))
                .value();
        contributions::ContributionDescriptor Second = Descriptor("example.frame.responder");
        contributions::ContributionView SecondView =
            contributions::ContributionView::Create(Second, ParticipantContract.View).value();
        contributions::ContributionBinding SecondBinding =
            contributions::ContributionBinding::Create(ParticipantContract.View, SecondView)
                .value();
        SParticipantState SecondState{.Representation = &Payload, .Reverse = true};
        invocation::InvocationEndpoint SecondEndpoint =
            invocation::InvocationEndpoint::Create(SecondView, Participant,
                                                   information::ValueView::Borrow(SecondState))
                .value();
        ext::SPointDefinition Definition{
            information::ExtensionPointId::Parse("example.frame.point").value(),
            {1, 0, 0},
            ProviderView,
            View};
        ext::SPointDefinition OtherDefinition{
            information::ExtensionPointId::Parse("example.frame.other").value(),
            {1, 0, 0},
            ProviderView,
            View};
        ext::PointCatalog Catalog{{2, 2}};
        ext::PointHandle Point =
            Catalog.RegisterPoint(std::cref(Definition), points::Allow).value();
        ext::PointHandle Other =
            Catalog.RegisterPoint(std::cref(OtherDefinition), points::Allow).value();
        ext::PointBinding Selected = Register();
        Bytes Input{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
        bool Active = true;
        bool ResponderAllowed = true;
        bool DenyAfterTransfer = false;
        std::stop_source* Stop = nullptr;

        explicit SFixture(std::vector<contract::ContractProperty> properties = {})
            : ParticipantContract("example.frame.payload", Payload,
                                  contract::EInformationPresence::Required,
                                  contract::EInformationPresence::Required, std::move(properties))
        {
        }

        static contributions::ContributionDescriptor Descriptor(std::string_view id)
        {
            return contributions::ContributionDescriptor::Create(
                       information::ContributionId::Parse(id).value(), {1, 0, 0},
                       information::ContributionKindId::Parse("example.native").value())
                .value();
        }

        ext::PointBinding Register()
        {
            Catalog
                .Associate(Point, ProviderView, contributions::EContributionAvailability::Available,
                           points::Allow)
                .value();
            return Catalog.ResolveAutomatic(Point).value();
        }

        static bool Authorize(ext::EInteractionRole role,
                              const contributions::ContributionBinding& binding,
                              const invocation::InvocationEndpoint& endpoint,
                              std::uint64_t correlation, void* context) noexcept
        {
            const auto& f = *static_cast<SFixture*>(context);
            if (correlation != 42 || !f.Active)
                return false;
            switch (role)
            {
            case ext::EInteractionRole::Codec:
                return &binding.Contribution().Descriptor() == &f.Provider &&
                       &endpoint == &f.CodecEndpoint;
            case ext::EInteractionRole::Initiator:
                return &binding.Contribution().Descriptor() == &f.First &&
                       &endpoint == &f.FirstEndpoint;
            case ext::EInteractionRole::Responder:
                return f.ResponderAllowed && &binding.Contribution().Descriptor() == &f.Second &&
                       &endpoint == &f.SecondEndpoint;
            }
            return false;
        }

        static void Observe(ext::EFrameDirection direction, const ext::SFrameProgress& progress,
                            void* context) noexcept
        {
            auto& f = *static_cast<SFixture*>(context);
            if (direction == ext::EFrameDirection::Request && progress.Accepted != 0)
            {
                if (f.Stop)
                    f.Stop->request_stop();
                if (f.DenyAfterTransfer)
                    f.ResponderAllowed = false;
            }
        }

        ext::SInteractionPolicies Policies() noexcept
        {
            return {points::Allow,
                    {.Admit = seq::AdmitNode},
                    {.Admit = seq::AdmitNode},
                    {.Admit = seq::AdmitNode},
                    Authorize,
                    Observe,
                    this,
                    ext::EInteractionProfile::TrustedPureNative};
        }

        ext::InteractionResult Exchange(ext::SInteractionLimits limits = {64, 3, 1},
                                        ext::SInteractionControl control = {})
        {
            return ext::ExtensionInteraction::Exchange(
                Catalog, Point, Selected, CodecEndpoint, {FirstBinding, FirstEndpoint},
                {SecondBinding, SecondEndpoint}, Input, 42, limits, Policies(), control);
        }
    };
} // namespace ue::examples::framed
