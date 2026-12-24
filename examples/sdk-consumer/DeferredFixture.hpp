#pragma once

#include "DeferredProvider.hpp"
#include "PointFixture.hpp"

#include <condition_variable>
#include <mutex>

namespace ue::examples::deferred
{
    namespace ext = ue::extension;
    namespace seq = ue::examples::sequence;
    namespace ex = ue::execution;

    enum class ETargetMode
    {
        Normal,
        Fail,
        Throw,
        Stop,
        WaitDeadline,
        Reenter
    };

    struct STargetState
    {
        const information::NativeRepresentation* Representation;
        mutable unsigned int Calls = 0;
        mutable std::thread::id Thread{};
        ETargetMode Mode = ETargetMode::Normal;
        std::stop_source* Stop = nullptr;
        ex::OptionalDeadline Deadline{};
        ext::PointCatalog* Catalog = nullptr;
        const ext::PointHandle* Point = nullptr;
        mutable bool ReentryRefused = false;
    };

    TResult<void> TargetOperation(information::ValueView state,
                                  contract::ArgumentSequenceView inputs,
                                  invocation::InvocationOutputWriter& writer);

    inline information::NativeRepresentation SubmissionRepresentation()
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.deferred.submission").value(),
                {1, 0, 0})
                .value();
        return information::NativeRepresentation::Create<ext::DeferredSubmission>(
                   information::RepresentationDescriptor::Create(
                       information::RepresentationId::Parse("example.deferred.submission.native")
                           .value(),
                       {1, 0, 0}, semantic)
                       .value())
            .value();
    }

    struct SFixture
    {
        information::NativeRepresentation Representation = seq::fixture::MakeRepresentation();
        information::NativeRepresentation Submission = SubmissionRepresentation();
        contract::ContractSignature ExecutorSignature =
            contract::ContractSignature::Create(
                contract::ContractDescriptor::Create(
                    information::ContractId::Parse(ext::DeferredContractIdentity).value(),
                    ext::DeferredContractVersion)
                    .value(),
                {contract::InformationRequirement::Create("submission", std::cref(Submission),
                                                          contract::EInformationPresence::Required)
                     .value()},
                {})
                .value();
        contract::ContractDeclarations ExecutorDeclarations =
            contract::ContractDeclarations::Create(ExecutorSignature.Descriptor(), {},
                                                   seq::fixture::Complete)
                .value();
        contract::ContractView ExecutorView =
            contract::ContractView::Create(ExecutorSignature,
                                           {.Declarations = std::cref(ExecutorDeclarations)})
                .value();
        contributions::ContributionDescriptor Provider =
            MakeDescriptor("example.deferred.provider");
        contributions::ContributionView ProviderView =
            contributions::ContributionView::Create(Provider, ExecutorView).value();
        contributions::ContributionBinding ProviderBinding =
            contributions::ContributionBinding::Create(ExecutorView, ProviderView).value();
        SProviderState ProviderState;
        invocation::InvocationEndpoint ProviderEndpoint =
            invocation::InvocationEndpoint::Create(ProviderView, SubmitDeferred,
                                                   information::ValueView::Borrow(ProviderState))
                .value();
        seq::fixture::SContract TargetContract;
        contributions::ContributionDescriptor Target = MakeDescriptor("example.deferred.target");
        contributions::ContributionView TargetView =
            contributions::ContributionView::Create(Target, TargetContract.View).value();
        contributions::ContributionBinding TargetBinding =
            contributions::ContributionBinding::Create(TargetContract.View, TargetView).value();
        STargetState TargetState{.Representation = &Representation};
        invocation::InvocationEndpoint TargetEndpoint =
            invocation::InvocationEndpoint::Create(TargetView, TargetOperation,
                                                   information::ValueView::Borrow(TargetState))
                .value();
        seq::SOperation Wrong{"example.deferred.wrong", TargetContract, Representation, false};
        ext::SPointDefinition Definition{
            information::ExtensionPointId::Parse("example.execution.deferred").value(),
            {1, 0, 0},
            ProviderView,
            ExecutorView};
        ext::SPointDefinition OtherDefinition{
            information::ExtensionPointId::Parse("example.execution.other").value(),
            {1, 0, 0},
            ProviderView,
            ExecutorView};
        ext::PointCatalog Catalog{{2, 2}};
        ext::PointHandle Point =
            Catalog.RegisterPoint(std::cref(Definition), points::Allow).value();
        ext::PointHandle Other =
            Catalog.RegisterPoint(std::cref(OtherDefinition), points::Allow).value();
        ext::PointBinding Selected = Register();
        int Input = 20;
        std::array<contract::SNamedArgument, 1> Inputs{contract::SNamedArgument{
            "input", information::SemanticValueView::Bind(Representation,
                                                          information::ValueView::Borrow(Input))
                         .value()}};
        bool ProviderActive = true;
        bool ProviderRenew = true;
        bool TargetActive = true;

        explicit SFixture(std::vector<contract::ContractProperty> properties = {})
            : TargetContract("example.deferred.target", Representation,
                             contract::EInformationPresence::Required,
                             contract::EInformationPresence::Required, std::move(properties))
        {
        }

        static contributions::ContributionDescriptor MakeDescriptor(std::string_view id)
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

        static bool AuthorizeProvider(ext::EDeferredAdmissionStage stage,
                                      contributions::ContributionView provider,
                                      const contributions::ContributionBinding& target,
                                      void* context) noexcept
        {
            const auto& f = *static_cast<SFixture*>(context);
            return &provider.Descriptor() == &f.Provider &&
                   &target.Contribution().Descriptor() == &f.Target && f.ProviderActive &&
                   (stage == ext::EDeferredAdmissionStage::Submit || f.ProviderRenew);
        }

        static bool AuthorizeTarget(const contributions::ContributionBinding& target,
                                    const invocation::InvocationEndpoint& endpoint,
                                    void* context) noexcept
        {
            const auto& f = *static_cast<SFixture*>(context);
            return f.TargetActive && &target.Contribution().Descriptor() == &f.Target &&
                   &endpoint == &f.TargetEndpoint;
        }

        ext::SDeferredPolicies Policies() noexcept
        {
            return {points::Allow,
                    {.Admit = seq::AdmitNode},
                    {.Admit = seq::AdmitNode},
                    &AuthorizeProvider,
                    &AuthorizeTarget,
                    this,
                    ext::EDeferredTarget::TrustedPureNative};
        }

        ext::DeferredResult Execute(ext::SDeferredControl control = {},
                                    ext::SDeferredLimits limits = {1, 1})
        {
            return ext::ExtensionExecution::Execute(Catalog, Point, Selected, ProviderEndpoint,
                                                    TargetBinding, TargetEndpoint, Inputs,
                                                    Policies(), limits, control);
        }
    };
} // namespace ue::examples::deferred
