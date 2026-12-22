#include "ExternalSessionFixture.hpp"

#if defined(UE_EXTERNAL_SESSION_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>

namespace
{
    constexpr std::size_t Samples = 7;
    constexpr std::size_t Repetitions = 64;

    // Specialized direct composition for the exact independent two-entry fixture.
    // Uses the same process, framing, codec, admission and M03 pipelines.
    class Reference final
    {
    public:
        Reference(ExternalProcess child, boundary::LocalEndpoint channel, ExtensionId origin)
            : Child(std::move(child)), Channel(std::move(channel), wire::BodyLimit),
              Origin(std::move(origin))
        {
        }

        static auto Open(PreparedProcess prepared, ExtensionId origin,
                         const Definitions& definitions, const std::filesystem::path& producer,
                         Gate& gate)
        {
            auto pair = Take(boundary::LocalEndpoint::CreatePair());
            auto child = Take(ExternalProcess::LaunchWithEndpoint(
                std::move(prepared), ProcessPolicy, std::move(pair[1]),
                {&AllowEndpoint, const_cast<std::filesystem::path*>(&producer)}));
            auto session = std::make_unique<Reference>(std::move(child), std::move(pair[0]),
                                                       std::move(origin));
            const auto control = Control();
            Check(AuthorizeSession(session->Child, session->Origin, nullptr,
                                   ESessionAdmissionPhase::Negotiation, &gate));
            session->Send({wire::EMessage::Hello, 0, {}}, control);
            const auto reply = session->Receive(control);
            Check(reply.Kind == wire::EMessage::Catalog && reply.Request == 0);
            Check(Take(wire::CatalogCount(reply.Payload)) == 2);
            Check(AuthorizeSession(session->Child, session->Origin, nullptr,
                                   ESessionAdmissionPhase::Negotiation, &gate));
            for (std::size_t i = 0; i < 2; ++i)
            {
                const auto description = Take(wire::DecodeDescription(
                    reply.Payload.subspan(2 + i * wire::DescriptionSize, wire::DescriptionSize)));
                const auto contract = definitions.Views[i];
                Check(contract.CheckAssociations() && CompareContracts(contract, contract));
                Check(description.Identity == (i == 0 ? "demo.scalar" : "demo.protected") &&
                      description.Kind == "demo.function" &&
                      description.Profile ==
                          (i == 0 ? wire::EProfile::Scalar : wire::EProfile::ProtectedScalar) &&
                      VersionsEqual(description.Version, {1, 0, 0}) &&
                      description.Contract == contract.Signature().Descriptor().Id().Text() &&
                      VersionsEqual(description.ContractVersion,
                                    contract.Signature().Descriptor().Version()));
                session->Descriptors[i].emplace(Take(ContributionDescriptor::Create(
                    Take(ContributionId::Parse(description.Identity)), description.Version,
                    Take(ContributionKindId::Parse(description.Kind)), session->Origin)));
                Check(session->Catalog.Register(
                    Take(ContributionView::Create(std::cref(*session->Descriptors[i]), contract)),
                    EContributionAvailability::Available));
            }
            return session;
        }

        ContributionBinding BindEntry(ContractView contract, std::string_view identity) const
        {
            const auto entry = Take(ResolveExplicit(
                Catalog.Entries(), Take(ContributionId::Parse(identity)), {1, 0, 0}, {contract}));
            return Take(ContributionBinding::Create(contract, entry.Contribution));
        }

        InvocationResult Run(const ContributionBinding& binding, ArgumentSequenceView inputs,
                             Gate& gate, const authority::EffectBindings* effects = nullptr,
                             authority::AuthorityScopeView scope = {})
        {
            Check(binding.CheckAssociations());
            const auto* descriptor = &binding.Contribution().Descriptor();
            Check(descriptor == &*Descriptors[effects ? 1 : 0]);
            State state{*this, binding, gate, Control(),
                        effects ? &effects->Bindings().front().Operation.get() : nullptr};
            if (effects)
            {
                std::uint64_t request = 0, response = 0;
                Check(state.Effect->CheckRequest(ValueView::Borrow(request),
                                                 MutableValueView::Borrow(response)));
                const auto endpoint = Take(ProtectedInvocationEndpoint::Create(
                    *effects, &Protected, ValueView::Borrow(state)));
                return invocation::InvokeProtected(binding, endpoint, inputs, scope,
                                                   ProtectedPolicy);
            }
            const auto endpoint = Take(InvocationEndpoint::Create(binding.Contribution(), &Pure,
                                                                  ValueView::Borrow(state)));
            return invocation::Invoke(binding, endpoint, inputs, InvokePolicy);
        }

