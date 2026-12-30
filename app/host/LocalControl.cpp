#include "LocalControl.hpp"

#include <ue/instance/LocalSession.hpp>

namespace ue::host
{
    void ControlGate::Revoke()
    {
        const std::lock_guard lock{Mutex_};
        Grant_ = EControl::None;
    }

    bool ControlGate::Allows(EControl operation) const
    {
        const std::lock_guard lock{Mutex_};
        return operation >= EControl::Status && operation <= EControl::Stop &&
               Grant_ == operation && std::chrono::steady_clock::now() < Deadline_;
    }

    std::optional<std::uint64_t> ControlGate::Apply(EControl operation, std::uint64_t input)
    {
        const std::lock_guard lock{Mutex_};
        if (input != 0 || Grant_ != operation || std::chrono::steady_clock::now() >= Deadline_)
            return {};
        switch (operation)
        {
        case EControl::Status:
        {
            const auto snapshot = Host_.Snapshot();
            return 2U * static_cast<std::uint64_t>(snapshot.State) + (snapshot.Active ? 1U : 0U);
        }
        case EControl::Drain:
            if (Host_.RequestDrain())
                return 1;
            break;
        case EControl::Stop:
            if (Host_.RequestStop())
                return 1;
            break;
        default:
            break;
        }
        return {};
    }
} // namespace ue::host

namespace
{
    using namespace ue;
    using namespace ue::instance;
    using namespace ue::authority;
    using namespace ue::contract;
    using namespace ue::contributions;
    using namespace ue::information;
    using namespace ue::invocation;
    using boundary::LocalEndpoint;
    using execution::Deadline;
    using execution::MonotonicClock;
    using host::ControlGate;
    using host::EControl;

    constexpr std::array<wire::SDescriptionView, 3> Bindings{{{wire::EProfile::ProtectedScalar,
                                                               {1, 0, 0},
                                                               {1, 0, 0},
                                                               "host.control.status",
                                                               "host.control",
                                                               "host.control.status_v1"},
                                                              {wire::EProfile::ProtectedScalar,
                                                               {1, 0, 0},
                                                               {1, 0, 0},
                                                               "host.control.drain",
                                                               "host.control",
                                                               "host.control.drain_v1"},
                                                              {wire::EProfile::ProtectedScalar,
                                                               {1, 0, 0},
                                                               {1, 0, 0},
                                                               "host.control.stop",
                                                               "host.control",
                                                               "host.control.stop_v1"}}};

    // Construction failures unwind the private binding before any dispatch.
    struct BindingFailure
    {
    };
    template <class T> T Require(TResult<T> value)
    {
        if (!value)
            throw BindingFailure{};
        return std::move(*value);
    }
    NativeRepresentation Representation()
    {
        const auto semantic = Require(SemanticTypeDescriptor::Create(
            Require(SemanticTypeId::Parse("host.control.scalar_value")), {1, 0, 0}));
        return Require(
            NativeRepresentation::Create<std::uint64_t>(Require(RepresentationDescriptor::Create(
                Require(RepresentationId::Parse("host.control.u64")), {1, 0, 0}, semantic))));
    }

    ContractSignature Signature(const NativeRepresentation& rep,
                                const wire::SDescriptionView& description)
    {
        return Require(ContractSignature::Create(
            Require(ContractDescriptor::Create(Require(ContractId::Parse(description.Contract)),
                                               {1, 0, 0})),
            {Require(InformationRequirement::Create("input", std::cref(rep),
                                                    EInformationPresence::Required))},
            {Require(InformationRequirement::Create("output", std::cref(rep),
                                                    EInformationPresence::Required))}));
    }

    struct STarget
    {
        ControlGate* Gate;
        EControl Operation;
    };

    TResult<void> CheckTarget(const STarget& target)
    {
        if (!target.Gate || !target.Gate->Allows(target.Operation))
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        return {};
    }

    TResult<void> Execute(STarget& target, const std::uint64_t& input, std::uint64_t& output)
    {
        const auto result = target.Gate->Apply(target.Operation, input);
        if (!result)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        output = *result;
        return {};
    }

    struct SCallState
    {
        const ProtectedOperation& Operation;
        const NativeRepresentation& Rep;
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

    TResult<void> Admit(const ContributionBinding&, const ProtectedInvocationEndpoint& endpoint,
                        ArgumentSequenceView args, AuthorityScopeView scope,
                        SArgumentValidationPolicy)
    {
        if (args.size() != 1)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        const auto* input = args[0].Value.NativeView().TryGet<std::uint64_t>();
        if (!input || *input != 0)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return endpoint.Effects().CheckAuthority(scope);
    }

