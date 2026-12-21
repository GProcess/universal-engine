#include <ue/contributions/ContributionResolution.hpp>
#include <ue/extension/NativePublication.hpp>

#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <latch>
#include <limits>
#include <source_location>
#include <string>
#include <thread>

#if defined(UE_NATIVE_PUBLICATION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#elif defined(UE_NATIVE_PUBLICATION_BENCHMARK)
#include <chrono>
#endif

namespace
{
    using namespace ue;
    using namespace ue::extension;
    using namespace ue::contract;
    using namespace ue::information;
    using namespace ue::contributions;
    using namespace ue::invocation;
    namespace native = ue::extension::detail;

    static_assert(!std::is_copy_constructible_v<NativePublication>);
    static_assert(!std::is_move_constructible_v<NativePublication>);
    static_assert(offsetof(ue_contribution_description, id) == 32);

    template <typename Condition>
    void Check(const Condition& condition,
               const std::source_location location = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Native publication check failed at line " << location.line() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> value)
    {
        Check(value);
        return std::move(*value);
    }

    ETrustDecision Approve(const ExtensionMetadata&, const SHostEvidence&, void*) noexcept
    {
        return ETrustDecision::Approved;
    }

    bool Environment(ENativeEnvironmentStage, const ExtensionMetadata&,
                     const std::filesystem::path&, void*) noexcept
    {
        return true;
    }

    bool Authorize(const ExtensionMetadata&, void*) noexcept
    {
        return true;
    }

    TResult<void> Admit(const ContributionBinding&, const InvocationEndpoint&, ArgumentSequenceView,
                        SArgumentValidationPolicy)
    {
        return {};
    }

    TResult<void> AdmitProtected(const ContributionBinding&, const ProtectedInvocationEndpoint&,
                                 ArgumentSequenceView, authority::AuthorityScopeView,
                                 SArgumentValidationPolicy)
    {
        return {};
    }

    constexpr STrustPolicy Trust{&Approve, nullptr};
    constexpr SNativeEnvironmentPolicy NativeEnvironment{&Environment, nullptr};
    constexpr SActivationPolicy Policy{&Authorize, nullptr};
    constexpr SInvocationPolicy InvokePolicy{&Admit, nullptr, {true}};
    constexpr SProtectedInvocationPolicy ProtectedPolicy{&AdmitProtected, nullptr, {true}};

    ExtensionMetadata Metadata(std::string_view id, std::string_view digest,
                               std::span<const SDependencyDeclaration> dependencies = {})
    {
        constexpr std::array versions{ue::abi::AbiV1};
        return Take(ExtensionMetadata::Create(2, id, {1, 0, 0}, versions, digest, dependencies));
    }

    SHostEvidence Evidence(const ExtensionMetadata& metadata)
    {
        return {&metadata, metadata.DeclaredSha256()};
    }

    TrustAssessment Assess(const ExtensionMetadata& metadata)
    {
        return TrustAssessment::Evaluate(Take(metadata.Clone()), Evidence(metadata), Trust);
    }

    std::size_t Load(ActivationCoordinator& coordinator, const std::filesystem::path& path,
                     const ExtensionMetadata& metadata)
    {
        auto prepared = Take(coordinator.PrepareNext(path, NativeEnvironment));
        return Take(coordinator.LoadNext(std::move(prepared), metadata, Trust, NativeEnvironment));
    }

    std::string Marker(const std::filesystem::path& path)
    {
        std::ifstream input{path, std::ios::binary};
        return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    }

    TResult<void> ValidateScalar(const std::uint64_t& value)
    {
        if (value == 0)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return {};
    }

    NativeRepresentation Representation()
    {
        const auto semantic = Take(SemanticTypeDescriptor::Create(
            Take(SemanticTypeId::Parse("demo.scalar_value")), {1, 0, 0}));
        return Take(NativeRepresentation::CreateValidated<std::uint64_t, ValidateScalar>(
            Take(RepresentationDescriptor::Create(Take(RepresentationId::Parse("demo.u64")),
                                                  {1, 0, 0}, semantic))));
    }

    ContractSignature Signature(std::string_view id, const NativeRepresentation& rep)
    {
        auto descriptor = Take(ContractDescriptor::Create(Take(ContractId::Parse(id)), {1, 0, 0}));
        std::vector<InformationRequirement> inputs;
        std::vector<InformationRequirement> outputs;
        inputs.push_back(Take(InformationRequirement::Create("input", std::cref(rep),
                                                             EInformationPresence::Required)));
        outputs.push_back(Take(InformationRequirement::Create("output", std::cref(rep),
                                                              EInformationPresence::Required)));
        return Take(ContractSignature::Create(std::move(descriptor), std::move(inputs),
                                              std::move(outputs)));
    }

    ContractDeclarations Declarations(const ContractSignature& signature, bool effect)
    {
        std::vector<ContractProperty> properties;
        if (effect)
        {
            properties.push_back(Take(ContractProperty::Create(
                Take(ContractPropertyId::Parse("demo.effect")), EContractPropertyKind::Effect)));
            properties.push_back(
                Take(ContractProperty::Create(Take(ContractPropertyId::Parse("demo.authority")),
                                              EContractPropertyKind::AuthorityRequirement)));
        }
        return Take(ContractDeclarations::Create(
            std::cref(signature.Descriptor()), std::move(properties),
            {EDeclarationCoverage::Complete, EDeclarationCoverage::Complete}));
    }

    struct Definitions
    {
        NativeRepresentation Rep = Representation();
        ContractSignature PureSignature = Signature("demo.scalar_contract", Rep);
        ContractSignature ProtectedSignature = Signature("demo.protected_contract", Rep);
        ContractDeclarations PureDeclarations = Declarations(PureSignature, false);
        ContractDeclarations ProtectedDeclarations = Declarations(ProtectedSignature, true);
        ContractView Pure = Take(ContractView::Create(std::cref(PureSignature),
                                                      {std::nullopt, std::cref(PureDeclarations)}));
        ContractView Protected = Take(ContractView::Create(
            std::cref(ProtectedSignature), {std::nullopt, std::cref(ProtectedDeclarations)}));
        std::array<ContractView, 2> Views{Pure, Protected};

        Definitions() = default;
        Definitions(const Definitions&) = delete;
        Definitions& operator=(const Definitions&) = delete;
    };

    std::array<SNamedArgument, 1> Inputs(const Definitions& definitions, const std::uint64_t& input)
    {
        return {SNamedArgument{
            "input", Take(SemanticValueView::Bind(definitions.Rep, ValueView::Borrow(input)))}};
    }

    template <typename Result> bool OutputIs(const Result& result, std::uint64_t value)
    {
        if (!result)
            return false;
        const auto* output = result->Find("output");
        if (!output)
            return false;
        const auto* scalar = output->Value.NativeView().template TryGet<std::uint64_t>();
        return scalar && *scalar == value;
    }

    bool Refused(const NativeInvocationResult& result)
    {
        return !result && !result.error().ProducerCalled;
    }

    struct Target
    {
        std::size_t* Calls;
    };

    TResult<void> CheckTarget(const Target& target)
    {
        if (!target.Calls)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return {};
    }

    TResult<void> ExecuteEffect(Target& target, const std::uint64_t& request,
                                std::uint64_t& response)
    {
        ++*target.Calls;
        response = request * 2;
        return {};
    }

    struct Blocking
    {
        std::latch Entered{1};
        std::latch Proceed{1};
    };

    bool Block(const ExtensionMetadata&, void* context) noexcept
    {
        auto& gate = *static_cast<Blocking*>(context);
        gate.Entered.count_down();
        gate.Proceed.wait();
        return true;
    }

    struct Reentrant
    {
        NativePublication& Publication;
        std::size_t Index;
        std::span<const ContractView> Contracts;
        SHostEvidence Observation;
        bool Refused = false;
    };

    bool Reenter(const ExtensionMetadata&, void* context) noexcept
    {
        auto& call = *static_cast<Reentrant*>(context);
        const auto result =
            call.Publication.Publish(call.Index, call.Contracts, call.Observation, Trust, Policy);
        call.Refused =
            !result && !result.error().Attempted &&
            result.error().Error == std::make_error_code(std::errc::device_or_resource_busy);
        return call.Refused;
    }

    void TestGood(const std::filesystem::path& path, std::string_view digest,
                  const std::filesystem::path& marker)
    {
        Definitions definitions;
        auto first = Metadata("demo.first", digest);
        const std::array dependencies{SDependencyDeclaration{
            "demo.first", EDependencyKind::Required, {EVersionConstraint::Exact, {1, 0, 0}, {}}}};
        auto second = Metadata("demo.second", digest, dependencies);
        const std::array assessments{Assess(first), Assess(second)};
        ActivationCoordinator coordinator{Take(DependencyPlan::Resolve(assessments))};
        const auto a = Load(coordinator, path, first);
        const auto b = Load(coordinator, path, second);
        NativePublication publication{coordinator};
        const auto initial = Marker(marker);
        const auto before =
            publication.Publish(a, definitions.Views, Evidence(first), Trust, Policy);
        Check(!before && !before.error().Attempted && publication.Entries().empty());
        Check(!coordinator.Activate(b, Evidence(second), Trust, Policy));
        Check(coordinator.Activate(a, Evidence(first), Trust, Policy));
        Check(coordinator.Activate(b, Evidence(second), Trust, Policy));
        Check(!publication.Publish(a, definitions.Views, Evidence(first), {}, Policy));
        Check(!publication.Publish(a, definitions.Views, Evidence(first), Trust, {}));
        Check(Marker(marker) == initial);
        const std::array ambiguous{definitions.Pure, definitions.Pure, definitions.Protected};
        const auto ambiguousResult =
            publication.Publish(a, ambiguous, Evidence(first), Trust, Policy);
        Check(!ambiguousResult &&
              ambiguousResult.error().Error == make_error_code(EErrorCode::Ambiguous));
        Check(publication.Entries().empty() && Marker(marker) == initial + "QD");
        const std::array incomplete{definitions.Pure};
        const auto missing = publication.Publish(a, incomplete, Evidence(first), Trust, Policy);
        Check(!missing && missing.error().Error == make_error_code(EErrorCode::NotFound));
        Check(publication.Entries().empty() && Marker(marker) == initial + "QDQDD");

        Reentrant nested{publication, b, definitions.Views, Evidence(second)};
        Check(
            publication.Publish(a, definitions.Views, Evidence(first), Trust, {&Reenter, &nested}));
        Check(nested.Refused && publication.Entries().size() == 2);
        Check(Marker(marker) == initial + "QDQDDQDD");
        const auto* stable = &publication.Entries().front().Contribution.Descriptor();
        const auto duplicate =
            publication.Publish(b, definitions.Views, Evidence(second), Trust, Policy);
        Check(!duplicate && duplicate.error().Error == make_error_code(EErrorCode::AlreadyExists));
        Check(publication.Entries().size() == 2 &&
              &publication.Entries().front().Contribution.Descriptor() == stable);
        const auto repeat =
            publication.Publish(a, definitions.Views, Evidence(first), Trust, Policy);
        Check(!repeat && !repeat.error().Attempted);
        Check(Take(publication.Discover()).size() == 2);

        const auto scalarId = Take(ContributionId::Parse("demo.scalar"));
        const auto protectedId = Take(ContributionId::Parse("demo.protected"));
        const auto pure =
            Take(ResolveExplicit(publication.Entries(), scalarId, {1, 0, 0}, {definitions.Pure}));
        Check(pure.Contribution.Descriptor().Origin() &&
              *pure.Contribution.Descriptor().Origin() == first.Id());
        const auto protectedEntry = Take(ResolveExplicit(publication.Entries(), protectedId,
                                                         {1, 0, 0}, {definitions.Protected}));
        const std::array duplicates{pure, pure};
        const auto ambiguousSelection =
            ResolveExplicit(duplicates, scalarId, {1, 0, 0}, {definitions.Pure});
        Check(!ambiguousSelection &&
              ambiguousSelection.error() == make_error_code(EErrorCode::Ambiguous));
        Check(
            !ResolveExplicit(publication.Entries(), scalarId, {1, 0, 0}, {definitions.Protected}));
        Check(Take(ResolveAutomatic(publication.Entries(), {definitions.Pure}))
                  .Contribution.Descriptor()
                  .Id() == scalarId);
        const auto binding = Take(ContributionBinding::Create(definitions.Pure, pure.Contribution));
        const auto protectedBinding =
            Take(ContributionBinding::Create(definitions.Protected, protectedEntry.Contribution));

        std::uint64_t value = 41;
        const auto inputs = Inputs(definitions, value);
        const auto preInvocation = Marker(marker);
        Check(Refused(publication.Invoke(binding, inputs, Evidence(first), Trust, Policy)));
        Check(Refused(
            publication.Invoke(binding, inputs, Evidence(second), Trust, Policy, InvokePolicy)));
        Check(
            Refused(publication.Invoke(binding, inputs, Evidence(first), Trust, {}, InvokePolicy)));
        Check(
            Refused(publication.Invoke(binding, {}, Evidence(first), Trust, Policy, InvokePolicy)));
        Check(Refused(publication.Invoke(protectedBinding, inputs, Evidence(first), Trust, Policy,
                                         InvokePolicy)));
        NativePublication unrelated{coordinator};
        Check(Refused(
            unrelated.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy)));
        const auto forgedView =
            Take(ContributionView::Create(std::cref(*stable), definitions.Protected));
        const auto forged = Take(ContributionBinding::Create(definitions.Protected, forgedView));
        Check(Refused(
            publication.Invoke(forged, inputs, Evidence(first), Trust, Policy, InvokePolicy)));
        value = 0;
        Check(Refused(
            publication.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy)));
        value = 41;
        Check(Marker(marker) == preInvocation);

