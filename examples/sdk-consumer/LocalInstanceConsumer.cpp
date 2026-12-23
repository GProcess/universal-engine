#include <ue/instance/LocalSession.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <latch>
#include <source_location>
#include <thread>
#include <type_traits>

#if defined(UE_LOCAL_INSTANCE_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue;
    using namespace ue::instance;
    using namespace ue::authority;
    using namespace ue::contract;
    using namespace ue::contributions;
    using namespace ue::information;
    using namespace ue::invocation;
    namespace native = ue::instance::detail;
    namespace fs = std::filesystem;

    static_assert(!std::is_copy_constructible_v<LocalListener>);
    static_assert(!std::is_move_constructible_v<LocalSession>);

    template <typename T>
    void Check(const T& condition, std::source_location where = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Local instance check failed at line " << where.line() << '\n';
            if constexpr (requires { condition.error().message(); })
                std::cerr << condition.error().message() << '\n';
            else if constexpr (requires { condition.error().Error.message(); })
                std::cerr << condition.error().Error.message() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> value)
    {
        Check(value);
        return std::move(*value);
    }

#if defined(_WIN32) || defined(__linux__)
    constexpr wire::SDescriptionView Description{
        wire::EProfile::ProtectedScalar, {1, 0, 0},       {1, 0, 0},
        "demo.instance.scalar",          "demo.function", "demo.instance.contract"};

    // Test fixture only. Real pairwise secrets must be independently provisioned.
    PairwiseSecret TestSecret()
    {
        PairwiseSecret secret{};
        secret.fill(std::byte{0x71});
        return secret;
    }

    execution::Deadline Deadline()
    {
        return execution::MonotonicClock::now() + std::chrono::seconds{12};
    }

    void CryptoControls()
    {
        PairwiseSecret key{};
        std::fill_n(key.begin(), 20, std::byte{0x0b});
        constexpr std::string_view text = "Hi There";
        const auto mac = Take(native::Mac(key, std::as_bytes(std::span{text.data(), text.size()})));
        const auto hex = native::Hex(mac);
        Check(std::string_view(hex.data(), hex.size()) ==
              "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
        Check(native::EqualMac(mac, mac));
        auto changed = mac;
        changed.back() ^= std::byte{1};
        Check(!native::EqualMac(mac, changed));
        Check(!native::Mac({}, std::as_bytes(std::span{text.data(), text.size()})));
        Check(!NewInstance({}));
        Identity logical{};
        logical[0] = std::byte{1};
        const auto first = Take(NewInstance(logical));
        const auto second = Take(NewInstance(logical));
        Check(first.Logical == second.Logical && first.Process == second.Process &&
              first.Incarnation != second.Incarnation);
        native::Description canonical{};
        Check(wire::EncodeDescription(Description, canonical));
        auto transcript = native::MakeTranscript(first, second, first.Incarnation,
                                                 second.Incarnation, canonical, 2);
        const auto challenge = Take(native::Proof(key, transcript, native::EMessage::Challenge));
        const auto proof = Take(native::Proof(key, transcript, native::EMessage::Proof));
        const auto finish = Take(native::Proof(key, transcript, native::EMessage::Finish));
        Check(challenge != proof && proof != finish && challenge != finish);
        auto changedNonce = second.Incarnation;
        changedNonce.back() ^= std::byte{1};
        auto changedTranscript =
            native::MakeTranscript(first, second, first.Incarnation, changedNonce, canonical, 2);
        Check(Take(native::Proof(key, changedTranscript, native::EMessage::Proof)) != proof);
        auto quotaTranscript = native::MakeTranscript(first, second, first.Incarnation,
                                                      second.Incarnation, canonical, 3);
        Check(Take(native::Proof(key, quotaTranscript, native::EMessage::Proof)) != proof);
        const auto publication = Take(EncodePublication(first));
        Check(Take(DecodePublication(publication)) == first);
        for (std::size_t length = 0; length < publication.size(); ++length)
            Check(!DecodePublication(std::span{publication}.first(length)));
        auto invalid = publication;
        invalid[5] = std::byte{2};
        Check(!DecodePublication(invalid));
        invalid = publication;
        std::fill(invalid.begin() + 8, invalid.begin() + 40, std::byte{0});
        Check(!DecodePublication(invalid));
        Check(!EncodePublication({}));
        auto listener = Take(LocalListener::Open(first));
        Check(Take(listener.Publish()) == first);
        Check(!LocalListener::Open(first));
        Check(!Connect(first, second, Deadline())); // same process is not an independent peer.
        auto distant = second;
        distant.Process = first.Process ^ 0x80000000U;
        Check(!Connect(first, distant, execution::Deadline::max()));
        auto remote = second;
        remote.Process = first.Process ^ 0x80000000U;
        Check(!listener.Accept(remote, execution::MonotonicClock::now()));
        Check(!listener.Publish());
    }

    // Only the controlled qualification uses an atomic public descriptor file.
    // The test directory is supplied by its trusted orchestrator; no secrets are written.
    void Publish(const fs::path& directory, bool server, const SInstance& instance)
    {
        const auto name = directory / (server ? "server" : "client");
        const auto temporary = directory / (server ? "server.tmp" : "client.tmp");
        const auto bytes = Take(EncodePublication(instance));
        {
            std::ofstream output{temporary, std::ios::binary};
            output.write(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<std::streamsize>(bytes.size()));
            output.close();
            Check(output);
        }
        fs::rename(temporary, name);
    }

    SInstance Discover(const fs::path& directory, bool server)
    {
        const auto name = directory / (server ? "client" : "server");
        const auto deadline = Deadline();
        Publication bytes{};
        std::ifstream input;
        // A newly renamed fixture can briefly be inaccessible on Windows.
        // Retry only acquisition; malformed complete publications still fail.
        do
        {
            input.clear();
            input.open(name, std::ios::binary);
            if (input)
            {
                input.read(reinterpret_cast<char*>(bytes.data()),
                           static_cast<std::streamsize>(bytes.size()));
                if (input)
                    break;
                input.close();
            }
            if (execution::MonotonicClock::now() >= deadline)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
        } while (true);
        Check(input && input.peek() == std::char_traits<char>::eof());
        return Take(DecodePublication(bytes));
    }

    struct SGate
    {
        SInstance Local;
        SInstance Peer;
        bool Initial = true;
        bool Final = true;
        bool Invocation = true;
        std::latch* Entered = nullptr;
        std::latch* Proceed = nullptr;
    };

    bool Allow(const SInstance& local, const SInstance& peer,
               const wire::SDescriptionView& selected, EPhase phase, void* context) noexcept
    {
        auto& gate = *static_cast<SGate*>(context);
        if (local != gate.Local || peer != gate.Peer || selected.Identity != Description.Identity ||
            selected.Contract != Description.Contract)
            return false;
        if (phase == EPhase::Initial)
            return gate.Initial;
        if (phase == EPhase::Authenticated)
            return gate.Final;
        if (gate.Entered)
        {
            gate.Entered->count_down();
            gate.Proceed->wait();
        }
        return gate.Invocation;
    }

    NativeRepresentation Representation()
    {
        const auto semantic = Take(SemanticTypeDescriptor::Create(
            Take(SemanticTypeId::Parse("demo.instance.scalar_value")), {1, 0, 0}));
        return Take(
            NativeRepresentation::Create<std::uint64_t>(Take(RepresentationDescriptor::Create(
                Take(RepresentationId::Parse("demo.instance.u64")), {1, 0, 0}, semantic))));
    }

    ContractSignature Signature(const NativeRepresentation& rep)
    {
        return Take(ContractSignature::Create(
            Take(ContractDescriptor::Create(Take(ContractId::Parse(Description.Contract)),
                                            {1, 0, 0})),
            {Take(InformationRequirement::Create("input", std::cref(rep),
                                                 EInformationPresence::Required))},
            {Take(InformationRequirement::Create("output", std::cref(rep),
                                                 EInformationPresence::Required))}));
    }

    struct STarget
    {
        std::size_t* Calls;
        std::stop_source* Stop = nullptr;
    };

    TResult<void> CheckTarget(const STarget& target)
    {
        if (!target.Calls)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return {};
    }

    TResult<void> Execute(STarget& target, const std::uint64_t& input, std::uint64_t& output)
    {
        ++*target.Calls;
        output = input + 1;
        if (target.Stop)
            target.Stop->request_stop();
        return {};
    }

    struct SCallState
    {
        const ProtectedOperation& Operation;
        const NativeRepresentation& Rep;
        AuthorityRevoker* Revoker;
    };

    TResult<void> Behavior(ValueView state, ArgumentSequenceView args,
                           ProtectedEffectAccess& access, InvocationOutputWriter& writer)
    {
        const auto* call = state.TryGet<SCallState>();
        if (!call || args.size() != 1)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        const auto* input = args[0].Value.NativeView().TryGet<std::uint64_t>();
        if (!input)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        if (call->Revoker)
        {
            if (const auto revoked = call->Revoker->Revoke(); !revoked)
                return revoked;
        }
        std::uint64_t output = 0;
        if (const auto effect = access.Perform(call->Operation, ValueView::Borrow(*input),
                                               MutableValueView::Borrow(output));
            !effect)
            return effect;
        auto value = SemanticValue::Bind(call->Rep, Value::Make<std::uint64_t>(output));
        if (!value)
            return std::unexpected(value.error());
        return writer.Add("output", std::move(*value));
    }

    TResult<void> Admit(const ContributionBinding&, const ProtectedInvocationEndpoint&,
                        ArgumentSequenceView, AuthorityScopeView, SArgumentValidationPolicy)
    {
        return {};
    }

    struct SFixture
    {
        NativeRepresentation Rep = Representation();
        ContractSignature Sig = Signature(Rep);
        ContractDeclarations Declarations = Take(ContractDeclarations::Create(
            Sig.Descriptor(),
            {Take(ContractProperty::Create(Take(ContractPropertyId::Parse("demo.instance.effect")),
                                           EContractPropertyKind::Effect)),
             Take(ContractProperty::Create(
                 Take(ContractPropertyId::Parse("demo.instance.authority")),
                 EContractPropertyKind::AuthorityRequirement))},
            {EDeclarationCoverage::Complete, EDeclarationCoverage::Complete}));
        ContractView Contract =
            Take(ContractView::Create(Sig, {std::nullopt, std::cref(Declarations)}));
        ContributionDescriptor Descriptor = Take(ContributionDescriptor::Create(
            Take(ContributionId::Parse(Description.Identity)), Description.Version,
            Take(ContributionKindId::Parse(Description.Kind))));
        ContributionView Contribution = Take(ContributionView::Create(Descriptor, Contract));
        ContributionBinding Binding = Take(ContributionBinding::Create(Contract, Contribution));
        std::size_t Calls = 0;
        std::stop_source Stop;
        ProtectedOperation Operation;
        std::array<std::reference_wrapper<const ContractProperty>, 1> Requirements;
        std::array<SEffectBinding, 1> Mappings;
        EffectBindings Effects;

        explicit SFixture(bool disconnect)
            : Operation(Take(ProtectedOperation::Create<STarget, std::uint64_t, std::uint64_t,
                                                        &CheckTarget, &Execute>(
                  Declarations, Declarations.Properties()[0],
                  Value::Make<STarget>(STarget{&Calls, disconnect ? &Stop : nullptr})))),
              Requirements{std::cref(Declarations.Properties()[1])},
              Mappings{SEffectBinding{std::ref(Operation), Requirements}},
              Effects(Take(EffectBindings::Create(Contribution, Mappings)))
        {
        }

        SFixture(const SFixture&) = delete;
        SFixture& operator=(const SFixture&) = delete;
    };

    void RawInvoke(boundary::FramedEndpoint& channel, execution::Deadline deadline,
                   std::uint64_t id)
    {
        std::array<std::byte, 16> request{};
        boundary::detail::WriteUnsigned(std::span{request}.first(8), id);
        boundary::detail::WriteUnsigned(std::span{request}.last(8), 41);
        Check(native::Send(channel, native::EMessage::Invoke, request, deadline, {}).Stop ==
              execution::ETransferStop::Completed);
    }

    bool AuthenticationFailure(std::string_view scenario)
    {
        return scenario == "wrong-key" || scenario == "wrong-pid" || scenario == "stale" ||
               scenario == "version" || scenario == "initial-denial" || scenario == "final-denial";
    }

    template <typename Work> void Measure(std::string_view label, Work work)
    {
#if defined(UE_LOCAL_INSTANCE_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            ue::benchmarks::AllocationScope tracking{stats};
            work();
        }
        Check(stats.Allocations == stats.Deallocations);
        std::cout << label << ": allocations=" << stats.Allocations
                  << ", bytes=" << stats.RequestedBytes << ", deallocations=" << stats.Deallocations
                  << '\n';
#else
        const auto start = execution::MonotonicClock::now();
        work();
        const auto elapsed = execution::MonotonicClock::now() - start;
        std::cout << label << ": ns="
                  << std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count() << '\n';
#endif
    }

    void DirectClient(boundary::LocalEndpoint endpoint, const SInstance& local,
                      const SInstance& peer, const PairwiseSecret& key, SLocalPolicy policy,
                      SLocalLimits limits, const ContributionBinding& binding)
    {
        native::Description canonical{};
        Check(wire::EncodeDescription(Description, canonical));
        Check(native::ValidLimits(limits) && native::Nonzero(key));
        Check(native::CheckNative(endpoint.Native(), local, peer, false));
        Check(native::Allowed(policy, local, peer, canonical, EPhase::Initial));
        boundary::FramedEndpoint channel{std::move(endpoint), native::BodyLimit};
        Check(
            native::Authenticate(channel, local, peer, false, canonical, key, policy, limits, {}));
        Check(native::Matches(canonical, binding));
        Check(native::Allowed(policy, local, peer, canonical, EPhase::Invocation));
        const auto contract = binding.RequestedContract();
        const std::uint64_t input = 41;
        const std::array inputs{
            Take(native::Argument(*contract.Signature().FindInput("input"), input))};
        Check(contract.ValidateBefore(inputs));
        RawInvoke(channel, limits.Deadline, 1);
        std::vector<std::byte> storage;
        const auto result = Take(native::Receive(channel, storage, limits.Deadline, {}));
        Check(result.Kind == native::EMessage::Result &&
              boundary::detail::ReadUnsigned(result.Bytes.first(8)) == 1);
        const auto value = boundary::detail::ReadUnsigned(result.Bytes.last(8));
        const std::array outputs{
            Take(native::Argument(*contract.Signature().FindOutput("output"), value))};
        Check(value == 42 && contract.ValidateAfter(inputs, outputs));
        channel.Close();
    }

    void Peer(bool server, const fs::path& directory, std::string_view scenario)
    {
        Identity logical{};
        logical[0] = server ? std::byte{1} : std::byte{2};
        const auto local = Take(NewInstance(logical));
        std::optional<LocalListener> listener;
        if (server)
        {
            listener.emplace(Take(LocalListener::Open(local)));
            Publish(directory, true, Take(listener->Publish()));
        }
        else
            Publish(directory, false, local);
        auto peer = Discover(directory, server);
        Check(peer.Logical[0] == (server ? std::byte{2} : std::byte{1}));
        if (!server && scenario == "wrong-pid")
            peer.Process ^= 0x80000000U;
        auto connected =
            server ? listener->Accept(peer, Deadline()) : Connect(local, peer, Deadline());
        if (server)
            Check(!listener->Publish());
        if (scenario == "wrong-pid" && (!server || !connected))
        {
            Check(!connected);
            return;
        }
        auto endpoint = Take(std::move(connected));
        if (!server && scenario == "stale")
            peer.Incarnation.back() ^= std::byte{1};
        auto key = TestSecret();
        if (!server && scenario == "wrong-key")
            key[0] ^= std::byte{1};
        auto selected = Description;
        if (!server && scenario == "version")
            selected.ContractVersion = {2, 0, 0};
        SGate gate{local, peer};
        if (server && scenario == "initial-denial")
            gate.Initial = false;
        if (server && scenario == "final-denial")
            gate.Final = false;
        const SLocalPolicy policy{&Allow, &gate};
        const bool multiple = scenario == "quota" || scenario == "replay";
        const SLocalLimits limits{multiple ? 2U : 1U,
                                  scenario == "expiry"
                                      ? execution::MonotonicClock::now() + std::chrono::seconds{2}
                                      : Deadline()};
        SFixture fixture{scenario == "disconnect"};

        if (!server && (scenario == "bench-direct" || scenario == "bench-engine"))
        {
            if (scenario == "bench-direct")
                Measure("Direct authenticated local interaction",
                        [&]
                        {
                            DirectClient(std::move(endpoint), local, peer, key, policy, limits,
                                         fixture.Binding);
                        });
            else
                Measure("Engine authenticated local interaction",
                        [&]
                        {
                            auto session =
                                Take(LocalSession::Open(std::move(endpoint), local, peer, false,
                                                        selected, key, policy, limits));
                            Check(Take(session->Invoke(fixture.Binding, 41, policy)) == 42);
                            Check(session->Close());
                        });
            return;
        }

        if (!server && (scenario == "replay" || scenario == "malformed"))
        {
            native::Description canonical{};
            Check(wire::EncodeDescription(selected, canonical));
            boundary::FramedEndpoint channel{std::move(endpoint), native::BodyLimit};
            Check(native::Authenticate(channel, local, peer, false, canonical, key, policy, limits,
                                       {}));
            std::vector<std::byte> bytes;
            if (scenario == "replay")
            {
                RawInvoke(channel, limits.Deadline, 1);
                const auto reply = Take(native::Receive(channel, bytes, limits.Deadline, {}));
                Check(reply.Kind == native::EMessage::Result);
                RawInvoke(channel, limits.Deadline, 1);
            }
            else
            {
                std::array<std::byte, 16> invalid{};
                Check(native::Send(channel, native::EMessage::Result, invalid, limits.Deadline, {})
                          .Stop == execution::ETransferStop::Completed);
            }
            Check(!native::Receive(channel, bytes, limits.Deadline, {}));
            return;
        }

        auto opened = LocalSession::Open(std::move(endpoint), local, peer, server, selected, key,
                                         policy, limits);
        if (AuthenticationFailure(scenario))
        {
            Check(!opened && fixture.Calls == 0);
            return;
        }
        auto session = Take(std::move(opened));
        Check(session->IsActive());
        if (server)
        {
            auto authority =
                Take(SControlledAuthority::Issue(fixture.Operation, fixture.Requirements[0]));
            const std::array grants{std::cref(authority.Grant)};
            const auto scope =
                scenario == "no-grant" ? AuthorityScopeView{} : AuthorityScopeView{grants};
            SCallState state{fixture.Operation, fixture.Rep,
                             scenario == "revoked" ? &authority.Revoker : nullptr};
            const auto behavior = Take(ProtectedInvocationEndpoint::Create(
                fixture.Effects, &Behavior, ValueView::Borrow(state)));
            if (scenario == "invocation-denial")
                gate.Invocation = false;
            const auto serve = [&]
            {
                return session->ServeOne(fixture.Binding, behavior, scope, {.Admit = &Admit},
                                         policy, fixture.Stop.get_token());
            };
            const auto first = serve();
            if (scenario == "no-grant" || scenario == "invocation-denial")
                Check(first && first->Outcome == EOutcome::NotDispatched && fixture.Calls == 0);
            else if (scenario == "revoked")
                Check(first && first->Outcome == EOutcome::Indeterminate && fixture.Calls == 0);
            else if (scenario == "disconnect")
                Check(!first && first.error().Outcome == EOutcome::Indeterminate &&
                      fixture.Calls == 1);
            else if (scenario == "malformed" || scenario == "expiry")
                Check(!first && first.error().Outcome == EOutcome::NotDispatched &&
                      fixture.Calls == 0);
            else
            {
                Check(first && first->Outcome == EOutcome::ConfirmedSuccess && fixture.Calls == 1);
                if (scenario == "replay")
                {
                    const auto duplicate = serve();
                    Check(!duplicate && duplicate.error().Outcome == EOutcome::NotDispatched &&
                          fixture.Calls == 1);
                }
                else if (scenario == "quota")
                {
                    Check(Take(serve()).Outcome == EOutcome::ConfirmedSuccess &&
                          fixture.Calls == 2);
                    Check(!serve() && fixture.Calls == 2);
                }
            }
        }
        else
        {
            if (scenario == "expiry")
                std::this_thread::sleep_until(limits.Deadline + std::chrono::milliseconds{5});
            if (scenario == "concurrent")
            {
                std::latch entered{1}, proceed{1};
                gate.Entered = &entered;
                gate.Proceed = &proceed;
                std::jthread worker{
                    [&] { Check(Take(session->Invoke(fixture.Binding, 41, policy)) == 42); }};
                entered.wait();
                const auto busy = session->Invoke(fixture.Binding, 41, policy);
                Check(!busy && busy.error().Error == std::errc::device_or_resource_busy);
                Check(!session->Close());
                proceed.count_down();
                worker.join();
                gate.Entered = nullptr;
                gate.Proceed = nullptr;
            }
            else
            {
                const auto result = session->Invoke(fixture.Binding, 41, policy);
                if (scenario == "no-grant" || scenario == "invocation-denial" ||
                    scenario == "expiry")
                    Check(!result && result.error().Outcome == EOutcome::NotDispatched);
                else if (scenario == "revoked" || scenario == "disconnect")
                    Check(!result && result.error().Outcome == EOutcome::Indeterminate);
                else
                {
                    Check(result && *result == 42);
                    if (scenario == "quota")
                    {
                        Check(Take(session->Invoke(fixture.Binding, 41, policy)) == 42);
                        Check(!session->Invoke(fixture.Binding, 41, policy));
                    }
                }
            }
            Check(fixture.Calls == 0); // All effects execute in the other instance.
        }
        Check(session->Close());
        Check(!session->IsActive());
    }
#endif
} // namespace

int main(int argc, char** argv)
{
#if defined(_WIN32) || defined(__linux__)
    if (argc == 2 && std::string_view(argv[1]) == "controls")
    {
        CryptoControls();
        return EXIT_SUCCESS;
    }
    Check(argc == 4);
    const std::string_view role = argv[1];
    Check(role == "server" || role == "client");
    Peer(role == "server", argv[2], argv[3]);
#else
    (void)argc;
    (void)argv;
    Check(!NewInstance({}));
#endif
    return EXIT_SUCCESS;
}