    // All views remain bound to this nonmovable stack object for one request.
    struct ControlBinding
    {
        const wire::SDescriptionView& Description;
        explicit ControlBinding(const wire::SDescriptionView& description)
            : Description(description)
        {
        }
        ControlBinding(const ControlBinding&) = delete;
        ControlBinding& operator=(const ControlBinding&) = delete;
        NativeRepresentation Rep = Representation();
        ContractSignature Sig = Signature(Rep, Description);
        ContractDeclarations Declarations = Require(ContractDeclarations::Create(
            Sig.Descriptor(),
            {Require(
                 ContractProperty::Create(Require(ContractPropertyId::Parse("host.control.effect")),
                                          EContractPropertyKind::Effect)),
             Require(ContractProperty::Create(
                 Require(ContractPropertyId::Parse("host.control.authority")),
                 EContractPropertyKind::AuthorityRequirement))},
            {EDeclarationCoverage::Complete, EDeclarationCoverage::Complete}));
        ContractView Contract =
            Require(ContractView::Create(Sig, {std::nullopt, std::cref(Declarations)}));
        ContributionDescriptor Descriptor = Require(ContributionDescriptor::Create(
            Require(ContributionId::Parse(Description.Identity)), Description.Version,
            Require(ContributionKindId::Parse(Description.Kind))));
        ContributionView Contribution = Require(ContributionView::Create(Descriptor, Contract));
        ContributionBinding Binding = Require(ContributionBinding::Create(Contract, Contribution));
    };

    // Fixed-size bootstrap messages on a private inherited channel. Short
    // transfers are progress only. Never renew the budget on partial input.
    bool Transfer(LocalEndpoint& channel, std::span<std::byte> bytes, bool write,
                  Deadline deadline) noexcept
    {
        while (!bytes.empty())
        {
            const auto progress =
                write ? channel.Write(bytes, {}, deadline) : channel.Read(bytes, {}, deadline);
            if (progress.Stop != execution::ETransferStop::Completed || !progress.Transferred)
                return false;
            bytes = bytes.subspan(progress.Transferred);
        }
        return true;
    }

    struct Pairing
    {
        SInstance Local;
        SInstance Peer;
        EControl Operation;
        const wire::SDescriptionView& Description;
        ControlGate* Gate;
        LocalEndpoint& Bootstrap;
        Deadline End;
    };

    bool Allow(const SInstance& local, const SInstance& peer,
               const wire::SDescriptionView& selected, EPhase phase, void* context) noexcept
    {
        const auto& pair = *static_cast<Pairing*>(context);
        if (local != pair.Local || peer != pair.Peer ||
            selected.Identity != pair.Description.Identity ||
            selected.Contract != pair.Description.Contract)
            return false;
        if (!pair.Gate)
            return true;
        if (phase == EPhase::Invocation)
        {
            // The trusted launcher may withdraw the original permission, never
            // substitute another one. The peer does not own this channel.
            const auto code = static_cast<std::byte>(pair.Operation);
            std::array challenge{std::byte{3}, code};
            std::array<std::byte, 1> confirmation{};
            if (!Transfer(pair.Bootstrap, challenge, true, pair.End) ||
                !Transfer(pair.Bootstrap, confirmation, false, pair.End) || confirmation[0] != code)
                pair.Gate->Revoke();
        }
        return pair.Gate->Allows(pair.Operation);
    }

    // Only the executing host constructs a protected operation and a local,
    // non-delegable, expiring grant. Nothing received on the session is a grant.
    EOutcome Serve(LocalSession& session, ControlBinding& binding, Pairing& pair,
                   SLocalPolicy policy, Deadline deadline)
    {
        if (!pair.Gate || !pair.Gate->Allows(pair.Operation))
            return EOutcome::NotDispatched;
        auto operation = Require(ProtectedOperation::Create<STarget, std::uint64_t, std::uint64_t,
                                                            &CheckTarget, &Execute>(
            binding.Declarations, binding.Declarations.Properties()[0],
            Value::Make<STarget>(STarget{pair.Gate, pair.Operation})));
        const std::array requirements{std::cref(binding.Declarations.Properties()[1])};
        const std::array mappings{SEffectBinding{std::ref(operation), requirements}};
        const auto effects = Require(EffectBindings::Create(binding.Contribution, mappings));
        const auto authority =
            Require(SControlledAuthority::Issue(operation, requirements[0], {0, deadline}));
        const std::array grants{std::cref(authority.Grant)};
        SCallState state{operation, binding.Rep};
        const auto behavior = Require(
            ProtectedInvocationEndpoint::Create(effects, &Behavior, ValueView::Borrow(state)));
        const auto result = session.ServeOne(binding.Binding, behavior, AuthorityScopeView{grants},
                                             {.Admit = &Admit}, policy);
        return result ? result->Outcome : result.error().Outcome;
    }

    using Receipt = std::array<std::byte, 2>;
    constexpr Receipt Refused{};
    constexpr Receipt Unknown{std::byte{2}, std::byte{0}};

