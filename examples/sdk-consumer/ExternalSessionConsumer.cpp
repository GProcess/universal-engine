#include "ExternalSessionFixture.hpp"

namespace
{
    constexpr auto Maximum = std::numeric_limits<std::uint64_t>::max();

    void ProtocolTests()
    {
        std::array<std::byte, 32> scratch{};
        std::array<std::byte, wire::ScalarFrameCapacity> frame{};
        const auto size = Take(wire::EncodeMessage({wire::EMessage::Hello, 0, {}}, scratch, frame));
        constexpr char golden[] = "UEBF\x00\x01\x00\x00\x00\x00\x00\x4c\x00\x16\x00\x11"
                                  "\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00"
                                  "\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00"
                                  "ue.process.interactionue.boundary.bytes\x01\x00\x00\x00"
                                  "\x00\x00\x00\x00\x00";
        const auto bytes = std::as_bytes(std::span{golden}.first(sizeof(golden) - 1));
        Check(size == bytes.size());
        Check(std::equal(bytes.begin(), bytes.end(), frame.begin()));
        Check(Take(wire::DecodeMessage(bytes)).Kind == wire::EMessage::Hello);
        for (std::size_t n = 0; n < size; ++n)
            Check(!wire::DecodeMessage(bytes.first(n)));
        for (const std::size_t index :
             {0, 5, 7, 11, 13, 15, 19, 23, 27, 31, 35, 39, 40, 62, 79, 87})
        {
            auto invalid = frame;
            invalid[index] ^= std::byte{1};
            Check(!wire::DecodeMessage(std::span{invalid}.first(size)));
        }
        Check(!wire::EncodeMessage({wire::EMessage::Hello, 1, {}}, scratch, frame));
        Check(!wire::EncodeMessage({wire::EMessage::Result, 0, boundary::EncodeUInt64(1)}, scratch,
                                   frame));
        Check(!wire::EncodeMessage({wire::EMessage::Failure, 1, boundary::EncodeUInt64(999)},
                                   scratch, frame));
        std::array<std::byte, wire::DescriptionSize> description{};
        const wire::SDescriptionView view{wire::EProfile::Scalar, {2, 3, 4},       {5, 6, 7},
                                          "demo.scalar",          "demo.function", "demo.contract"};
        Check(wire::EncodeDescription(view, description));
        const auto decoded = Take(wire::DecodeDescription(description));
        Check(decoded.Identity == view.Identity && decoded.Kind == view.Kind &&
              decoded.Contract == view.Contract && VersionsEqual(decoded.Version, view.Version) &&
              VersionsEqual(decoded.ContractVersion, view.ContractVersion));
        description[152] = std::byte{1};
        Check(!wire::DecodeDescription(description));
        std::vector<std::byte> catalog(2 + wire::MaxContributions * wire::DescriptionSize);
        catalog[1] = static_cast<std::byte>(wire::MaxContributions);
        Check(Take(wire::CatalogCount(catalog)) == wire::MaxContributions);
        catalog[1] = static_cast<std::byte>(wire::MaxContributions + 1);
        Check(!wire::CatalogCount(catalog));
    }