        void Close()
        {
            Channel.Close();
            Check(Child.Cleanup());
            Check(Child.Release());
        }

    private:
        struct State
        {
            Reference& Session;
            const ContributionBinding& Binding;
            Gate& Admission;
            SInteractionControl Control;
            const authority::ProtectedOperation* Effect;
        };

        void Send(wire::SMessageView message, SInteractionControl control)
        {
            std::array<std::byte, 19> scratch{};
            std::array<std::byte, wire::ScalarFrameCapacity> frame{};
            const auto size = Take(wire::EncodeMessage(message, scratch, frame));
            Check(Channel.Send(std::span{frame}.first(size), control.Stop, control.Deadline).Stop ==
                  execution::ETransferStop::Completed);
        }

        wire::SMessageView Receive(SInteractionControl control)
        {
            Check(Channel.Receive(Incoming, control.Stop, control.Deadline).Stop ==
                  execution::ETransferStop::Completed);
            return Take(wire::DecodeMessage(Incoming));
        }

        static TResult<void> Call(const State& state, ArgumentSequenceView inputs,
                                  InvocationOutputWriter& writer, ProtectedEffectAccess* access)
        {
            using enum wire::EMessage;
            auto& s = state.Session;
            const auto* descriptor = &state.Binding.Contribution().Descriptor();
            Check(AuthorizeSession(s.Child, s.Origin, descriptor,
                                   ESessionAdmissionPhase::Invocation, &state.Admission));
            Check(inputs.size() == 1 && inputs.front().Name == "input");
            const auto* scalar = inputs.front().Value.NativeView().TryGet<std::uint64_t>();
            Check(scalar);
            std::array<std::byte, 10> payload{};
            boundary::detail::WriteUnsigned(std::span{payload}.first(2), access ? 1 : 0);
            boundary::detail::WriteUnsigned(std::span{payload}.subspan(2), *scalar);
            const auto id = s.Next++;
            Check(id != 0);
            s.Send({Invoke, id, payload}, state.Control);
            auto reply = s.Receive(state.Control);
            Check(reply.Request == id);
            if (access)
            {
                Check(reply.Kind == Effect && state.Effect);
                const auto value = Take(boundary::DecodeUInt64(reply.Payload));
                Check(AuthorizeSession(s.Child, s.Origin, descriptor,
                                       ESessionAdmissionPhase::Effect, &state.Admission));
                std::uint64_t response = 0;
                Check(access->Perform(*state.Effect, ValueView::Borrow(value),
                                      MutableValueView::Borrow(response)));
                const auto encoded = boundary::EncodeUInt64(response);
                s.Send({EffectReply, id, encoded}, state.Control);
                reply = s.Receive(state.Control);
            }
            Check(reply.Kind == Result && reply.Request == id);
            auto value = Take(SemanticValue::Bind(
                *state.Binding.RequestedContract().Signature().Outputs().front().Representation(),
                Value::Make<std::uint64_t>(Take(boundary::DecodeUInt64(reply.Payload)))));
            return writer.Add("output", std::move(value));
        }

        static TResult<void> Pure(ValueView state, ArgumentSequenceView inputs,
                                  InvocationOutputWriter& writer)
        {
            return Call(*state.TryGet<State>(), inputs, writer, nullptr);
        }

        static TResult<void> Protected(ValueView state, ArgumentSequenceView inputs,
                                       ProtectedEffectAccess& access,
                                       InvocationOutputWriter& writer)
        {
            return Call(*state.TryGet<State>(), inputs, writer, &access);
        }

        ExternalProcess Child;
        boundary::FramedEndpoint Channel;
        ExtensionId Origin;
        std::vector<std::byte> Incoming;
        std::array<std::optional<ContributionDescriptor>, 2> Descriptors;
        ContributionCatalog Catalog;
        std::uint64_t Next = 1;
    };

    auto Prepare(const std::filesystem::path& producer, const std::filesystem::path& marker = {})
    {
        return Take(
            PreparedProcess::Prepare(Spec(producer, {"good", Utf8Path(marker)}), ProcessPolicy));
    }

    auto Origin()
    {
        return Take(ExtensionId::Parse("demo.external"));
    }

    auto OpenPrepared(PreparedProcess prepared, ExtensionId origin, const Definitions& definitions,
                      const std::filesystem::path& producer, Gate& gate)
    {
        return ExternalSession::Open(
            std::move(prepared), std::move(origin), definitions.Views, ProcessPolicy,
            {&AllowEndpoint, const_cast<std::filesystem::path*>(&producer)}, Policy(gate),
            Control());
    }