        Check(OutputIs(
            publication.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy), 42));
        Check(Marker(marker) == preInvocation + "I");
        value = std::numeric_limits<std::uint64_t>::max();
        const auto producerFailure =
            publication.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy);
        Check(!producerFailure && producerFailure.error().ProducerCalled &&
              producerFailure.error().Status == UE_ABI_INTERNAL_ERROR);
        --value;
        const auto badOutput =
            publication.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy);
        Check(!badOutput && badOutput.error().ProducerCalled &&
              badOutput.error().Status == UE_ABI_OK);
        --value;
        const auto unknownStatus =
            publication.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy);
        Check(!unknownStatus && unknownStatus.error().Status == 999);
        --value;
        const auto invalidContent =
            publication.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy);
        Check(!invalidContent && invalidContent.error().ProducerCalled);
        Check(Marker(marker) == preInvocation + "IIIII");

        std::size_t effectCalls = 0;
        const auto properties = definitions.ProtectedDeclarations.Properties();
        auto operation =
            Take(authority::ProtectedOperation::Create<Target, std::uint64_t, std::uint64_t,
                                                       &CheckTarget, &ExecuteEffect>(
                std::cref(definitions.ProtectedDeclarations), std::cref(properties[0]),
                Value::Make<Target>(Target{&effectCalls})));
        const std::array requirements{std::cref(properties[1])};
        const std::array mappings{authority::SEffectBinding{std::ref(operation), requirements}};
        const auto effects =
            Take(authority::EffectBindings::Create(protectedEntry.Contribution, mappings));
        const auto grant =
            Take(authority::AuthorityGrant::Issue(std::cref(operation), std::cref(properties[1])));
        const std::array scope{std::cref(grant)};
        value = 41;
        const auto preEffect = Marker(marker);
        Check(Refused(publication.InvokeProtected(protectedBinding, inputs, Evidence(first), Trust,
                                                  Policy, effects, {}, ProtectedPolicy)));
        Check(Refused(publication.InvokeProtected(protectedBinding, inputs, Evidence(first), Trust,
                                                  Policy, effects, scope, {})));
        Check(effectCalls == 0 && Marker(marker) == preEffect);
        Check(OutputIs(publication.InvokeProtected(protectedBinding, inputs, Evidence(first), Trust,
                                                   Policy, effects, scope, ProtectedPolicy),
                       83));
        Check(effectCalls == 1 && Marker(marker) == preEffect + "I");
        value = 99;
        const auto refusedEffect =
            publication.InvokeProtected(protectedBinding, inputs, Evidence(first), Trust, Policy,
                                        effects, scope, ProtectedPolicy);
        Check(!refusedEffect && refusedEffect.error().ProducerCalled && effectCalls == 1);
        value = 98;
        const auto residual =
            publication.InvokeProtected(protectedBinding, inputs, Evidence(first), Trust, Policy,
                                        effects, scope, ProtectedPolicy);
        Check(!residual && residual.error().Status == UE_ABI_INTERNAL_ERROR && effectCalls == 2);
        Check(Marker(marker) == preEffect + "III");

        value = 41;
        Blocking gate;
        bool success = false;
        const auto preConcurrent = Marker(marker);
        std::thread worker{
            [&]
            {
                success = OutputIs(publication.Invoke(binding, inputs, Evidence(first), Trust,
                                                      {&Block, &gate}, InvokePolicy),
                                   42);
            }};
        gate.Entered.wait();
        const auto busy =
            publication.Invoke(binding, inputs, Evidence(first), Trust, Policy, InvokePolicy);
        const bool refused = Refused(busy) &&
                             busy.error().Failure.Error ==
                                 std::make_error_code(std::errc::device_or_resource_busy) &&
                             Marker(marker) == preConcurrent;
        gate.Proceed.count_down();
        worker.join();
        Check(refused && success && Marker(marker) == preConcurrent + "I");
    }

    void TestBad(const std::filesystem::path& path, std::string_view digest,
                 const std::filesystem::path& marker, EPublicationPhase phase,
                 std::error_code error, std::string_view events, ue_abi_status status = UE_ABI_OK)
    {
        Definitions definitions;
        auto metadata = Metadata("demo.invalid", digest);
        const std::array assessments{Assess(metadata)};
        ActivationCoordinator coordinator{Take(DependencyPlan::Resolve(assessments))};
        const auto index = Load(coordinator, path, metadata);
        Check(coordinator.Activate(index, Evidence(metadata), Trust, Policy));
        NativePublication publication{coordinator};
        const auto before = Marker(marker);
        const auto result =
            publication.Publish(index, definitions.Views, Evidence(metadata), Trust, Policy);
        Check(!result && result.error().Attempted && result.error().Phase == phase &&
              result.error().Error == error && result.error().Status == status);
        Check(publication.Entries().empty() && Marker(marker) == before + std::string{events});
    }

    [[maybe_unused]] void Tests(char** argv, const std::filesystem::path& marker)
    {
        TestGood(argv[1], argv[2], marker);
        TestBad(argv[3], argv[4], marker, EPublicationPhase::Validation,
                make_error_code(EErrorCode::AlreadyExists), "QDD");
        TestBad(argv[5], argv[6], marker, EPublicationPhase::Query,
                std::make_error_code(std::errc::protocol_error), "Q");
        TestBad(argv[7], argv[8], marker, EPublicationPhase::Validation,
                std::make_error_code(std::errc::protocol_error), "QDD");
        TestBad(argv[9], argv[10], marker, EPublicationPhase::Validation,
                std::make_error_code(std::errc::invalid_argument), "QDD");
        TestBad(argv[11], argv[12], marker, EPublicationPhase::Validation,
                std::make_error_code(std::errc::operation_not_supported), "QDD");
        TestBad(argv[13], argv[14], marker, EPublicationPhase::Query,
                std::make_error_code(std::errc::operation_not_supported), "");
        TestBad(argv[15], argv[16], marker, EPublicationPhase::Query,
                std::make_error_code(std::errc::protocol_error), "Q");
        TestBad(argv[17], argv[18], marker, EPublicationPhase::Query,
                std::make_error_code(std::errc::protocol_error), "Q", 999);
    }