    void OpenTests(const std::filesystem::path& producer, const std::filesystem::path& marker)
    {
        Definitions definitions;
        ResetMarker(marker);
        const auto prepare = [&]
        {
            return Take(PreparedProcess::Prepare(Spec(producer, {"good", Utf8Path(marker)}),
                                                 ProcessPolicy));
        };
        const auto origin = [] { return Take(ExtensionId::Parse("demo.external")); };
        Gate gate{};
        const SEndpointTransferPolicy transfer{&AllowEndpoint,
                                               const_cast<std::filesystem::path*>(&producer)};
        const auto missingPolicy = ExternalSession::Open(prepare(), origin(), definitions.Views,
                                                         ProcessPolicy, transfer, {}, Control());
        Check(!missingPolicy && !missingPolicy.error().NativeCodeMayHaveRun &&
              Marker(marker).empty());
        const auto missingTransfer = ExternalSession::Open(
            prepare(), origin(), definitions.Views, ProcessPolicy, {}, Policy(gate), Control());
        Check(!missingTransfer && !missingTransfer.error().NativeCodeMayHaveRun &&
              missingTransfer.error().Phase == ESessionOpenPhase::Launch && Marker(marker).empty());
        std::stop_source stopped;
        stopped.request_stop();
        const auto cancelled =
            Open(producer, "good", marker, definitions.Views, gate, Control(stopped.get_token()));
        Check(!cancelled && !cancelled.error().NativeCodeMayHaveRun && Marker(marker).empty());
        gate.Negotiation = false;
        const auto denied = Open(producer, "good", marker, definitions.Views, gate);
        Check(!denied && denied.error().NativeCodeMayHaveRun &&
              denied.error().Error == std::errc::permission_denied &&
              Marker(marker).find('H') == std::string::npos);
        for (const auto* mode : {"duplicate", "profile", "padding", "contract", "count",
                                 "incomplete", "version", "unsolicited"})
        {
            ResetMarker(marker);
            Gate allowed{};
            const auto bad = Open(producer, mode, marker, definitions.Views, allowed);
            Check(!bad && bad.error().NativeCodeMayHaveRun && !bad.error().CleanupError);
            Check(Marker(marker) == "SH");
        }
        ResetMarker(marker);
        Gate missing{};
        const std::array incomplete{definitions.Pure};
        const auto unavailable = Open(producer, "good", marker, incomplete, missing);
        Check(!unavailable && unavailable.error().Error == make_error_code(EErrorCode::NotFound));
        Gate ambiguous{};
        const std::array duplicate{definitions.Pure, definitions.Pure, definitions.Protected};
        const auto ambiguousResult = Open(producer, "good", marker, duplicate, ambiguous);
        Check(!ambiguousResult &&
              ambiguousResult.error().Error == make_error_code(EErrorCode::Ambiguous));
    }