    struct Measurements
    {
        std::array<double, Samples> Open{}, Pure{}, Protected{};
#if defined(UE_EXTERNAL_SESSION_ALLOCATION_BENCHMARK)
        std::array<benchmarks::SAllocationStats, 3> Stats{};
#endif
        template <typename Operation>
        void Measure(std::size_t phase, std::size_t sample, const Operation& operation)
        {
#if defined(UE_EXTERNAL_SESSION_ALLOCATION_BENCHMARK)
            (void)sample;
            const benchmarks::AllocationScope tracking{Stats[phase]};
            operation();
#else
            const auto start = std::chrono::steady_clock::now();
            operation();
            auto* values = phase == 0 ? &Open : phase == 1 ? &Pure : &Protected;
            (*values)[sample] =
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                    .count();
#endif
        }
    };

    template <bool Generic>
    void Sample(const std::filesystem::path& producer, const Definitions& definitions,
                Measurements& measures, std::size_t sample)
    {
        Gate gate{};
        auto prepared = Prepare(producer);
        auto origin = Origin();
        using Owner = std::conditional_t<Generic, ExternalSession, Reference>;
        std::unique_ptr<Owner> session;
        measures.Measure(0, sample,
                         [&]
                         {
                             if constexpr (Generic)
                                 session = Take(OpenPrepared(std::move(prepared), std::move(origin),
                                                             definitions, producer, gate));
                             else
                                 session = Reference::Open(std::move(prepared), std::move(origin),
                                                           definitions, producer, gate);
                         });
        Check(gate.Negotiations == 2);
        const auto bind = [&](ContractView view, std::string_view identity)
        {
            if constexpr (Generic)
                return Bind(*session, view, identity);
            else
                return session->BindEntry(view, identity);
        };
        const auto pure = bind(definitions.Pure, "demo.scalar");
        const auto protectedBinding = bind(definitions.Protected, "demo.protected");
        const std::uint64_t value = 41;
        const auto inputs = Inputs(definitions, value);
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
        measures.Measure(1, sample,
                         [&]
                         {
                             for (std::size_t i = 0; i < Repetitions; ++i)
                             {
                                 if constexpr (Generic)
                                     Check(OutputIs(session->Invoke(pure, inputs, Policy(gate),
                                                                    InvokePolicy, Control()),
                                                    42));
                                 else
                                     Check(OutputIs(session->Run(pure, inputs, gate), 42));
                             }
                         });
        measures.Measure(
            2, sample,
            [&]
            {
                for (std::size_t i = 0; i < Repetitions; ++i)
                {
                    if constexpr (Generic)
                        Check(OutputIs(session->InvokeProtected(protectedBinding, inputs,
                                                                Policy(gate), effects, scope,
                                                                ProtectedPolicy, Control()),
                                       83));
                    else
                        Check(OutputIs(
                            session->Run(protectedBinding, inputs, gate, &effects, scope), 83));
                }
            });
        Check(gate.Invocations == 2 * Repetitions && gate.Effects == Repetitions &&
              calls == Repetitions);
        if constexpr (Generic)
            Check(session->Close());
        else
            session->Close();
    }

#if defined(UE_EXTERNAL_SESSION_ALLOCATION_BENCHMARK)
    void Inject(const std::filesystem::path& producer, const std::filesystem::path& marker,
                const Definitions& definitions)
    {
        benchmarks::SAllocationStats positive{};
        {
            const benchmarks::AllocationScope tracking{positive};
            auto* p = ::operator new(1);
            ::operator delete(p);
        }
        Check(positive.Allocations == 1 && positive.Deallocations == 1);
        std::uint64_t attempts = 0;
        for (std::uint64_t fail = 0; fail <= attempts; ++fail)
        {
            ResetMarker(marker);
            Gate gate{};
            auto prepared = Prepare(producer, marker);
            auto origin = Origin();
            benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = fail;
            auto result = [&]
            {
                const benchmarks::AllocationScope tracking{stats};
                return OpenPrepared(std::move(prepared), std::move(origin), definitions, producer,
                                    gate);
            }();
            if (fail == 0)
            {
                Check(result && (*result)->Entries().size() == 2);
                attempts = stats.Attempts;
                Check((*result)->Close());
            }
            else
            {
                Check(!result && !result.error().CleanupError);
                Check(Marker(marker).find('I') == std::string::npos);
                if (!result.error().NativeCodeMayHaveRun)
                    Check(Marker(marker).empty());
            }
        }
        Check(attempts > 0);
        std::cout << "Injected session open allocations: " << attempts << '\n';
        for (const bool protectedCall : {false, true})
        {
            attempts = 0;
            for (std::uint64_t fail = 0; fail <= attempts; ++fail)
            {
                ResetMarker(marker);
                Gate gate{};
                auto session = Take(Open(producer, "good", marker, definitions.Views, gate));
                const auto binding = protectedCall
                                         ? Bind(*session, definitions.Protected, "demo.protected")
                                         : Bind(*session, definitions.Pure, "demo.scalar");
                const std::uint64_t value = 41;
                const auto inputs = Inputs(definitions, value);
                std::size_t calls = 0;
                const auto properties = definitions.ProtectedDeclarations.Properties();
                auto operation =
                    Take(authority::ProtectedOperation::Create<Target, std::uint64_t, std::uint64_t,
                                                               &CheckTarget, &ExecuteEffect>(
                        std::cref(definitions.ProtectedDeclarations), std::cref(properties[0]),
                        Value::Make<Target>(Target{&calls})));
                const std::array requirements{std::cref(properties[1])};
                const std::array mappings{
                    authority::SEffectBinding{std::ref(operation), requirements}};
                const auto grant = Take(authority::AuthorityGrant::Issue(std::cref(operation),
                                                                         std::cref(properties[1])));
                const std::array scope{std::cref(grant)};
                std::optional<authority::EffectBindings> effects;
                if (protectedCall)
                    effects.emplace(
                        Take(authority::EffectBindings::Create(binding.Contribution(), mappings)));
                benchmarks::SAllocationStats stats{};
                stats.FailOnAttempt = fail;
                auto result = [&]
                {
                    const benchmarks::AllocationScope tracking{stats};
                    return protectedCall
                               ? session->InvokeProtected(binding, inputs, Policy(gate), *effects,
                                                          scope, ProtectedPolicy, Control())
                               : session->Invoke(binding, inputs, Policy(gate), InvokePolicy,
                                                 Control());
                }();
                if (fail == 0)
                {
                    Check(OutputIs(result, protectedCall ? 83 : 42));
                    attempts = stats.Attempts;
                }
                else
                {
                    Check(!result);
                    if (Refused(result))
                        Check(Marker(marker) == "SH" && calls == 0);
                    else if (result.error().Outcome == EExternalOutcome::ConfirmedSuccess)
                        Check(Marker(marker) == (protectedCall ? "SHIE" : "SHI"));
                    else
                        Check(result.error().Outcome == EExternalOutcome::Indeterminate &&
                              !session->IsActive());
                }
                Check(calls <= (protectedCall ? 1U : 0U));
                Check(session->Close());
            }
            Check(attempts > 0);
            std::cout << "Injected " << (protectedCall ? "protected" : "scalar")
                      << " invocation allocations: " << attempts << '\n';
        }
        ResetMarker(marker);
    }
#endif

