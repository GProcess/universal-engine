#include "DynamicFoundation.hpp"

#include <ue/authority/AuthorityGrant.hpp>
#include <ue/authority/EffectBindings.hpp>
#include <ue/authority/FileReadAccess.hpp>
#include <ue/authority/ProtectedOperation.hpp>
#include <ue/contract/ContractCompatibility.hpp>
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
#include <ue/foundation/Result.hpp>
#include <ue/information/Compatibility.hpp>
#include <ue/information/ConversionChain.hpp>
#include <ue/information/ConversionDescriptor.hpp>
#include <ue/information/ConversionPolicy.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/MutableValueView.hpp>
#include <ue/information/NativeConversion.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>
#include <ue/invocation/Invocation.hpp>
#include <ue/invocation/InvocationEndpoint.hpp>
#include <ue/invocation/InvocationOutputs.hpp>
#include <ue/invocation/ProtectedInvocation.hpp>

#include <array>
#include <chrono>
#include <compare>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <functional>
#include <iostream>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace
{
    using ue::TResult;
    using ue::information::AssessConversionPath;
    using ue::information::CompareRepresentations;
    using ue::information::ConversionDescriptor;
    using ue::information::ConversionId;
    using ue::information::ConvertChain;
    using ue::information::ECompatibility;
    using ue::information::EConversionPreservation;
    using ue::information::EConversionReversibility;
    using ue::information::NativeConversion;
    using ue::information::NativeRepresentation;
    using ue::information::RepresentationDescriptor;
    using ue::information::RepresentationId;
    using ue::information::SConversionPolicy;
    using ue::information::SemanticTypeDescriptor;
    using ue::information::SemanticTypeId;
    using ue::information::SemanticValue;
    using ue::information::SemanticValueView;
    using ue::information::Value;
    using ue::information::ValueView;

    struct SStatistics
    {
        int SourceValidations = 0;
        int TargetValidations = 0;
        int Conversions = 0;
        int Live = 0;
        int Destroyed = 0;
    };

    struct SUnits
    {
        int Count;
        SStatistics* Statistics;
    };

    struct SPairs
    {
        SPairs(int count, SStatistics& statistics) noexcept : Count(count), Statistics(&statistics)
        {
            ++Statistics->Live;
        }

        SPairs(const SPairs&) = delete;
        SPairs(SPairs&&) = delete;
        SPairs& operator=(const SPairs&) = delete;
        SPairs& operator=(SPairs&&) = delete;

        ~SPairs() noexcept
        {
            --Statistics->Live;
            ++Statistics->Destroyed;
        }

        int Count;
        SStatistics* Statistics;
    };

    static_assert(!std::is_copy_constructible_v<SPairs>);
    static_assert(!std::is_move_constructible_v<SPairs>);
    static_assert(!std::is_copy_constructible_v<SemanticValue>);
    static_assert(std::is_nothrow_move_constructible_v<SemanticValue>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Dynamic foundation: " << description << '\n';
        }

        return condition;
    }

    template <typename ResultType> bool HasError(const TResult<ResultType>& result, std::errc error)
    {
        return !result && result.error() == std::make_error_code(error);
    }

    TResult<void> ValidateUnits(const SUnits& value)
    {
        ++value.Statistics->SourceValidations;

        if (value.Count < 0 || value.Count > 100)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<void> ValidatePairs(const SPairs& value)
    {
        ++value.Statistics->TargetValidations;

        if (value.Count < 0 || value.Count > 50)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return {};
    }

    TResult<Value> ConvertUnits(const SUnits& value)
    {
        ++value.Statistics->Conversions;

        if (value.Count % 2 != 0)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        return Value::Make<SPairs>(value.Count / 2, *value.Statistics);
    }

    TResult<Value> ConvertInvalidTarget(const SUnits& value)
    {
        ++value.Statistics->Conversions;

        return Value::Make<SPairs>(51, *value.Statistics);
    }

    RepresentationDescriptor MakeDescriptor(std::string_view semantic, std::string_view name)
    {
        const auto type =
            SemanticTypeDescriptor::Create(SemanticTypeId::Parse(semantic).value(), {1, 0, 0})
                .value();

        return RepresentationDescriptor::Create(RepresentationId::Parse(name).value(), {1, 0, 0},
                                                type)
            .value();
    }

    template <TResult<Value> (&Converter)(const SUnits&)>
    NativeConversion MakeConversion(std::string_view name, const NativeRepresentation& source,
                                    const NativeRepresentation& target)
    {
        return NativeConversion::Create<SUnits, SPairs, Converter>(
                   ConversionDescriptor::Create(
                       ConversionId::Parse(name).value(), {1, 0, 0}, source, target,
                       {EConversionPreservation::Lossless, EConversionReversibility::Reversible})
                       .value())
            .value();
    }

    bool TestExtension(const NativeRepresentation& source, const NativeRepresentation& target)
    {
        using namespace ue::contract;
        using namespace ue::contributions;

        const auto input =
            InformationRequirement::Create("units", source, EInformationPresence::Required).value();

        const auto output =
            InformationRequirement::Create("pairs", target, EInformationPresence::Required).value();

        const auto signature =
            ContractSignature::Create(
                ContractDescriptor::Create(
                    ue::information::ContractId::Parse("qualification.units_to_pairs").value(),
                    {1, 0, 0})
                    .value(),
                {input}, {output})
                .value();

        const auto contract = ContractView::Create(signature).value();

        const auto extension =
            ue::information::ExtensionId::Parse("qualification.native_extension").value();

        const auto contribution =
            ContributionDescriptor::Create(
                ue::information::ContributionId::Parse("qualification.pair_converter").value(),
                {1, 0, 0},
                ue::information::ContributionKindId::Parse("qualification.conversion").value(),
                std::optional{extension})
                .value();

        const auto view = ContributionView::Create(contribution, contract).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(view, EContributionAvailability::Available).has_value(),
                   "External contribution registration failed"))
        {
            return false;
        }

        const auto found = catalog.Find(contribution.Id(), {1, 0, 0});

        return Check(found && &found->Contribution.Descriptor() == &contribution &&
                         found->Contribution.Descriptor().Origin() &&
                         *found->Contribution.Descriptor().Origin() == extension &&
                         found->Contribution.Contract() &&
                         &found->Contribution.Contract()->Signature() == &signature &&
                         signature.Inputs().size() == 1 && signature.Outputs().size() == 1 &&
                         signature.Inputs().front().Representation() == &source &&
                         signature.Outputs().front().Representation() == &target &&
                         found->Availability == EContributionAvailability::Available,
                     "External contribution identity or association changed");
    }

    namespace contracts = ue::contract;
    namespace contributions = ue::contributions;
    namespace invocation = ue::invocation;

    struct SCompositionState
    {
        const NativeRepresentation* Representation;
        const contributions::ContributionDescriptor* Descriptor;
        SStatistics* Statistics;
        mutable int Calls = 0;
        mutable int Admissions = 0;
        bool Allowed = true;
        bool InvalidOutput = false;
    };

    template <bool Add>
    TResult<void> ExecuteComposition(ValueView state, contracts::ArgumentSequenceView inputs,
                                     invocation::InvocationOutputWriter& writer)
    {
        const auto* context = state.TryGet<SCompositionState>();

        if (context == nullptr || inputs.size() != 1 || inputs.front().Name != "pairs")
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        const auto* value = inputs.front().Value.NativeView().TryGet<SPairs>();

        if (value == nullptr || value->Count < 0 || value->Count > 25)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        ++context->Calls;

        const int count =
            context->InvalidOutput ? 51 : (Add ? value->Count + value->Count : value->Count * 2);

        auto output = SemanticValue::Bind(*context->Representation,
                                          Value::Make<SPairs>(count, *context->Statistics));

        if (!output)
        {
            return std::unexpected(output.error());
        }

        return writer.Add("pairs", std::move(*output));
    }

    TResult<void> AdmitComposition(const contributions::ContributionBinding& binding,
                                   const invocation::InvocationEndpoint& endpoint,
                                   contracts::ArgumentSequenceView,
                                   contracts::SArgumentValidationPolicy)
    {
        const auto* context = endpoint.State().TryGet<SCompositionState>();

        if (context == nullptr || !context->Allowed ||
            context->Descriptor != &binding.Contribution().Descriptor() ||
            context->Descriptor != &endpoint.Contribution().Descriptor() ||
            (endpoint.Operation() != ExecuteComposition<true> &&
             endpoint.Operation() != ExecuteComposition<false>))
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        ++context->Admissions;
        return {};
    }

    TResult<std::weak_ordering>
    PreferCompositionVersion(const contributions::SContributionRegistration& first,
                             const contributions::SContributionRegistration& second)
    {
        return std::weak_ordering{first.Contribution.Descriptor().Version().Major <=>
                                  second.Contribution.Descriptor().Version().Major};
    }

    bool CheckCompositionOutput(const invocation::InvocationResult& result,
                                const NativeRepresentation& target)
    {
        const auto* argument = result ? result->Find("pairs") : nullptr;

        const auto* value = argument ? argument->Value.NativeView().TryGet<SPairs>() : nullptr;

        return Check(result && result->Arguments().size() == 1 && argument &&
                         argument->Value.Association() == &target && value && value->Count == 40,
                     "Composition output mismatch");
    }

    bool TestComposition(const NativeRepresentation& source, const NativeRepresentation& target,
                         const NativeConversion& conversion)
    {
        using namespace contributions;
        using namespace invocation;

        const auto pairs = contracts::InformationRequirement::Create(
                               "pairs", target, contracts::EInformationPresence::Required)
                               .value();

        const auto units = contracts::InformationRequirement::Create(
                               "pairs", source, contracts::EInformationPresence::Required)
                               .value();

        const auto descriptor =
            contracts::ContractDescriptor::Create(
                ue::information::ContractId::Parse("qualification.double_pairs").value(), {1, 0, 0})
                .value();

        const auto signature =
            contracts::ContractSignature::Create(descriptor, {pairs}, {pairs}).value();

        const auto declarations = contracts::ContractDeclarations::Create(
                                      signature.Descriptor(), {},
                                      {.Effects = contracts::EDeclarationCoverage::Complete,
                                       .Authority = contracts::EDeclarationCoverage::Complete})
                                      .value();

        const auto contract =
            contracts::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();

        const auto independentSignature = signature;

        const auto independent = contracts::ContractView::Create(independentSignature).value();

        const auto incompatibleSignature =
            contracts::ContractSignature::Create(descriptor, {units}, {pairs}).value();

        const auto incompatible = contracts::ContractView::Create(incompatibleSignature).value();

        const auto id =
            ue::information::ContributionId::Parse("qualification.double_pairs.native").value();

        const auto kind =
            ue::information::ContributionKindId::Parse("qualification.behavior").value();

        const auto origin =
            ue::information::ExtensionId::Parse("qualification.native_extension").value();

        const auto first = ContributionDescriptor::Create(id, {1, 0, 0}, kind, origin).value();

        const auto second = ContributionDescriptor::Create(id, {2, 0, 0}, kind, origin).value();

        const auto firstView = ContributionView::Create(first, contract).value();

        const auto secondView = ContributionView::Create(second, contract).value();

        const auto unknown = contracts::CompareContracts(contract, independent);

        const auto mismatch = contracts::CompareContracts(contract, incompatible);

        if (!Check(unknown && unknown->DirectCompatibility == ECompatibility::Undetermined &&
                       mismatch && mismatch->DirectCompatibility == ECompatibility::Incompatible &&
                       HasError(ContributionBinding::Create(independent, firstView),
                                std::errc::operation_not_supported) &&
                       HasError(ContributionBinding::Create(incompatible, firstView),
                                std::errc::operation_not_supported),
                   "Non-direct contract association was accepted"))
        {
            return false;
        }

        SStatistics statistics;

        SCompositionState firstState{&target, &first, &statistics};
        SCompositionState secondState{&target, &second, &statistics};

        const auto firstEndpoint = InvocationEndpoint::Create(firstView, ExecuteComposition<true>,
                                                              ValueView::Borrow(firstState))
                                       .value();

        const auto secondEndpoint =
            InvocationEndpoint::Create(secondView, ExecuteComposition<false>,
                                       ValueView::Borrow(secondState))
                .value();

        const std::array endpoints{secondEndpoint, firstEndpoint};

        ContributionCatalog catalog;

        if (!Check(catalog.Register(secondView, EContributionAvailability::Available) &&
                       catalog.Register(firstView, EContributionAvailability::Available),
                   "Composition registration failed"))
        {
            return false;
        }

        const auto discovered =
            catalog.Discover({.ContractIdentity = std::cref(signature.Descriptor().Id()),
                              .Availability = EContributionAvailability::Available});

        if (!Check(discovered && discovered->size() == 2, "Composition discovery failed"))
        {
            return false;
        }

        const SResolutionRequirements requirements{.Contract = contract};

        const auto ambiguous = ResolveAutomatic(*discovered, requirements);

        const auto explicitChoice = ResolveExplicit(*discovered, id, first.Version(), requirements);

        const auto automaticChoice =
            ResolveAutomatic(*discovered, requirements, PreferCompositionVersion);

        if (!Check(!ambiguous &&
                       ambiguous.error() == ue::make_error_code(ue::EErrorCode::Ambiguous) &&
                       explicitChoice && &explicitChoice->Contribution.Descriptor() == &first &&
                       automaticChoice && &automaticChoice->Contribution.Descriptor() == &second &&
                       firstState.Calls == 0 && secondState.Calls == 0 &&
                       firstState.Admissions == 0 && secondState.Admissions == 0,
                   "Resolution did not preserve the explicit selection policy"))
        {
            return false;
        }

        const auto firstBinding =
            ContributionBinding::Create(contract, explicitChoice->Contribution).value();

        const auto secondBinding =
            ContributionBinding::Create(contract, automaticChoice->Contribution).value();

        const auto selectedFirst = FindInvocationEndpoint(firstBinding, endpoints).value();

        const auto selectedSecond = FindInvocationEndpoint(secondBinding, endpoints).value();

        SUnits input{40, &statistics};

        const auto raw = SemanticValueView::Bind(source, ValueView::Borrow(input)).value();

        const std::array rawArguments{contracts::SNamedArgument{"pairs", raw}};

        constexpr SInvocationPolicy Policy{.Admit = AdmitComposition,
                                           .Arguments = {.RequireContentValidation = true}};

        const auto unadapted = Invoke(firstBinding, selectedFirst, rawArguments, Policy);

        if (!Check(!unadapted && unadapted.error().Phase == EInvocationPhase::Admission &&
                       unadapted.error().Error == std::errc::invalid_argument &&
                       !unadapted.error().BehaviorCalled() && firstState.Calls == 0 &&
                       firstState.Admissions == 0 && statistics.Conversions == 0,
                   "Implicit adaptation or callback execution occurred"))
        {
            return false;
        }

        const std::array path{std::cref(conversion)};

        auto adapted = ConvertChain(raw, target, path,
                                    {.RequireReversible = true,
                                     .RequireSourceValidation = true,
                                     .RequireTargetValidation = true});

        if (!Check(adapted && statistics.Live == 1 && statistics.Conversions == 1,
                   "Explicit adaptation failed"))
        {
            return false;
        }

        const std::array arguments{contracts::SNamedArgument{"pairs", adapted->AsReadOnly()}};

        const auto wrongEndpoint = Invoke(firstBinding, selectedSecond, arguments, Policy);

        if (!Check(!wrongEndpoint && wrongEndpoint.error().Phase == EInvocationPhase::Admission &&
                       wrongEndpoint.error().Error == std::errc::operation_not_supported &&
                       !wrongEndpoint.error().BehaviorCalled() && firstState.Admissions == 0 &&
                       secondState.Admissions == 0,
                   "Mismatched endpoint was admitted"))
        {
            return false;
        }

        {
            const auto result = Invoke(firstBinding, selectedFirst, arguments, Policy);

            if (!CheckCompositionOutput(result, target) ||
                !Check(statistics.Live == 2, "First output ownership mismatch"))
            {
                return false;
            }
        }

        {
            const auto result = Invoke(secondBinding, selectedSecond, arguments, Policy);

            if (!CheckCompositionOutput(result, target) ||
                !Check(statistics.Live == 2, "Second output ownership mismatch"))
            {
                return false;
            }
        }

        if (!Check(firstState.Calls == 1 && secondState.Calls == 1 && firstState.Admissions == 1 &&
                       secondState.Admissions == 1 && statistics.Live == 1 &&
                       statistics.Destroyed == 2,
                   "Selected implementations or output cleanup mismatch"))
        {
            return false;
        }

        firstState.Allowed = false;

        const auto denied = Invoke(firstBinding, selectedFirst, arguments, Policy);

        firstState.Allowed = true;

        if (!Check(!denied && denied.error().Phase == EInvocationPhase::Admission &&
                       denied.error().Error == std::errc::permission_denied &&
                       !denied.error().BehaviorCalled() && firstState.Calls == 1,
                   "Host admission refusal failed"))
        {
            return false;
        }

        {
            const SPairs invalid{-1, statistics};

            const auto view = SemanticValueView::Bind(target, ValueView::Borrow(invalid)).value();

            const std::array invalidArguments{contracts::SNamedArgument{"pairs", view}};

            const auto rejected = Invoke(firstBinding, selectedFirst, invalidArguments, Policy);

            if (!Check(!rejected && rejected.error().Phase == EInvocationPhase::BeforeExecution &&
                           rejected.error().Error == std::errc::result_out_of_range &&
                           !rejected.error().BehaviorCalled() && firstState.Calls == 1 &&
                           statistics.Live == 2,
                       "Content validation did not reject before execution"))
            {
                return false;
            }
        }

        secondState.InvalidOutput = true;

        const auto invalidOutput = Invoke(secondBinding, selectedSecond, arguments, Policy);

        if (!Check(!invalidOutput &&
                       invalidOutput.error().Phase == EInvocationPhase::AfterExecution &&
                       invalidOutput.error().Error == std::errc::result_out_of_range &&
                       invalidOutput.error().BehaviorCalled() && secondState.Calls == 2 &&
                       statistics.Live == 1 && statistics.Destroyed == 4,
                   "Invalid output escaped or was not destroyed"))
        {
            return false;
        }

        if (!Check(catalog
                       .SetAvailability(second.Id(), second.Version(),
                                        EContributionAvailability::Unavailable)
                       .has_value(),
                   "Availability update failed"))
        {
            return false;
        }

        const auto unavailable =
            ResolveExplicit(catalog.Entries(), id, second.Version(), requirements);

        const auto remaining = ResolveAutomatic(catalog.Entries(), requirements);

        adapted->Reset();

        return Check(HasError(unavailable, std::errc::operation_not_supported) && remaining &&
                         &remaining->Contribution.Descriptor() == &first && firstState.Calls == 1 &&
                         secondState.Calls == 2 && firstState.Admissions == 2 &&
                         secondState.Admissions == 2 && statistics.Conversions == 1 &&
                         statistics.Live == 0 && statistics.Destroyed == 5,
                     "Availability, invocation counts or final cleanup mismatch");
    }

    namespace authority = ue::authority;

    struct SProtectedProbe
    {
        char Byte = '#';
        std::size_t Count = 99;
        unsigned int Calls = 0;
        unsigned int NativeCalls = 0;
    };

    struct SProtectedFile
    {
        authority::FileReadAccess File;
        SProtectedProbe* Probe;
    };

    struct SProtectedComposition
    {
        const NativeRepresentation* Representation;
        const contributions::ContributionDescriptor* Descriptor;
        const authority::ProtectedOperation* Operation;
        SProtectedProbe* Probe;
        SStatistics* Statistics;
        authority::AuthorityRevoker* RevokeBeforeEffect = nullptr;
    };

    TResult<void> CheckCompositionFile(const SProtectedFile& file)
    {
        if (!file.File.IsValid())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    TResult<void> ReadCompositionFile(SProtectedFile& file, const std::span<char>& destination,
                                      std::size_t& count)
    {
        ++file.Probe->NativeCalls;

        const auto read = file.File.Read(destination);

        if (!read)
        {
            return std::unexpected(read.error());
        }

        count = *read;

        return {};
    }

    TResult<void> AdmitProtectedComposition(const contributions::ContributionBinding& binding,
                                            const invocation::ProtectedInvocationEndpoint& endpoint,
                                            contracts::ArgumentSequenceView,
                                            authority::AuthorityScopeView,
                                            contracts::SArgumentValidationPolicy)
    {
        const auto* state = endpoint.State().TryGet<SProtectedComposition>();

        if (state == nullptr || state->Descriptor != &binding.Contribution().Descriptor() ||
            state->Descriptor != &endpoint.Effects().Contribution().Descriptor())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    TResult<void> ExecuteProtectedComposition(ValueView value,
                                              contracts::ArgumentSequenceView inputs,
                                              invocation::ProtectedEffectAccess& access,
                                              invocation::InvocationOutputWriter& writer)
    {
        const auto* state = value.TryGet<SProtectedComposition>();

        if (state == nullptr || inputs.size() != 1 || inputs.front().Name != "pairs")
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        const auto* input = inputs.front().Value.NativeView().TryGet<SPairs>();

        if (input == nullptr || input->Count < 0 || input->Count >= 50)
        {
            return std::unexpected(std::make_error_code(std::errc::result_out_of_range));
        }

        auto& probe = *state->Probe;

        ++probe.Calls;

        if (state->RevokeBeforeEffect != nullptr)
        {
            if (const auto revoked = state->RevokeBeforeEffect->Revoke(); !revoked)
            {
                return revoked;
            }
        }

        const std::span<char> destination{&probe.Byte, 1};

        if (const auto read =
                access.Perform(*state->Operation, ValueView::Borrow(destination),
                               ue::information::MutableValueView::Borrow(probe.Count));
            !read)
        {
            return read;
        }

        if (probe.Count != 1)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        auto output = SemanticValue::Bind(
            *state->Representation, Value::Make<SPairs>(input->Count + 1, *state->Statistics));

        if (!output)
        {
            return std::unexpected(output.error());
        }

        return writer.Add("pairs", std::move(*output));
    }

    bool TestProtectedComposition(const NativeRepresentation& source,
                                  const NativeRepresentation& target,
                                  const NativeConversion& conversion, const char* primaryPath,
                                  const char* secondaryPath)
    {
        using namespace contributions;
        using namespace invocation;

        const auto pairs = contracts::InformationRequirement::Create(
                               "pairs", target, contracts::EInformationPresence::Required)
                               .value();

        const auto signature =
            contracts::ContractSignature::Create(
                contracts::ContractDescriptor::Create(
                    ue::information::ContractId::Parse("qualification.protected_pairs").value(),
                    {1, 0, 0})
                    .value(),
                {pairs}, {pairs})
                .value();

        const auto declarations =
            contracts::ContractDeclarations::Create(
                signature.Descriptor(),
                {contracts::ContractProperty::Create(
                     ue::information::ContractPropertyId::Parse("qualification.effect.read")
                         .value(),
                     contracts::EContractPropertyKind::Effect)
                     .value(),
                 contracts::ContractProperty::Create(
                     ue::information::ContractPropertyId::Parse("qualification.authority.read")
                         .value(),
                     contracts::EContractPropertyKind::AuthorityRequirement)
                     .value()},
                {.Effects = contracts::EDeclarationCoverage::Complete,
                 .Authority = contracts::EDeclarationCoverage::Complete})
                .value();

        const auto contract =
            contracts::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();

        const auto kind =
            ue::information::ContributionKindId::Parse("qualification.behavior").value();

        const auto first =
            ContributionDescriptor::Create(
                ue::information::ContributionId::Parse("qualification.protected.first").value(),
                {1, 0, 0}, kind)
                .value();

        const auto second =
            ContributionDescriptor::Create(
                ue::information::ContributionId::Parse("qualification.protected.second").value(),
                {1, 0, 0}, kind)
                .value();

        const auto firstView = ContributionView::Create(first, contract).value();

        const auto secondView = ContributionView::Create(second, contract).value();

        ContributionCatalog catalog;

        if (!Check(catalog.Register(firstView, EContributionAvailability::Available) &&
                       catalog.Register(secondView, EContributionAvailability::Available),
                   "Protected composition registration failed"))
        {
            return false;
        }

        const auto chosenFirst =
            ResolveExplicit(catalog.Entries(), first.Id(), first.Version(), {contract}).value();

        const auto chosenSecond =
            ResolveExplicit(catalog.Entries(), second.Id(), second.Version(), {contract}).value();

        const auto firstBinding =
            ContributionBinding::Create(contract, chosenFirst.Contribution).value();

        const auto secondBinding =
            ContributionBinding::Create(contract, chosenSecond.Contribution).value();

        SStatistics statistics;
        SProtectedProbe probeA;
        SProtectedProbe probeB;

        auto fileA = authority::GrantFileRead(std::filesystem::path{primaryPath});

        auto fileB = authority::GrantFileRead(std::filesystem::path{secondaryPath});

        if (!Check(fileA && fileB, "Protected fixture acquisition failed"))
        {
            return false;
        }

        const auto& effect = declarations.Properties()[0];
        const auto& requirement = declarations.Properties()[1];

        const auto makeOperation = [&](authority::FileReadAccess file, SProtectedProbe& probe)
        {
            return authority::ProtectedOperation::Create<SProtectedFile, std::span<char>,
                                                         std::size_t, CheckCompositionFile,
                                                         ReadCompositionFile>(
                declarations, effect,
                Value::Make<SProtectedFile>(SProtectedFile{std::move(file), &probe}));
        };

        auto operationA = makeOperation(std::move(*fileA), probeA).value();

        auto operationB = makeOperation(std::move(*fileB), probeB).value();

        auto root =
            authority::SControlledAuthority::Issue(operationA, requirement, {.DelegationDepth = 2})
                .value();

        auto branch =
            authority::SControlledAuthority::Delegate(root.Grant, {.DelegationDepth = 1}).value();

        auto leaf = authority::SControlledAuthority::Delegate(branch.Grant).value();

        auto sibling = authority::SControlledAuthority::Delegate(root.Grant).value();

        auto expired = authority::SControlledAuthority::Delegate(
                           root.Grant, {.ExpiresAt = std::chrono::steady_clock::time_point::min()})
                           .value();

        auto directA = authority::AuthorityGrant::Issue(operationA, requirement).value();

        auto directB = authority::AuthorityGrant::Issue(operationB, requirement).value();

        if (!Check(HasError(authority::SControlledAuthority::Delegate(leaf.Grant),
                            std::errc::permission_denied) &&
                       HasError(authority::SControlledAuthority::Delegate(root.Grant,
                                                                          {.DelegationDepth = 2}),
                                std::errc::permission_denied) &&
                       leaf.Grant.Restrictions()->DelegationDepth == 0 &&
                       !expired.Grant.IsApplicable(operationA, requirement),
                   "Restricted authority did not enforce its limits"))
        {
            return false;
        }

        const std::array requirements{std::cref(requirement)};

        const std::array mappingsA{authority::SEffectBinding{operationA, requirements}};

        const std::array mappingsB{authority::SEffectBinding{operationB, requirements}};

        const auto effectsA = authority::EffectBindings::Create(firstView, mappingsA).value();

        const auto effectsB = authority::EffectBindings::Create(secondView, mappingsB).value();

        SProtectedComposition stateA{&target, &first, &operationA, &probeA, &statistics};

        SProtectedComposition stateB{&target, &second, &operationB, &probeB, &statistics};

        const auto endpointA = ProtectedInvocationEndpoint::Create(
                                   effectsA, ExecuteProtectedComposition, ValueView::Borrow(stateA))
                                   .value();

        const auto endpointB = ProtectedInvocationEndpoint::Create(
                                   effectsB, ExecuteProtectedComposition, ValueView::Borrow(stateB))
                                   .value();

        const std::array leafScope{std::cref(leaf.Grant)};
        const std::array siblingScope{std::cref(sibling.Grant)};
        const std::array expiredScope{std::cref(expired.Grant)};
        const std::array scopeB{std::cref(directB)};

        const std::array alternatives{std::cref(sibling.Grant), std::cref(directA)};

        const std::array bothDirect{std::cref(directA), std::cref(directB)};

        constexpr SProtectedInvocationPolicy Policy{
            .Admit = AdmitProtectedComposition, .Arguments = {.RequireContentValidation = true}};

        SUnits input{40, &statistics};

        const auto raw = SemanticValueView::Bind(source, ValueView::Borrow(input)).value();

        const std::array rawArguments{contracts::SNamedArgument{"pairs", raw}};

        const auto unadapted =
            InvokeProtected(firstBinding, endpointA, rawArguments, leafScope, Policy);

        if (!Check(!unadapted && unadapted.error().Phase == EInvocationPhase::Admission &&
                       unadapted.error().Error == std::errc::invalid_argument &&
                       !unadapted.error().BehaviorCalled() && probeA.Calls == 0 &&
                       probeA.NativeCalls == 0 && statistics.Conversions == 0,
                   "Protected invocation accepted unadapted input"))
        {
            return false;
        }

        const std::array path{std::cref(conversion)};

        auto adapted = ConvertChain(raw, target, path,
                                    {.RequireReversible = true,
                                     .RequireSourceValidation = true,
                                     .RequireTargetValidation = true});

        if (!Check(adapted && statistics.Live == 1 && statistics.Conversions == 1,
                   "Protected input adaptation failed"))
        {
            return false;
        }

        const std::array arguments{contracts::SNamedArgument{"pairs", adapted->AsReadOnly()}};

        const auto reject =
            [&](authority::AuthorityScopeView scope, EInvocationPhase phase, std::errc error)
        {
            probeA.Byte = '#';
            probeA.Count = 99;

            const auto calls = probeA.Calls;
            const auto nativeCalls = probeA.NativeCalls;
            const auto destroyed = statistics.Destroyed;

            const auto result = InvokeProtected(firstBinding, endpointA, arguments, scope, Policy);

            return Check(
                !result && result.error().Phase == phase && result.error().Error == error &&
                    result.error().BehaviorCalled() == (phase == EInvocationPhase::Execution) &&
                    probeA.Calls == calls + (phase == EInvocationPhase::Execution ? 1U : 0U) &&
                    probeA.NativeCalls == nativeCalls && probeA.Byte == '#' && probeA.Count == 99 &&
                    statistics.Live == 1 && statistics.Destroyed == destroyed,
                "Protected refusal changed resource or output state");
        };

        const auto read =
            [&](const ContributionBinding& binding, const ProtectedInvocationEndpoint& endpoint,
                authority::AuthorityScopeView scope, SProtectedProbe& probe, char expectedByte)
        {
            probe.Byte = '#';
            probe.Count = 99;

            const auto calls = probe.Calls;
            const auto nativeCalls = probe.NativeCalls;

            const auto result = InvokeProtected(binding, endpoint, arguments, scope, Policy);

            const auto* argument = result ? result->Find("pairs") : nullptr;

            const auto* output = argument ? argument->Value.NativeView().TryGet<SPairs>() : nullptr;

            return Check(result && result->Arguments().size() == 1 && argument &&
                             argument->Value.Association() == &target && output &&
                             output->Count == 21 && probe.Byte == expectedByte &&
                             probe.Count == 1 && probe.Calls == calls + 1 &&
                             probe.NativeCalls == nativeCalls + 1 && statistics.Live == 2,
                         "Protected effect or validated output mismatch");
        };

        using enum EInvocationPhase;

        if (!reject({}, Admission, std::errc::permission_denied) ||
            !reject(scopeB, Admission, std::errc::permission_denied) ||
            !reject(expiredScope, Admission, std::errc::permission_denied) ||
            !read(firstBinding, endpointA, leafScope, probeA, 'U'))
        {
            return false;
        }

        if (!Check(branch.Revoker.Revoke().has_value(), "Branch revocation failed") ||
            !reject(leafScope, Admission, std::errc::permission_denied) ||
            !read(firstBinding, endpointA, siblingScope, probeA, 'n'))
        {
            return false;
        }

        stateA.RevokeBeforeEffect = &root.Revoker;

        const bool deniedAtUse = reject(siblingScope, Execution, std::errc::permission_denied);

        stateA.RevokeBeforeEffect = nullptr;

        if (!deniedAtUse || !reject(siblingScope, Admission, std::errc::permission_denied) ||
            !read(firstBinding, endpointA, alternatives, probeA, 'i'))
        {
            return false;
        }

        stateA.Operation = &operationB;

        const bool foreignDenied =
            reject(bothDirect, Execution, std::errc::operation_not_supported);

        stateA.Operation = &operationA;

        if (!foreignDenied ||
            !Check(probeB.NativeCalls == 0 && probeB.Calls == 0,
                   "Foreign effect reached its native operation") ||
            !read(secondBinding, endpointB, scopeB, probeB, 'R'))
        {
            return false;
        }

        adapted->Reset();

        return Check(probeA.Calls == 5 && probeA.NativeCalls == 3 && probeB.Calls == 1 &&
                         probeB.NativeCalls == 1 && statistics.Conversions == 1 &&
                         statistics.Live == 0 && statistics.Destroyed == 5,
                     "Protected composition final counters mismatch");
    }
} // namespace

namespace sdk_example
{
    bool RunDynamicFoundation(const char* primaryPath, const char* secondaryPath,
                              bool reportLayouts)
    {
        const auto source = NativeRepresentation::CreateValidated<SUnits, ValidateUnits>(
                                MakeDescriptor("qualification.quantity", "qualification.units"))
                                .value();

        const auto target = NativeRepresentation::CreateValidated<SPairs, ValidatePairs>(
                                MakeDescriptor("qualification.quantity", "qualification.pairs"))
                                .value();

        const auto independent = source;

        const auto unrelated =
            NativeRepresentation::CreateValidated<SUnits, ValidateUnits>(
                MakeDescriptor("qualification.unrelated", "qualification.unrelated.units"))
                .value();

        const auto conversion =
            MakeConversion<ConvertUnits>("qualification.units_to_pairs", source, target);

        const auto invalidConversion =
            MakeConversion<ConvertInvalidTarget>("qualification.invalid_target", source, target);

        constexpr SConversionPolicy Policy{.RequireReversible = true,
                                           .RequireSourceValidation = true,
                                           .RequireTargetValidation = true};

        SStatistics statistics;
        SUnits input{40, &statistics};
        const int wrongNative = 40;

        const auto view = SemanticValueView::Bind(source, ValueView::Borrow(input)).value();

        const auto otherView =
            SemanticValueView::Bind(independent, ValueView::Borrow(input)).value();

        const auto unrelatedView =
            SemanticValueView::Bind(unrelated, ValueView::Borrow(input)).value();

        const auto wrong = SemanticValueView::Bind(source, ValueView::Borrow(wrongNative));

        const auto direct = CompareRepresentations(source, target);
        const auto sameMetadata = CompareRepresentations(source, independent);
        const auto differentSemantic = CompareRepresentations(source, unrelated);

        const std::array path{std::cref(conversion)};

        const auto assessment = AssessConversionPath(source, target, path, Policy);

        if (!Check(HasError(wrong, std::errc::invalid_argument) && direct &&
                       direct->SemanticIdentityMatches &&
                       direct->DirectCompatibility == ECompatibility::Incompatible &&
                       sameMetadata && sameMetadata->HasMatchingMetadata() &&
                       !sameMetadata->SameAssociation &&
                       sameMetadata->DirectCompatibility == ECompatibility::Undetermined &&
                       differentSemantic && !differentSemantic->SemanticIdentityMatches &&
                       differentSemantic->NativeCompatibility == ECompatibility::Compatible &&
                       differentSemantic->DirectCompatibility == ECompatibility::Undetermined &&
                       assessment && *assessment == ECompatibility::Adaptable,
                   "Representation identity or compatibility mismatch"))
        {
            return false;
        }

        const auto wrongAssociation = ConvertChain(otherView, target, path, Policy);

        const auto wrongSemantic = ConvertChain(unrelatedView, target, path, Policy);

        if (!Check(HasError(wrongAssociation, std::errc::invalid_argument) &&
                       HasError(wrongSemantic, std::errc::invalid_argument) &&
                       statistics.SourceValidations == 0 && statistics.TargetValidations == 0 &&
                       statistics.Conversions == 0 && statistics.Live == 0 &&
                       statistics.Destroyed == 0,
                   "Structural rejection or assessment executed a callback"))
        {
            return false;
        }

        auto converted = ConvertChain(view, target, path, Policy);

        if (!Check(converted.has_value(), "Explicit conversion failed"))
        {
            return false;
        }

        const auto* value = converted->AsReadOnly().NativeView().TryGet<SPairs>();

        if (!Check(converted->Association() == &target && value && value->Count == 20 &&
                       !converted->CanClone() && statistics.SourceValidations == 1 &&
                       statistics.TargetValidations == 1 && statistics.Conversions == 1 &&
                       statistics.Live == 1 && statistics.Destroyed == 0,
                   "Converted value, association or ownership mismatch"))
        {
            return false;
        }

        const auto clone = converted->Clone();
        auto owner = std::move(*converted);

        if (!Check(HasError(clone, std::errc::operation_not_supported) && !converted->HasValue() &&
                       owner.AsReadOnly().NativeView().TryGet<SPairs>() == value &&
                       statistics.Live == 1 && statistics.Destroyed == 0,
                   "Noncopyable payload transfer failed"))
        {
            return false;
        }

        owner.Reset();

        if (!Check(!owner.HasValue() && statistics.Live == 0 && statistics.Destroyed == 1,
                   "Owned payload was not destroyed exactly once"))
        {
            return false;
        }

        input.Count = -1;

        const auto invalidSource = ConvertChain(view, target, path, Policy);

        if (!Check(HasError(invalidSource, std::errc::result_out_of_range) &&
                       statistics.SourceValidations == 2 && statistics.Conversions == 1 &&
                       statistics.TargetValidations == 1 && statistics.Destroyed == 1,
                   "Invalid source reached the converter"))
        {
            return false;
        }

        input.Count = 3;

        const auto indivisible = ConvertChain(view, target, path, Policy);

        if (!Check(HasError(indivisible, std::errc::result_out_of_range) &&
                       statistics.SourceValidations == 3 && statistics.Conversions == 2 &&
                       statistics.TargetValidations == 1 && statistics.Live == 0 &&
                       statistics.Destroyed == 1,
                   "Inexact conversion was accepted or produced a target"))
        {
            return false;
        }

        input.Count = 40;

        const auto invalidTarget = invalidConversion.Convert(view, Policy);

        if (!Check(HasError(invalidTarget, std::errc::result_out_of_range) &&
                       statistics.SourceValidations == 4 && statistics.Conversions == 3 &&
                       statistics.TargetValidations == 2 && statistics.Live == 0 &&
                       statistics.Destroyed == 2 && input.Count == 40,
                   "Invalid target was not rejected and destroyed"))
        {
            return false;
        }

        if (!TestExtension(source, target))
        {
            return false;
        }

        if (!TestComposition(source, target, conversion))
        {
            return false;
        }

        if (!TestProtectedComposition(source, target, conversion, primaryPath, secondaryPath))
        {
            return false;
        }

        if (reportLayouts)
        {
            std::cout << "Layout: SUnits " << sizeof(SUnits) << '/' << alignof(SUnits)
                      << ", SPairs " << sizeof(SPairs) << '/' << alignof(SPairs) << ", SStatistics "
                      << sizeof(SStatistics) << '/' << alignof(SStatistics) << ", SemanticValue "
                      << sizeof(SemanticValue) << '/' << alignof(SemanticValue) << '\n';
        }

        return true;
    }
} // namespace sdk_example