    void InvocationTests(const std::filesystem::path& producer, const std::filesystem::path& marker)
    {
        Definitions definitions;
        Gate gate{};
        ResetMarker(marker);
        auto session = Take(Open(producer, "good", marker, definitions.Views, gate));
        Check(session->IsActive() && session->ProcessId() == gate.Child && gate.Negotiations == 2);
        Check(session->Entries().size() == 2 && Take(session->Discover()).size() == 2);
        Check(Marker(marker) == "SH");
        const auto pure = Bind(*session, definitions.Pure, "demo.scalar");
        const auto protectedBinding = Bind(*session, definitions.Protected, "demo.protected");
        Check(pure.Contribution().Descriptor().Origin() &&
              pure.Contribution().Descriptor().Origin()->Text() == "demo.external");
        Check(Take(ResolveAutomatic(session->Entries(), {definitions.Pure}))
                  .Contribution.Descriptor()
                  .Id()
                  .Text() == "demo.scalar");
        std::uint64_t value = 41;
        const auto inputs = Inputs(definitions, value);
        const auto invoke = [&](SInteractionControl control = Control())
        { return session->Invoke(pure, inputs, Policy(gate), InvokePolicy, control); };
        Check(Refused(session->Invoke(pure, inputs, Policy(gate), {}, Control())));
        Check(Refused(session->Invoke(pure, inputs, {}, InvokePolicy, Control())));
        Check(Refused(session->Invoke(pure, {}, Policy(gate), InvokePolicy, Control())));
        Check(Refused(
            session->Invoke(protectedBinding, inputs, Policy(gate), InvokePolicy, Control())));
        Gate otherGate{};
        auto other = Take(Open(producer, "good", {}, definitions.Views, otherGate));
        Check(Refused(other->Invoke(pure, inputs, Policy(otherGate), InvokePolicy, Control())));
        Check(other->Close());
        gate.Invocation = false;
        Check(Refused(invoke()));
        gate.Invocation = true;
        value = 0;
        Check(Refused(invoke()));
        value = 41;
        std::stop_source stopped;
        stopped.request_stop();
        Check(Refused(invoke(Control(stopped.get_token()))));
        Check(Refused(invoke({{}, execution::MonotonicClock::now()})));
        Check(Marker(marker) == "SH");
        gate.Expected = &pure.Contribution().Descriptor();
        Check(OutputIs(invoke(), 42));
        value = Maximum;
        const auto failure = invoke();
        Check(!failure && failure.error().Outcome == EExternalOutcome::ConfirmedFailure &&
              failure.error().RemoteFailure == wire::ERemoteFailure::ExecutionFailed);
        value = Maximum - 1;
        const auto invalid = invoke();
        Check(!invalid && invalid.error().Outcome == EExternalOutcome::ConfirmedSuccess);
        value = 41;
        Check(OutputIs(invoke(), 42));
        Check(session->IsActive() && Marker(marker) == "SHIIII");

        std::latch entered{1}, proceed{1};
        gate.Entered = &entered;
        gate.Proceed = &proceed;
        std::jthread worker{[&] { Check(OutputIs(invoke(), 42)); }};
        entered.wait();
        const auto concurrent = invoke();
        Check(Refused(concurrent) &&
              concurrent.error().Failure.Error == std::errc::device_or_resource_busy);
        const auto close = session->Close();
        Check(!close && close.error() == std::errc::device_or_resource_busy);
        proceed.count_down();
        worker.join();
        gate.Entered = nullptr;
        gate.Proceed = nullptr;
        gate.Expected = &protectedBinding.Contribution().Descriptor();
        Check(Marker(marker) == "SHIIIII");

        std::size_t calls = 0;
        const auto properties = definitions.ProtectedDeclarations.Properties();
        auto operation =
            Take(authority::ProtectedOperation::Create<Target, std::uint64_t, std::uint64_t,
                                                       &CheckTarget, &ExecuteEffect>(
                std::cref(definitions.ProtectedDeclarations), std::cref(properties[0]),
                Value::Make<Target>(Target{&calls})));
        const std::array requirements{std::cref(properties[1])};
        const std::array mappings{authority::SEffectBinding{std::ref(operation), requirements}};
        const auto effects =
            Take(authority::EffectBindings::Create(protectedBinding.Contribution(), mappings));
        const auto grant =
            Take(authority::AuthorityGrant::Issue(std::cref(operation), std::cref(properties[1])));
        const std::array scope{std::cref(grant)};
        const auto effect = [&]
        {
            return session->InvokeProtected(protectedBinding, inputs, Policy(gate), effects, scope,
                                            ProtectedPolicy, Control());
        };
        Check(Refused(session->InvokeProtected(protectedBinding, inputs, Policy(gate), effects, {},
                                               ProtectedPolicy, Control())));
        Check(calls == 0 && Marker(marker) == "SHIIIII");
        Check(OutputIs(effect(), 83) && calls == 1);
        value = 77;
        const auto residual = effect();
        Check(!residual && residual.error().Outcome == EExternalOutcome::ConfirmedFailure &&
              calls == 2);
        Check(Marker(marker) == "SHIIIIIIEIE");
        Check(session->Close() && session->ProcessId() == 0 && session->Close());
        Check(Refused(invoke()));
    }