    void Report(std::string_view label, Measurements measures)
    {
        std::cout << label << '\n';
        const std::array names{"open", "scalar", "protected"};
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            std::cout << names[i] << ": ";
#if defined(UE_EXTERNAL_SESSION_ALLOCATION_BENCHMARK)
            const auto& stats = measures.Stats[i];
            std::cout << stats.Allocations << " allocations, " << stats.RequestedBytes
                      << " requested bytes, " << stats.Deallocations << " releases\n";
#else
            auto values = i == 0 ? measures.Open : i == 1 ? measures.Pure : measures.Protected;
            std::sort(values.begin(), values.end());
            std::cout << values.front() << " / " << values[Samples / 2] << " / " << values.back()
                      << " us min/median/max\n";
#endif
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
    Definitions definitions;
    Measurements generic, reference;
    for (std::size_t i = 0; i < Samples; ++i)
    {
        if (i % 2 == 0)
        {
            Sample<false>(producer, definitions, reference, i);
            Sample<true>(producer, definitions, generic, i);
        }
        else
        {
            Sample<true>(producer, definitions, generic, i);
            Sample<false>(producer, definitions, reference, i);
        }
    }
    std::cout << Samples << " samples; open excludes preparation and cleanup; invocation batches: "
              << Repetitions << '\n';
    Report("Direct fixed-fixture composition", reference);
    Report("External session adapter", generic);
#if defined(UE_EXTERNAL_SESSION_ALLOCATION_BENCHMARK)
    Inject(producer, marker, definitions);
#else
    (void)marker;
    // The failure-only helpers are compiled by the allocation variant.
    (void)&Marker;
    (void)&Refused;
    (void)&ResetMarker;
    (void)&Open;
#endif
}
