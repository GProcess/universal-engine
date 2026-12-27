#include "../app/host/CompositionNative.hpp"

#include <ue/abi/Activation.h>
#include <ue/abi/Contribution.h>
#include <ue/abi/Lifetime.h>
#include <ue/contributions/ContributionResolution.hpp>
#include <ue/process/ExternalSession.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <source_location>
#include <string>
#include <vector>

namespace
{
    using namespace ue;
    using namespace ue::contract;
    using namespace ue::information;
    using namespace ue::contributions;
    using namespace ue::invocation;
    using namespace ue::process;
    constexpr auto Maximum = std::numeric_limits<std::uint64_t>::max();

    template <typename T>
    void Check(const T& condition, std::source_location location = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Representative producer check failed at line " << location.line() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> value)
    {
        Check(value);
        return std::move(*value);
    }

    void NativeTests()
    {
        ue_abi_extension_descriptor abi{};
        Check(ue_extension_query(UE_ABI_MAJOR + 1, UE_ABI_MINOR,
                                 UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
                                 &abi) == UE_ABI_INCOMPATIBLE_VERSION);
        Check(abi.struct_size == 0);
        Check(ue_extension_query(UE_ABI_MAJOR, UE_ABI_MINOR, UE_ABI_EXTENSION_DESCRIPTOR_V1_SIZE,
                                 &abi) == UE_ABI_OK);
        ue_activation_descriptor activation{};
        Check(ue_extension_activation_query(UE_ACTIVATION_ABI_MAJOR, UE_ACTIVATION_ABI_MINOR,
                                            UE_ACTIVATION_DESCRIPTOR_V1_SIZE,
                                            &activation) == UE_ABI_OK);
        void* instance = nullptr;
        void* independent = nullptr;
        Check(ue_extension_activation_initialize(&instance) == UE_ABI_OK);
        Check(ue_extension_activation_initialize(&independent) == UE_ABI_OK);
        Check(instance && independent && instance != independent);
        ue_contribution_query_result catalog{};
        Check(ue_extension_contribution_query(
                  instance, UE_CONTRIBUTION_ABI_MAJOR, UE_CONTRIBUTION_ABI_MINOR,
                  UE_CONTRIBUTION_QUERY_V1_SIZE, &catalog) == UE_ABI_OK);
        Check(catalog.count == 1);
        ue_contribution_description description{};
        Check(ue_extension_contribution_describe(instance, 1, UE_CONTRIBUTION_DESCRIPTION_V1_SIZE,
                                                 &description) == UE_ABI_INVALID_ARGUMENT);
        Check(description.struct_size == 0);
        Check(ue_extension_contribution_describe(instance, 0, UE_CONTRIBUTION_DESCRIPTION_V1_SIZE,
                                                 &description) == UE_ABI_OK);
        Check(description.profile == UE_CONTRIBUTION_SCALAR && description.version_major == 1 &&
              description.contract_major == 1 &&
              std::string_view{description.id} == "ue.capacity.block_count" &&
              std::string_view{description.kind} == "ue.capacity.operation" &&
              std::string_view{description.contract_id} == "ue.capacity.bytes_to_blocks");

        const auto calculate = [](void* owner, std::uint64_t input)
        {
            std::uint64_t output = Maximum;
            std::uint32_t written = 0;
            Check(ue_extension_contribution_invoke(owner, 0, input, UE_CONTRIBUTION_SCALAR_SIZE,
                                                   &output, &written, nullptr) == UE_ABI_OK);
            Check(written == UE_CONTRIBUTION_SCALAR_SIZE);
            return output;
        };
        Check(calculate(instance, 0) == 0);
        Check(calculate(instance, 1) == 1);
        Check(calculate(instance, 4095) == 1);
        Check(calculate(instance, 4096) == 1);
        Check(calculate(instance, 4097) == 2);
        Check(calculate(instance, Maximum) == (UINT64_C(1) << 52));

        std::uint64_t output = 71;
        std::uint32_t written = 0;
        const ue_contribution_effect_bridge unexpected{};
        Check(ue_extension_contribution_invoke(instance, 0, 4097, UE_CONTRIBUTION_SCALAR_SIZE,
                                               &output, &written,
                                               &unexpected) == UE_ABI_INVALID_ARGUMENT);
        Check(ue_extension_contribution_invoke(instance, 0, 4097, 7, &output, &written, nullptr) ==
              UE_ABI_INSUFFICIENT_CAPACITY);
        Check(output == 71 && written == 0);
        ue_lifetime_descriptor lifetime{};
        Check(ue_extension_lifetime_query(instance, UE_LIFETIME_ABI_MAJOR, UE_LIFETIME_ABI_MINOR,
                                          UE_LIFETIME_DESCRIPTOR_V1_SIZE, &lifetime) == UE_ABI_OK);
        Check(ue_extension_lifetime_release(instance) == UE_ABI_INVALID_ARGUMENT);
        Check(ue_extension_lifetime_deactivate(instance) == UE_ABI_OK);
        Check(ue_extension_contribution_invoke(instance, 0, 4097, 8, &output, &written, nullptr) ==
              UE_ABI_INVALID_ARGUMENT);
        Check(output == 71 && written == 0);
        Check(ue_extension_lifetime_release(instance) == UE_ABI_OK);
        Check(calculate(independent, 4097) == 2);
        Check(ue_extension_lifetime_deactivate(independent) == UE_ABI_OK);
        Check(ue_extension_lifetime_release(independent) == UE_ABI_OK);
    }

    // Only test-created producer paths and explicit test-runner environment are admitted.
    // This is not a production trust or import-closure policy.
    SProcessSpecification Specification(const std::filesystem::path& producer)
    {
        SProcessSpecification spec{producer, producer.parent_path(), {}, {}};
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

    bool Match(const SProcessSpecification& actual, const SProcessSpecification& expected) noexcept
    {
        if (actual.Executable != expected.Executable ||
            actual.WorkingDirectory != expected.WorkingDirectory ||
            actual.Arguments != expected.Arguments ||
            actual.Environment.size() != expected.Environment.size())
            return false;
        for (std::size_t index = 0; index < actual.Environment.size(); ++index)
            if (actual.Environment[index].Name != expected.Environment[index].Name ||
                actual.Environment[index].Value != expected.Environment[index].Value)
                return false;
        return true;
    }

    bool AdmitProcess(const SProcessSpecification& spec, EProcessAdmissionPhase,
                      void* context) noexcept
    {
        return context && Match(spec, *static_cast<const SProcessSpecification*>(context));
    }

    bool AdmitTransfer(const SProcessSpecification& spec, const boundary::LocalEndpoint& endpoint,
                       void* context) noexcept
    {
        return context && endpoint.HasValue() &&
               Match(spec, *static_cast<const SProcessSpecification*>(context));
    }

    struct Gate
    {
        std::uint64_t Child = 0;
        bool AllowInvocation = true;
    };

    bool AdmitSession(const ExternalProcess& child, const ExtensionId& origin,
                      const ContributionDescriptor* contribution, ESessionAdmissionPhase phase,
                      void* context) noexcept
    {
        if (!context || !child.Id() || origin.Text() != "ue.capacity.external")
            return false;
        auto& gate = *static_cast<Gate*>(context);
        if (gate.Child && gate.Child != child.Id())
            return false;
        gate.Child = child.Id();
        if (phase == ESessionAdmissionPhase::Negotiation)
            return !contribution;
        return phase == ESessionAdmissionPhase::Invocation && gate.AllowInvocation &&
               contribution && contribution->Id().Text() == "ue.capacity.byte_capacity";
    }

    TResult<void> Admit(const ContributionBinding&, const InvocationEndpoint&, ArgumentSequenceView,
                        SArgumentValidationPolicy)
    {
        return {};
    }

    TResult<void> ValidateScalar(const std::uint64_t&)
    {
        return {};
    }

    void ExternalTests(const std::filesystem::path& producer)
    {
        const auto semantic = Take(SemanticTypeDescriptor::Create(
            Take(SemanticTypeId::Parse("ue.capacity.scalar")), {1, 0, 0}));
        const auto representation =
            Take(NativeRepresentation::CreateValidated<std::uint64_t, ValidateScalar>(
                Take(RepresentationDescriptor::Create(
                    Take(RepresentationId::Parse("ue.capacity.u64")), {1, 0, 0}, semantic))));
        auto descriptor = Take(ContractDescriptor::Create(
            Take(ContractId::Parse("ue.capacity.blocks_to_bytes")), {1, 0, 0}));
        std::vector<InformationRequirement> inputs;
        std::vector<InformationRequirement> outputs;
        inputs.push_back(Take(InformationRequirement::Create("input", std::cref(representation),
                                                             EInformationPresence::Required)));
        outputs.push_back(Take(InformationRequirement::Create("output", std::cref(representation),
                                                              EInformationPresence::Required)));
        const auto signature = Take(ContractSignature::Create(
            std::move(descriptor), std::move(inputs), std::move(outputs)));
        const auto declarations = Take(ContractDeclarations::Create(
            std::cref(signature.Descriptor()), {},
            {EDeclarationCoverage::Complete, EDeclarationCoverage::Complete}));
        const auto contract = Take(
            ContractView::Create(std::cref(signature), {std::nullopt, std::cref(declarations)}));
        const std::array contracts{contract};
        auto spec = Specification(producer);
        const SProcessPolicy processPolicy{&AdmitProcess, &AdmitProcess, &AdmitProcess, &spec};
        const SEndpointTransferPolicy transferPolicy{&AdmitTransfer, &spec};
        Gate gate{};
        const SSessionPolicy sessionPolicy{&AdmitSession, &gate};
        const SInvocationPolicy invokePolicy{&Admit, nullptr, {true}};
        const auto control = []
        {
            return SInteractionControl{{},
                                       execution::MonotonicClock::now() + std::chrono::seconds{15}};
        };
        auto session =
            Take(ExternalSession::Open(Take(PreparedProcess::Prepare(spec, processPolicy)),
                                       Take(ExtensionId::Parse("ue.capacity.external")), contracts,
                                       processPolicy, transferPolicy, sessionPolicy, control()));
        Check(session->Entries().size() == 1);
        {
            const auto entry = Take(ResolveExplicit(
                session->Entries(), Take(ContributionId::Parse("ue.capacity.byte_capacity")),
                {1, 0, 0}, {contract}));
            const auto binding = Take(ContributionBinding::Create(contract, entry.Contribution));
            const auto invoke = [&](const std::uint64_t& input)
            {
                const std::array arguments{SNamedArgument{
                    "input",
                    Take(SemanticValueView::Bind(representation, ValueView::Borrow(input)))}};
                return session->Invoke(binding, arguments, sessionPolicy, invokePolicy, control());
            };
            const auto checkOutput = [&](std::uint64_t input, std::uint64_t expected)
            {
                const auto result = invoke(input);
                Check(result);
                const auto* output = result->Find("output");
                Check(output);
                const auto* scalar = output->Value.NativeView().TryGet<std::uint64_t>();
                Check(scalar && *scalar == expected);
            };
            gate.AllowInvocation = false;
            const auto denied = invoke(2);
            Check(!denied && denied.error().Outcome == EExternalOutcome::NotDispatched);
            gate.AllowInvocation = true;
            checkOutput(0, 0);
            checkOutput(1, 4096);
            checkOutput(2, 8192);
            checkOutput(Maximum / 4096, Maximum - 4095);
            for (const auto input : {Maximum / 4096 + 1, Maximum})
            {
                const auto overflow = invoke(input);
                Check(!overflow && overflow.error().Outcome == EExternalOutcome::ConfirmedFailure &&
                      overflow.error().RemoteFailure == interaction::ERemoteFailure::InvalidInput);
            }
            checkOutput(2, 8192);
        }
        Check(session->Close());
        Check(!session->IsActive() && session->ProcessId() == 0);

        // A separate host-owned discovery scope must see the exact catalog
        // only after negotiation, and must close the child on every exit.
        gate.Child = 0;
        const std::array offers{
            host::SOffer{Take(ContributionId::Parse("ue.capacity.byte_capacity")),
                         {1, 0, 0},
                         Take(ContributionKindId::Parse("ue.capacity.operation")),
                         contract}};
        const std::array sources{
            host::SExternalSource{Take(ExtensionId::Parse("ue.capacity.external")), spec, offers,
                                  processPolicy, transferPolicy, sessionPolicy}};
        host::SProfile profile{Take(ExtensionId::Parse("ue.capacity.test")),
                               {},
                               contracts,
                               {},
                               {},
                               {},
                               {},
                               {},
                               sources};
        Check(host::FitsInventory({&profile, 1}, 1));
        Check(!host::FitsInventory({&profile, 1}, 0));
        const auto selected = Take(host::SelectOffer(profile, offers.front().Id, {1, 0, 0},
                                                     signature.Descriptor().Id(), {1, 0, 0}));
        Check(!selected.Module && selected.External == &sources.front() &&
              selected.Offer == &offers.front() && gate.Child == 0);
        host::Environment environment;
        Check(environment.Start());
        std::size_t visited = 0;
        const auto visit = [](host::Discovery& discovery, void* context)
        {
            ++*static_cast<std::size_t*>(context);
            const auto entries = discovery.Snapshot();
            return entries.size() == 1 && entries.front().Id == "ue.capacity.byte_capacity" &&
                   entries.front().Origin == "ue.capacity.external" &&
                   entries.front().Contract == "ue.capacity.blocks_to_bytes";
        };
        const auto refused = host::Discovery::Run(environment, profile, visit, &visited);
        Check(refused.Failure == host::EDiscoveryError::Incompatible && visited == 0 &&
              gate.Child == 0 && !refused.ExternalCodeMayHaveRun);
        const host::SDeadline deadline{host::Clock::now() + std::chrono::seconds{15}};
        const auto report = host::Discovery::Run(environment, profile, visit, &visited, &deadline,
                                                 host::EDiscoveryMode::IncludeExternal);
        Check(report.Failure == host::EDiscoveryError::None && visited == 1 &&
              report.ExternalCodeMayHaveRun && !report.NativeCodeMayHaveRun &&
              !report.ExternalCleanupUnconfirmed && report.ClosedExternalSessions == 1);
        Check(environment.State() == host::EEnvironmentState::Running);

        // A duplicate declared origin and contribution must fail without launch.
        gate.Child = 0;
        const std::array duplicates{sources.front(), sources.front()};
        auto duplicateProfile = profile;
        duplicateProfile.External = duplicates;
        const auto ambiguous = host::SelectOffer(duplicateProfile, offers.front().Id, {1, 0, 0},
                                                 signature.Descriptor().Id(), {1, 0, 0});
        Check(!ambiguous && ambiguous.error() == host::ECode::Ambiguous);
        const auto duplicate =
            host::Discovery::Run(environment, duplicateProfile, visit, &visited, &deadline,
                                 host::EDiscoveryMode::IncludeExternal);
        Check(duplicate.Failure == host::EDiscoveryError::Inventory && visited == 1 &&
              gate.Child == 0 && !duplicate.ExternalCodeMayHaveRun);

        // A missing endpoint policy must refuse before any producer is started.
        auto noTransfer = sources;
        noTransfer.front().Transfer = {};
        auto deniedProfile = profile;
        deniedProfile.External = noTransfer;
        const auto deniedStage =
            host::Discovery::Run(environment, deniedProfile, visit, &visited, &deadline,
                                 host::EDiscoveryMode::IncludeExternal);
        Check(deniedStage.Failure == host::EDiscoveryError::Trust && visited == 1 &&
              gate.Child == 0 && !deniedStage.ExternalCodeMayHaveRun);

        // Negotiation can execute trusted child code, but a mismatched catalog
        // is never exposed. The owned session must still be explicitly closed.
        auto wrongOffers = offers;
        wrongOffers.front().Kind = Take(ContributionKindId::Parse("ue.capacity.other"));
        auto wrongSources = sources;
        wrongSources.front().Offers = wrongOffers;
        auto wrongProfile = profile;
        wrongProfile.External = wrongSources;
        const auto wrong = host::Discovery::Run(environment, wrongProfile, visit, &visited,
                                                &deadline, host::EDiscoveryMode::IncludeExternal);
        Check(wrong.Failure == host::EDiscoveryError::Verification && visited == 1 &&
              wrong.ExternalCodeMayHaveRun && !wrong.ExternalCleanupUnconfirmed &&
              wrong.ClosedExternalSessions == 1);
        Check(environment.State() == host::EEnvironmentState::Running);

        // Invoke through the host, not directly through the session fixture.
        profile.Invocation.Admit = [](const host::SOffer&, std::uint64_t, void*) noexcept
        { return true; };
        const host::SRequest request{offers.front().Id, {1, 0, 0}, signature.Descriptor().Id(),
                                     {1, 0, 0}, 2, 15000};
        gate.Child = 0;
        const auto legacy = host::InvokeRequest(environment, profile, request, deadline);
        Check(legacy.Code == host::ECode::Incompatible && gate.Child == 0);
        const auto run = host::InvokeRequest(environment, profile, request, deadline,
                                             host::EOutcomeSchema::Transport);
        Check(run.Code == host::ECode::Ok && run.Output == 8192 &&
              run.External.ConfirmedSuccess == 1 && !run.ProducerCalled &&
              run.ExternalCodeMayHaveRun && !run.NativeCodeMayHaveRun &&
              run.Cleanup == host::ECleanup::Complete && !run.ExternalCleanupUnconfirmed);
        gate.Child = 0;
        auto overflowRequest = request;
        overflowRequest.Input = Maximum;
        const auto overflow = host::InvokeRequest(environment, profile, overflowRequest, deadline,
                                                  host::EOutcomeSchema::Transport);
        Check(overflow.Code == host::ECode::InvocationFailed && !overflow.Output &&
              overflow.External.ConfirmedFailure == 1 && !overflow.ProducerCalled);
        gate.Child = 0;
        profile.Invocation.Admit = [](const host::SOffer&, std::uint64_t, void*) noexcept
        { return false; };
        const auto deniedCall = host::InvokeRequest(environment, profile, request, deadline,
                                                    host::EOutcomeSchema::Transport);
        Check(deniedCall.Code == host::ECode::Denied && !deniedCall.Output &&
              !deniedCall.ExternalCodeMayHaveRun && gate.Child == 0);
        // Reuse the M07 sequence rather than a transport-specific interpreter.
        profile.Invocation.Admit = [](const host::SOffer&, std::uint64_t, void*) noexcept
        { return true; };
        profile.Composition.Plan = [](const host::SCompositionPlan&, std::uint64_t,
                                      void*) noexcept { return true; };
        profile.Composition.Node = [](const host::SCompositionPlan&, std::size_t, std::size_t,
                                      const host::SOffer&, std::uint64_t, void*) noexcept
        { return true; };
        const auto plan = Take(host::ParseCompositionPlan(
            R"({"schema":1,"plan":{"id":"ue.capacity.plan","version":"1.0.0"},)"
            R"("entry":"run","definitions":[{"name":"run","kind":"sequence","nodes":[)"
            R"({"name":"first","contribution":{"id":"ue.capacity.byte_capacity","version":"1.0.0"},)"
            R"("contract":{"id":"ue.capacity.blocks_to_bytes","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}},)"
            R"({"name":"second","contribution":{"id":"ue.capacity.byte_capacity","version":"1.0.0"},)"
            R"("contract":{"id":"ue.capacity.blocks_to_bytes","version":"1.0.0"},)"
            R"("inputs":{"input":{"node":"first","output":"output"}}}],)"
            R"("outputs":{"output":{"node":"second","output":"output"}}}]})"));
        const auto compositionRequest = Take(host::ParseCompositionRequest(
            R"({"schema":1,"plan":{"id":"ue.capacity.plan","version":"1.0.0"},)"
            R"("inputs":{"input":{"type":"uint64","value":"2"}},"timeout_ms":15000})"));
        gate.Child = 0;
        Check(host::ValidateComposition(profile, plan, 1).StructurallyValid && gate.Child == 0);
        const auto composed = host::ComposeRequest(environment, profile, plan, compositionRequest,
                                                   deadline, host::EOutcomeSchema::Transport);
        Check(composed.Status.Code == host::ECode::Ok && composed.Status.Output == 33554432 &&
              composed.Status.External.ConfirmedSuccess == 2 &&
              composed.CompletedLeaves == 2 && composed.ProducerCalls == 0 &&
              composed.Status.Cleanup == host::ECleanup::Complete);
        gate.Child = 0;
        auto failedRequest = compositionRequest;
        failedRequest.Input = Maximum / 4096;
        const auto failed = host::ComposeRequest(environment, profile, plan, failedRequest,
                                                 deadline, host::EOutcomeSchema::Transport);
        Check(failed.Status.Code == host::ECode::InvocationFailed && !failed.Status.Output &&
              failed.Status.External.ConfirmedSuccess == 1 &&
              failed.Status.External.ConfirmedFailure == 1 && failed.FailurePathSize != 0);
        Check(environment.Stop());
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc == 2);
    NativeTests();
    ExternalTests(std::filesystem::absolute(std::filesystem::path{argv[1]}));
    std::cout << "Representative capacity producers: OK\n";
}