    void Interrupted(const std::filesystem::path& producer)
    {
        Definitions definitions;
        for (const auto value : {Maximum - 2, Maximum - 3, Maximum - 4, Maximum - 5, Maximum - 6})
        {
            Gate gate{};
            auto session = Take(Open(producer, "good", {}, definitions.Views, gate));
            const auto binding = Bind(*session, definitions.Pure, "demo.scalar");
            const auto inputs = Inputs(definitions, value);
            const auto result =
                session->Invoke(binding, inputs, Policy(gate), InvokePolicy, Control());
            Check(!result && result.error().Outcome == EExternalOutcome::Indeterminate);
            Check(!session->IsActive() && session->Entries().empty());
            Check(Refused(session->Invoke(binding, inputs, Policy(gate), InvokePolicy, Control())));
            if (value == Maximum - 4)
            {
                const auto exit = Take(session->WaitExit(Control().Deadline));
                Check(exit && *exit == SProcessExit{EProcessExitKind::NativeExitCode, 0});
                Check(session->ProcessId() != 0);
            }
            Check(session->Close() && session->ProcessId() == 0 && session->Close());
        }
        Gate stalled{};
        auto session = Take(Open(producer, "stall", {}, definitions.Views, stalled));
        const auto pure = Bind(*session, definitions.Pure, "demo.scalar");
        const std::uint64_t input = 41;
        const auto result =
            session->Invoke(pure, Inputs(definitions, input), Policy(stalled), InvokePolicy,
                            {{}, execution::MonotonicClock::now() + std::chrono::seconds{2}});
        Check(!result && result.error().Outcome == EExternalOutcome::Indeterminate &&
              result.error().Failure.Error == std::errc::timed_out && !session->IsActive());
        Check(session->Close());

        // Repeat the protected interruption/cleanup race without sleeping
        // or weakening the requirement to confirm and release the child.
        for (unsigned int attempt = 0; attempt < 24; ++attempt)
        {
            const unsigned int scenario = attempt % 3;
            Gate gate{};
            auto child = Take(Open(producer, "good", {}, definitions.Views, gate));
            const auto binding = Bind(*child, definitions.Protected, "demo.protected");
            std::size_t calls = 0;
            std::stop_source cancelled;
            const auto properties = definitions.ProtectedDeclarations.Properties();
            auto operation =
                Take(authority::ProtectedOperation::Create<Target, std::uint64_t, std::uint64_t,
                                                           &CheckTarget, &ExecuteEffect>(
                    std::cref(definitions.ProtectedDeclarations), std::cref(properties[0]),
                    Value::Make<Target>(Target{&calls, scenario == 1 ? &cancelled : nullptr})));
            const std::array requirements{std::cref(properties[1])};
            const std::array mappings{authority::SEffectBinding{std::ref(operation), requirements}};
            const auto effects =
                Take(authority::EffectBindings::Create(binding.Contribution(), mappings));
            const auto grant = Take(
                authority::AuthorityGrant::Issue(std::cref(operation), std::cref(properties[1])));
            const std::array scope{std::cref(grant)};
            gate.Effect = scenario != 0;
            const std::uint64_t value = scenario == 2 ? 78 : 41;
            const auto interrupted =
                child->InvokeProtected(binding, Inputs(definitions, value), Policy(gate), effects,
                                       scope, ProtectedPolicy, Control(cancelled.get_token()));
            Check(!interrupted && interrupted.error().Outcome == EExternalOutcome::Indeterminate &&
                  !child->IsActive() && calls == (scenario == 0 ? 0U : 1U));
            Check(child->Close());
            Check(child->ProcessId() == 0);
        }
    }
    void ExitRaces(const std::filesystem::path& producer)
    {
        // Peer EOF and native process collection are independent observations.
        // Exercise the natural-exit / cleanup race without a sleep-based oracle.
        Definitions definitions;
        for (std::size_t iteration = 0; iteration < 32; ++iteration)
        {
            Gate gate{};
            auto session = Take(Open(producer, "good", {}, definitions.Views, gate));
            const auto binding = Bind(*session, definitions.Pure, "demo.scalar");
            const std::uint64_t value = Maximum - 4;
            const auto result = session->Invoke(binding, Inputs(definitions, value), Policy(gate),
                                                InvokePolicy, Control());
            Check(!result && result.error().Outcome == EExternalOutcome::Indeterminate);
            const auto observed = Take(session->ObserveExit());
            if (observed)
                Check(*observed == SProcessExit{EProcessExitKind::NativeExitCode, 0});
            Check(session->Close());
            Check(session->ProcessId() == 0);
        }
    }
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc == 3);
    const auto producer = std::filesystem::absolute(std::filesystem::path{argv[1]});
    const auto marker = std::filesystem::absolute(std::filesystem::path{argv[2]});
    ProtocolTests();
    OpenTests(producer, marker);
    InvocationTests(producer, marker);
    Interrupted(producer);
    ExitRaces(producer);
    ResetMarker(marker);
    std::cout << "External session and independent contributions: OK\n";
}
