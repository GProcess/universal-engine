#pragma once

#include <ue/contributions/ContributionResolution.hpp>
#include <ue/process/ExternalSession.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <latch>
#include <limits>
#include <source_location>
#include <string>
#include <thread>
#include <type_traits>

namespace
{
    using namespace ue;
    using namespace ue::contract;
    using namespace ue::information;
    using namespace ue::contributions;
    using namespace ue::invocation;
    using namespace ue::process;
    namespace wire = ue::process::interaction;

    static_assert(!std::is_copy_constructible_v<ExternalSession>);
    static_assert(!std::is_move_constructible_v<ExternalSession>);

    template <typename Condition>
    void Check(const Condition& condition,
               const std::source_location location = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "External session check failed at line " << location.line() << '\n';
            if constexpr (requires { condition.error().message(); })
                std::cerr << condition.error().message() << '\n';
            else if constexpr (requires { condition.error().Error.message(); })
                std::cerr << condition.error().Error.message() << '\n';
            else if constexpr (requires { condition.error().Failure.Error.message(); })
                std::cerr << condition.error().Failure.Error.message() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> value)
    {
        Check(value);
        return std::move(*value);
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

    constexpr SInvocationPolicy InvokePolicy{&Admit, nullptr, {true}};
    constexpr SProtectedInvocationPolicy ProtectedPolicy{&AdmitProtected, nullptr, {true}};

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

    bool Refused(const ExternalInvocationResult& result)
    {
        return !result && result.error().Outcome == EExternalOutcome::NotDispatched;
    }

    struct Target
    {
        std::size_t* Calls;
        std::stop_source* Cancel = nullptr;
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
        if (target.Cancel)
            target.Cancel->request_stop();
        return {};
    }

    bool AllowProcess(const SProcessSpecification&, EProcessAdmissionPhase, void*) noexcept
    {
        return true;
    }

    bool AllowEndpoint(const SProcessSpecification& spec, const boundary::LocalEndpoint& endpoint,
                       void* context) noexcept
    {
        return context && spec.Executable == *static_cast<const std::filesystem::path*>(context) &&
               endpoint.HasValue();
    }

    constexpr SProcessPolicy ProcessPolicy{&AllowProcess, &AllowProcess, &AllowProcess, nullptr};

    struct Gate
    {
        bool Negotiation = true;
        bool Invocation = true;
        bool Effect = true;
        std::uint64_t Child = 0;
        std::size_t Negotiations = 0;
        std::size_t Invocations = 0;
        std::size_t Effects = 0;
        const ContributionDescriptor* Expected = nullptr;
        std::latch* Entered = nullptr;
        std::latch* Proceed = nullptr;
    };

    bool AuthorizeSession(const ExternalProcess& child, const ExtensionId& origin,
                          const ContributionDescriptor* contribution, ESessionAdmissionPhase phase,
                          void* context) noexcept
    {
        if (!context || !child.Id() || origin.Text() != "demo.external")
            return false;
        auto& gate = *static_cast<Gate*>(context);
        if (gate.Child && gate.Child != child.Id())
            return false;
        gate.Child = child.Id();
        if (phase == ESessionAdmissionPhase::Negotiation)
        {
            ++gate.Negotiations;
            return !contribution && gate.Negotiation;
        }
        if (!contribution || (gate.Expected && gate.Expected != contribution))
            return false;
        if (phase == ESessionAdmissionPhase::Invocation)
        {
            ++gate.Invocations;
            if (gate.Entered && gate.Proceed)
            {
                gate.Entered->count_down();
                gate.Proceed->wait();
            }
            return gate.Invocation;
        }
        ++gate.Effects;
        return gate.Effect;
    }

    SSessionPolicy Policy(Gate& gate) noexcept
    {
        return {&AuthorizeSession, &gate};
    }

    [[maybe_unused]] SInteractionControl Control(std::stop_token token = {}) noexcept
    {
        return {token, execution::MonotonicClock::now() + std::chrono::seconds{15}};
    }

    std::string Utf8Path(const std::filesystem::path& path)
    {
        if (path.empty())
            return "-";
        const auto text = path.u8string();
        return {reinterpret_cast<const char*>(text.data()), text.size()};
    }
    SProcessSpecification Spec(const std::filesystem::path& fixture,
                               std::vector<std::string> arguments)
    {
        SProcessSpecification spec{
            fixture, std::filesystem::current_path(), std::move(arguments), {}};
#if defined(_WIN32)
        for (const auto* name : {L"SystemRoot", L"PATH", L"ASAN_OPTIONS"})
        {
            const DWORD size = ::GetEnvironmentVariableW(name, nullptr, 0);
            if (!size)
                continue;
            std::wstring value(size, L'\0');
            const DWORD length = ::GetEnvironmentVariableW(name, value.data(), size);
            Check(length > 0 && length < size);
            value.resize(length);
            const int count =
                ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                      static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
            Check(count > 0);
            std::string utf8(static_cast<std::size_t>(count), '\0');
            Check(::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), utf8.data(), count, nullptr,
                                        nullptr) == count);
            std::string ascii;
            for (const wchar_t c : std::wstring_view{name})
                ascii += static_cast<char>(c);
            spec.Environment.push_back({std::move(ascii), std::move(utf8)});
        }
#else
        for (const auto* name : {"ASAN_OPTIONS", "UBSAN_OPTIONS", "LSAN_OPTIONS"})
            if (const char* value = std::getenv(name))
                spec.Environment.push_back({name, value});
#endif
        return spec;
    }

    auto Open(const std::filesystem::path& producer, std::string mode,
              const std::filesystem::path& marker, std::span<const ContractView> contracts,
              Gate& gate, SInteractionControl control = Control())
    {
        auto prepared = Take(PreparedProcess::Prepare(
            Spec(producer, {std::move(mode), Utf8Path(marker)}), ProcessPolicy));
        return ExternalSession::Open(
            std::move(prepared), Take(ExtensionId::Parse("demo.external")), contracts,
            ProcessPolicy, {&AllowEndpoint, const_cast<std::filesystem::path*>(&producer)},
            Policy(gate), control);
    }

    ContributionBinding Bind(const ExternalSession& session, ContractView contract,
                             std::string_view identity)
    {
        const auto entry = Take(ResolveExplicit(
            session.Entries(), Take(ContributionId::Parse(identity)), {1, 0, 0}, {contract}));
        return Take(ContributionBinding::Create(contract, entry.Contribution));
    }

    void ResetMarker(const std::filesystem::path& path)
    {
        std::error_code error;
        (void)std::filesystem::remove(path, error);
        Check(!error);
    }
} // namespace