    Receipt Exchange(Pairing& pair, LocalListener* listener, const PairwiseSecret& key,
                     Deadline deadline)
    {
        const bool server = listener != nullptr;
        auto connected = server ? listener->Accept(pair.Peer, deadline)
                                : Connect(pair.Local, pair.Peer, deadline);
        if (!connected)
            return Refused;
        const SLocalPolicy policy{Allow, &pair};
        auto session = LocalSession::Open(std::move(*connected), pair.Local, pair.Peer, server,
                                          pair.Description, key, policy, {1, deadline});
        if (!session)
            return Refused;
        ControlBinding binding{pair.Description};
        if (server)
        {
            const auto outcome = Serve(**session, binding, pair, policy, deadline);
            if (outcome == EOutcome::ConfirmedSuccess)
                return {std::byte{1}, std::byte{0}};
            return outcome == EOutcome::NotDispatched ? Refused : Unknown;
        }
        const auto result = (*session)->Invoke(binding.Binding, 0, policy);
        if (!result)
            return result.error().Outcome == EOutcome::NotDispatched ? Refused : Unknown;
        if (pair.Operation == EControl::Status)
        {
            if (*result > 2U * static_cast<std::uint64_t>(host::EForegroundState::Failed) + 1U)
                return Unknown;
            return {std::byte{1}, static_cast<std::byte>(*result)};
        }
        return *result == 1 ? Receipt{std::byte{1}, std::byte{0}} : Unknown;
    }

    struct Secret
    {
        PairwiseSecret Key{};
        ~Secret()
        {
            volatile std::byte* data = Key.data();
            for (std::size_t i = 0; i < Key.size(); ++i)
                data[i] = std::byte{};
        }
    };

    bool Attempt(LocalEndpoint& channel, host::ForegroundHost* owner, const Identity& logical)
    {
        std::array<std::byte, 2> request{};
        // Idle host waits only on the trusted owner channel. No public
        // rendezvous exists until the launcher explicitly requests one.
        const auto first = channel.Read(
            std::span{request}.first(1), {},
            owner ? execution::OptionalDeadline{}
                  : execution::OptionalDeadline{MonotonicClock::now() + MaximumSessionDuration});
        if (first.Stop != execution::ETransferStop::Completed || first.Transferred != 1)
            return false;
        const auto deadline = MonotonicClock::now() + MaximumSessionDuration;
        if (!Transfer(channel, std::span{request}.last(1), false, deadline))
            return false;
        const auto index = std::to_integer<unsigned>(request[0]);
        const auto grant = std::to_integer<unsigned>(request[1]);
        if (!index || index > Bindings.size() || grant > Bindings.size() || (!owner && grant))
            return false;
        const auto local = Require(NewInstance(logical));
        std::optional<LocalListener> listener;
        if (owner)
            listener.emplace(Require(LocalListener::Open(local)));
        auto publication =
            Require(EncodePublication(listener ? Require(listener->Publish()) : local));
        Publication peer{};
        Secret secret;
        if (!Transfer(channel, publication, true, deadline) ||
            !Transfer(channel, peer, false, deadline) ||
            !Transfer(channel, secret.Key, false, deadline))
            return false;
        std::optional<ControlGate> gate;
        if (owner)
            gate.emplace(*owner, static_cast<EControl>(grant), deadline);
        Pairing pair{local,
                     Require(DecodePublication(peer)),
                     static_cast<EControl>(index),
                     Bindings[index - 1],
                     gate ? &*gate : nullptr,
                     channel,
                     deadline};
        Identity expectedRole{};
        expectedRole.front() = owner ? std::byte{2} : std::byte{1};
        if (pair.Peer.Logical != expectedRole)
            return false;
        auto receipt = Exchange(pair, listener ? &*listener : nullptr, secret.Key, deadline);
        // An expired peer must not turn a failed control attempt into host shutdown.
        // This local receipt has its own budget and cannot dispatch more work.
        return Transfer(channel, receipt, true, MonotonicClock::now() + std::chrono::seconds{2});
    }

    using Token = std::basic_string_view<std::filesystem::path::value_type>;
    TResult<LocalEndpoint> Adopt(Token token)
    {
#if defined(_WIN32)
        std::uintptr_t value = 0;
        if (token.empty() || token.front() == L'0' || token.size() > 20)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        for (const auto digit : token)
        {
            if (digit < L'0' || digit > L'9')
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            const auto part = static_cast<std::uintptr_t>(digit - L'0');
            if (value > (UINTPTR_MAX - part) / 10)
                return std::unexpected(std::make_error_code(std::errc::invalid_argument));
            value = value * 10 + part;
        }
        return LocalEndpoint::Adopt(reinterpret_cast<HANDLE>(value));
#else
        if (token != "3")
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return LocalEndpoint::Adopt(3);
#endif
    }
} // namespace

bool ue::host::RunLocalControl(bool server, Token token)
{
    auto channel = Adopt(token);
    if (!channel)
        return false;
    ForegroundHost owner;
    if (server && !owner.Start())
        return false;
    bool ok = false;
    try
    {
        // Stable role within this run. The trusted launcher pins each fresh
        // incarnation and process separately before sharing a pairwise key.
        Identity logical{};
        logical.front() = server ? std::byte{1} : std::byte{2};
        do
        {
            ok = Attempt(*channel, server ? &owner : nullptr, logical);
        } while (ok && server && owner.Snapshot().State != EForegroundState::Stopped);
    }
    catch (...)
    {
        ok = false;
    }
    if (server && !owner.RequestDrain())
        return false;
    return ok;
}