#if defined(UE_NATIVE_PUBLICATION_BENCHMARK) || defined(UE_NATIVE_PUBLICATION_ALLOCATION_BENCHMARK)
    // Independently orchestrated known-fixture reference. Native loading and
    // activation are setup; the two measured operations use the same C ABI.
    struct Reference
    {
        native::SRetainedNativeAttempt* Retained;
        ue_contribution_query_fn Query;
        ue_contribution_describe_fn Describe;
        ue_contribution_invoke_fn Invoke;
    };

    Reference LoadReference(const std::filesystem::path& path, const ExtensionMetadata& metadata)
    {
        Check(Assess(metadata).IsApproved());
        auto file = Take(native::NativeFile::Prepare(path));
        Check(file.Digest() == metadata.DeclaredSha256() && file.Check());
        auto* slot = native::NativeRetention().Reserve(file.Size());
        Check(slot);
        slot->Module = Take(file.Load());
        auto query = Take(file.Query(slot->Module));
        slot->File = file.Release();
        Check(ue::abi::NegotiateAbi(query, metadata.AbiVersions()));
        const auto activationQuery = native::ActivationSymbol<ue_activation_query_fn>(
            slot->Module, "ue_extension_activation_query");
        const auto initialize = native::ActivationSymbol<ue_activation_initialize_fn>(
            slot->Module, "ue_extension_activation_initialize");
        Check(activationQuery && initialize);
        ue_activation_descriptor descriptor{};
        Check(activationQuery(UE_ACTIVATION_ABI_MAJOR, UE_ACTIVATION_ABI_MINOR,
                              UE_ACTIVATION_DESCRIPTOR_V1_SIZE, &descriptor) == UE_ABI_OK);
        Check(descriptor.struct_size == UE_ACTIVATION_DESCRIPTOR_V1_SIZE &&
              descriptor.abi_major == UE_ACTIVATION_ABI_MAJOR &&
              descriptor.abi_minor == UE_ACTIVATION_ABI_MINOR);
        Check(initialize(&slot->Instance) == UE_ABI_OK && slot->Instance);
        const Reference reference{slot,
                                  native::ActivationSymbol<ue_contribution_query_fn>(
                                      slot->Module, "ue_extension_contribution_query"),
                                  native::ActivationSymbol<ue_contribution_describe_fn>(
                                      slot->Module, "ue_extension_contribution_describe"),
                                  native::ActivationSymbol<ue_contribution_invoke_fn>(
                                      slot->Module, "ue_extension_contribution_invoke")};
        Check(reference.Query && reference.Describe && reference.Invoke);
        return reference;
    }

    bool ReferencePublish(const Reference& reference, const ExtensionMetadata& metadata,
                          const Definitions& definitions)
    {
        if (!Assess(metadata).IsApproved() || !Policy.Authorize(metadata, Policy.Context))
            return false;
        ue_contribution_query_result result{};
        if (reference.Query(reference.Retained->Instance, UE_CONTRIBUTION_ABI_MAJOR,
                            UE_CONTRIBUTION_ABI_MINOR, UE_CONTRIBUTION_QUERY_V1_SIZE,
                            &result) != UE_ABI_OK ||
            result.struct_size != UE_CONTRIBUTION_QUERY_V1_SIZE ||
            result.abi_major != UE_CONTRIBUTION_ABI_MAJOR ||
            result.abi_minor != UE_CONTRIBUTION_ABI_MINOR || result.count != 2)
            return false;
        std::array<std::unique_ptr<ContributionDescriptor>, 2> owned;
        ContributionCatalog catalog;
        for (std::uint32_t ordinal = 0; ordinal < result.count; ++ordinal)
        {
            ue_contribution_description description{};
            if (reference.Describe(reference.Retained->Instance, ordinal,
                                   UE_CONTRIBUTION_DESCRIPTION_V1_SIZE,
                                   &description) != UE_ABI_OK ||
                description.struct_size != UE_CONTRIBUTION_DESCRIPTION_V1_SIZE ||
                description.profile !=
                    (ordinal == 0 ? UE_CONTRIBUTION_SCALAR : UE_CONTRIBUTION_PROTECTED_SCALAR) ||
                description.version_major != 1 || description.version_minor != 0 ||
                description.version_patch != 0 || description.contract_major != 1 ||
                description.contract_minor != 0 || description.contract_patch != 0)
                return false;
            const auto view = definitions.Views[ordinal];
            const auto bounded = [](const auto& text)
            {
                return std::string_view{
                    text,
                    static_cast<std::size_t>(std::find(std::begin(text), std::end(text), '\0') -
                                             std::begin(text))};
            };
            const auto id = bounded(description.id);
            if (id != (ordinal == 0 ? "demo.scalar" : "demo.protected") ||
                bounded(description.kind) != "demo.operation" ||
                bounded(description.contract_id) != view.Signature().Descriptor().Id().Text())
                return false;
            auto descriptor = Take(ContributionDescriptor::Create(
                Take(ContributionId::Parse(id)), {1, 0, 0},
                Take(ContributionKindId::Parse(bounded(description.kind))), metadata.Id()));
            owned[ordinal] = std::make_unique<ContributionDescriptor>(std::move(descriptor));
            const auto contribution =
                Take(ContributionView::Create(std::cref(*owned[ordinal]), view));
            if (!catalog.Register(contribution, EContributionAvailability::Available))
                return false;
        }
        return catalog.Entries().size() == 2;
    }

    struct ReferenceCall
    {
        const Reference& Producer;
        const NativeRepresentation& Representation;
    };

    TResult<void> ReferenceOperation(ValueView state, ArgumentSequenceView inputs,
                                     InvocationOutputWriter& writer)
    {
        const auto* call = state.TryGet<ReferenceCall>();
        if (!call || inputs.size() != 1 || inputs.front().Name != "input")
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        const auto* input = inputs.front().Value.NativeView().TryGet<std::uint64_t>();
        if (!input)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        std::uint64_t output = 0;
        std::uint32_t written = 0;
        const auto status =
            call->Producer.Invoke(call->Producer.Retained->Instance, 0, *input,
                                  UE_CONTRIBUTION_SCALAR_SIZE, &output, &written, nullptr);
        if (status != UE_ABI_OK || written != UE_CONTRIBUTION_SCALAR_SIZE)
            return std::unexpected(std::make_error_code(std::errc::protocol_error));
        auto value = SemanticValue::Bind(call->Representation, Value::Make<std::uint64_t>(output));
        if (!value)
            return std::unexpected(value.error());
        return writer.Add("output", std::move(*value));
    }

    struct Measurements
    {
        std::array<double, 7> Time{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Releases = 0;
    };

    template <typename Operation>
    void Measure(const Operation& operation, Measurements& result, std::size_t sample)
    {
#if defined(UE_NATIVE_PUBLICATION_ALLOCATION_BENCHMARK)
        (void)sample;
        ue::benchmarks::SAllocationStats stats{};
        bool success = false;
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            success = operation();
        }
        Check(success && stats.Allocations == stats.Deallocations);
        result.Allocations += stats.Allocations;
        result.Bytes += stats.RequestedBytes;
        result.Releases += stats.Deallocations;
#else
        const auto start = std::chrono::steady_clock::now();
        const bool success = operation();
        const auto end = std::chrono::steady_clock::now();
        Check(success);
        result.Time[sample] = std::chrono::duration<double, std::micro>(end - start).count();
#endif
    }

    void Report(std::string_view name, Measurements& result)
    {
#if defined(UE_NATIVE_PUBLICATION_ALLOCATION_BENCHMARK)
        std::cout << name << ": 7 operations, C++ allocations " << result.Allocations << ", bytes "
                  << result.Bytes << ", releases " << result.Releases << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << name << " min/median/max (us): " << result.Time.front() << '/'
                  << result.Time[3] << '/' << result.Time.back() << '\n';
#endif
    }

    template <typename A, typename B>
    void Compare(std::string_view referenceName, std::string_view engineName, const A& reference,
                 const B& engine)
    {
        Measurements ref{}, ue{};
        for (std::size_t sample = 0; sample < ref.Time.size(); ++sample)
        {
            if (sample % 2 == 0)
            {
                Measure(reference, ref, sample);
                Measure(engine, ue, sample);
            }
            else
            {
                Measure(engine, ue, sample);
                Measure(reference, ref, sample);
            }
        }
        Report(referenceName, ref);
        Report(engineName, ue);
    }

    void Benchmark(const std::filesystem::path& path, std::string_view digest,
                   const std::filesystem::path& marker)
    {
        Definitions definitions;
        auto metadata =
            Metadata("demo.publication.benchmark.long_identity_for_allocations", digest);
        const std::array assessments{Assess(metadata)};
        ActivationCoordinator coordinator{Take(DependencyPlan::Resolve(assessments))};
        const auto index = Load(coordinator, path, metadata);
        Check(coordinator.Activate(index, Evidence(metadata), Trust, Policy));
        const auto reference = LoadReference(path, metadata);
        const auto before = Marker(marker);
        Compare(
            "Reference publication", "Universal Engine publication",
            [&] { return ReferencePublish(reference, metadata, definitions); },
            [&]
            {
                NativePublication sample{coordinator};
                return sample.Publish(index, definitions.Views, Evidence(metadata), Trust,
                                      Policy) &&
                       sample.Entries().size() == 2;
            });
        std::string expected = before;
        for (std::size_t i = 0; i < 14; ++i)
            expected += "QDD";
        Check(Marker(marker) == expected);

        NativePublication publication{coordinator};
        Check(publication.Publish(index, definitions.Views, Evidence(metadata), Trust, Policy));
        expected += "QDD";
        const auto binding = Take(ContributionBinding::Create(
            definitions.Pure, publication.Entries().front().Contribution));
        const std::uint64_t value = 41;
        const auto inputs = Inputs(definitions, value);
        ReferenceCall call{reference, definitions.Rep};
        Compare(
            "Reference invocation", "Universal Engine invocation",
            [&]
            {
                if (!Assess(metadata).IsApproved() || !Policy.Authorize(metadata, Policy.Context))
                    return false;
                const auto endpoint = InvocationEndpoint::Create(
                    binding.Contribution(), &ReferenceOperation, ValueView::Borrow(call));
                return endpoint &&
                       OutputIs(ue::invocation::Invoke(binding, *endpoint, inputs, InvokePolicy),
                                42);
            },
            [&]
            {
                return OutputIs(publication.Invoke(binding, inputs, Evidence(metadata), Trust,
                                                   Policy, InvokePolicy),
                                42);
            });
        expected += std::string(14, 'I');
        Check(Marker(marker) == expected);

#if defined(UE_NATIVE_PUBLICATION_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);

        NativePublication baseline{coordinator};
        ue::benchmarks::SAllocationStats publicationStats{};
        {
            const ue::benchmarks::AllocationScope tracking{publicationStats};
            Check(baseline.Publish(index, definitions.Views, Evidence(metadata), Trust, Policy));
        }
        Check(publicationStats.Attempts > 0);
        for (std::uint64_t attempt = 1; attempt <= publicationStats.Attempts; ++attempt)
        {
            NativePublication sample{coordinator};
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                const auto failed =
                    sample.Publish(index, definitions.Views, Evidence(metadata), Trust, Policy);
                Check(!failed &&
                      failed.error().Error == std::make_error_code(std::errc::not_enough_memory));
            }
            Check(stats.Attempts == attempt && sample.Entries().empty());
            Check(sample.Publish(index, definitions.Views, Evidence(metadata), Trust, Policy));
            Check(sample.Entries().size() == 2);
        }
        ue::benchmarks::SAllocationStats invocationStats{};
        {
            const ue::benchmarks::AllocationScope tracking{invocationStats};
            Check(OutputIs(publication.Invoke(binding, inputs, Evidence(metadata), Trust, Policy,
                                              InvokePolicy),
                           42));
        }
        Check(invocationStats.Attempts > 0);
        for (std::uint64_t attempt = 1; attempt <= invocationStats.Attempts; ++attempt)
        {
            const auto prior = Marker(marker);
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            bool called = false;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                const auto failed = publication.Invoke(binding, inputs, Evidence(metadata), Trust,
                                                       Policy, InvokePolicy);
                Check(!failed && failed.error().Failure.Error ==
                                     std::make_error_code(std::errc::not_enough_memory));
                called = failed.error().ProducerCalled;
            }
            Check(stats.Attempts == attempt && Marker(marker) == prior + (called ? "I" : ""));
        }
        std::cout << "Injected publication allocation failures: " << publicationStats.Attempts
                  << '/' << publicationStats.Attempts << '\n';
        std::cout << "Injected invocation allocation failures: " << invocationStats.Attempts << '/'
                  << invocationStats.Attempts << '\n';
#endif
    }
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc != 20)
        return 1;
    const std::filesystem::path marker{argv[19]};
#if defined(UE_NATIVE_PUBLICATION_BENCHMARK) || defined(UE_NATIVE_PUBLICATION_ALLOCATION_BENCHMARK)
    Benchmark(argv[1], argv[2], marker);
#else
    Tests(argv, marker);
#endif
    std::cout << "Native publication: OK\n";
    return 0;
}
