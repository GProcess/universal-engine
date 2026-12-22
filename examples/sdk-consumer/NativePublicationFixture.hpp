#pragma once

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

    [[maybe_unused]] TResult<void>
    AdmitProtected(const ContributionBinding&, const ProtectedInvocationEndpoint&,
                   ArgumentSequenceView, authority::AuthorityScopeView, SArgumentValidationPolicy)
    {
        return {};
    }

    constexpr STrustPolicy Trust{&Approve, nullptr};
    constexpr SNativeEnvironmentPolicy NativeEnvironment{&Environment, nullptr};
    constexpr SActivationPolicy Policy{&Authorize, nullptr};
    constexpr SInvocationPolicy InvokePolicy{&Admit, nullptr, {true}};
    constexpr SProtectedInvocationPolicy ProtectedPolicy{&AdmitProtected, nullptr, {true}};

    [[maybe_unused]] ExtensionMetadata
    Metadata(std::string_view id, std::string_view digest,
             std::span<const SDependencyDeclaration> dependencies = {})
    {
        constexpr std::array versions{ue::abi::AbiV1};
        return Take(ExtensionMetadata::Create(2, id, {1, 0, 0}, versions, digest, dependencies));
    }

    SHostEvidence Evidence(const ExtensionMetadata& metadata)
    {
        return {&metadata, metadata.DeclaredSha256()};
    }

    [[maybe_unused]] TrustAssessment Assess(const ExtensionMetadata& metadata)
    {
        return TrustAssessment::Evaluate(Take(metadata.Clone()), Evidence(metadata), Trust);
    }

    [[maybe_unused]] std::size_t Load(ActivationCoordinator& coordinator,
                                      const std::filesystem::path& path,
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

    [[maybe_unused]] bool Refused(const NativeInvocationResult& result)
    {
        return !result && !result.error().ProducerCalled;
    }

    struct Target
    {
        std::size_t* Calls;
    };

    [[maybe_unused]] TResult<void> CheckTarget(const Target& target)
    {
        if (!target.Calls)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return {};
    }

    [[maybe_unused]] TResult<void> ExecuteEffect(Target& target, const std::uint64_t& request,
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

    [[maybe_unused]] bool Block(const ExtensionMetadata&, void* context) noexcept
    {
        auto& gate = *static_cast<Blocking*>(context);
        gate.Entered.count_down();
        gate.Proceed.wait();
        return true;
    }

} // namespace
