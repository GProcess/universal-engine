#include "M06IntegratedEffect.hpp"
#include "ExternalSessionFixture.hpp"

#include <ue/resource/ReadSession.hpp>

namespace
{
    using namespace ue::authority;
    using namespace ue::resource;

    struct SReadState
    {
        ReadSession& Session;
        std::optional<std::expected<SReadReceipt, SReadFailure>>& Receipt;
    };

    TResult<void> ServeResource(ValueView state, ArgumentSequenceView,
                                ProtectedEffectAccess& access, InvocationOutputWriter&)
    {
        const auto* call = state.TryGet<SReadState>();
        if (!call)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        call->Receipt.emplace(call->Session.ServeOne(access));
        if (!*call->Receipt)
            return std::unexpected(call->Receipt->error().Error);
        return {};
    }

    // Fresh local grant, separate from the remote grant and external producer grant.
    // The local read protocol carries only bounded logical identifiers and bytes.
    std::uint64_t ReadBounded(const SIntegratedEffect& context)
    {
        const auto signature = Take(ContractSignature::Create(
            Take(ContractDescriptor::Create(Take(ContractId::Parse("demo.m06.read")), {1, 0, 0})),
            {}, {}));
        const auto declarations = Take(ContractDeclarations::Create(
            signature.Descriptor(),
            {Take(ContractProperty::Create(Take(ContractPropertyId::Parse("demo.m06.read_effect")),
                                           EContractPropertyKind::Effect)),
             Take(ContractProperty::Create(
                 Take(ContractPropertyId::Parse("demo.m06.read_authority")),
                 EContractPropertyKind::AuthorityRequirement))},
            {EDeclarationCoverage::Complete, EDeclarationCoverage::Complete}));
        const auto contract =
            Take(ContractView::Create(signature, {.Declarations = std::cref(declarations)}));
        const auto descriptor = Take(ContributionDescriptor::Create(
            Take(ContributionId::Parse("demo.m06.resource")), {1, 0, 0},
            Take(ContributionKindId::Parse("demo.native"))));
        const auto contribution = Take(ContributionView::Create(descriptor, contract));
        const auto binding = Take(ContributionBinding::Create(contract, contribution));
        auto operation =
            Take(ProtectedOperation::Create<FileReadAccess, std::uint32_t, SFileReadResult,
                                            &CheckFileRead, &PerformFileRead>(
                declarations, declarations.Properties()[0],
                Value::Make<FileReadAccess>(Take(GrantFileRead(context.Resource)))));
        const std::array requirements{std::cref(declarations.Properties()[1])};
        const std::array mappings{SEffectBinding{std::ref(operation), requirements}};
        const auto effects = Take(EffectBindings::Create(contribution, mappings));
        const auto grant = Take(AuthorityGrant::Issue(operation, requirements[0]));
        const std::array grants{std::cref(grant)};
        auto pair = Take(boundary::LocalEndpoint::CreatePair());
        ReadSession server{std::move(pair[0]), 17, 29, {1, 2, 1, context.Deadline}, operation};
        boundary::FramedEndpoint client{std::move(pair[1]), ReadBodyLimit};
        std::optional<std::expected<SReadReceipt, SReadFailure>> receipt;
        SReadState state{server, receipt};
        const auto endpoint = Take(
            ProtectedInvocationEndpoint::Create(effects, &ServeResource, ValueView::Borrow(state)));
        const auto send = [&](const SReadRequest& request)
        {
            std::array<std::byte, ReadFrameCapacity> frame{};
            const auto size = Take(EncodeReadRequest(request, frame));
            Check(client.Send(std::span{frame}.first(size), {}, context.Deadline).Stop ==
                  execution::ETransferStop::Completed);
        };
        const SReadRequest first{{17, 29, 1}, 1};
        send(first);
        Check(!InvokeProtected(binding, endpoint, {}, {}, ProtectedPolicy));
        Check(!receipt && server.Usage().Requests == 0);
        Check(InvokeProtected(binding, endpoint, {}, AuthorityScopeView{grants}, ProtectedPolicy));
        Check(receipt && *receipt && (*receipt)->Bytes == 1);
        std::vector<std::byte> bytes;
        Check(client.Receive(bytes, {}, context.Deadline).Stop ==
              execution::ETransferStop::Completed);
        const auto reply = Take(DecodeReadReply(bytes, first));
        Check(reply.Bytes.size() == 1);
        const auto value = std::to_integer<std::uint64_t>(reply.Bytes[0]);
        receipt.reset();
        send({{17, 29, 2}, 1});
        Check(!InvokeProtected(binding, endpoint, {}, AuthorityScopeView{grants}, ProtectedPolicy));
        Check(receipt && !*receipt && receipt->error().Outcome == EReadOutcome::NotExecuted &&
              receipt->error().Error == std::errc::no_buffer_space);
        Check(server.Usage().Requests == 1 && server.Usage().ReservedBytes == 1 &&
              !server.IsActive());
        return value;
    }

    struct SProducerEffect
    {
        const SIntegratedEffect* Context;
        std::size_t* Calls;
    };

    TResult<void> CheckProducerEffect(const SProducerEffect& target)
    {
        if (!target.Context || !target.Calls)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        return {};
    }

    TResult<void> PerformProducerEffect(SProducerEffect& target, const std::uint64_t& input,
                                        std::uint64_t& output)
    {
        Check(input == 41 && *target.Calls == 0);
        ++*target.Calls;
        output = ReadBounded(*target.Context);
        Check(output == input);
        return {};
    }
} // namespace

void RunM06IntegratedEffect(const SIntegratedEffect& context, std::uint64_t input,
                            std::uint64_t& output)
{
    Check(input == 41);
    Definitions definitions;
    Gate gate{};
    ResetMarker(context.Marker);
    const SInteractionControl control{{}, context.Deadline};
    auto session =
        Take(Open(context.Producer, "good", context.Marker, definitions.Views, gate, control));
    Check(session->IsActive() && session->ProcessId() == gate.Child && gate.Negotiations == 2);
    const auto pure = Bind(*session, definitions.Pure, "demo.scalar");
    const auto binding = Bind(*session, definitions.Protected, "demo.protected");
    const auto inputs = Inputs(definitions, input);
    gate.Expected = &pure.Contribution().Descriptor();
    Check(OutputIs(session->Invoke(pure, inputs, Policy(gate), InvokePolicy, control), 42));
    gate.Expected = &binding.Contribution().Descriptor();
    const auto properties = definitions.ProtectedDeclarations.Properties();
    std::size_t calls = 0;
    auto operation = Take(ProtectedOperation::Create<SProducerEffect, std::uint64_t, std::uint64_t,
                                                     &CheckProducerEffect, &PerformProducerEffect>(
        std::cref(definitions.ProtectedDeclarations), std::cref(properties[0]),
        Value::Make<SProducerEffect>(SProducerEffect{&context, &calls})));
    const std::array requirements{std::cref(properties[1])};
    const std::array mappings{SEffectBinding{std::ref(operation), requirements}};
    const auto effects = Take(EffectBindings::Create(binding.Contribution(), mappings));
    const auto grant = Take(AuthorityGrant::Issue(operation, properties[1]));
    const std::array grants{std::cref(grant)};
    Check(Refused(session->InvokeProtected(binding, inputs, Policy(gate), effects, {},
                                           ProtectedPolicy, control)));
    Check(calls == 0 && Marker(context.Marker) == "SHI");
    const auto result =
        session->InvokeProtected(binding, inputs, Policy(gate), effects, AuthorityScopeView{grants},
                                 ProtectedPolicy, control);
    Check(OutputIs(result, 42) && calls == 1 && Marker(context.Marker) == "SHIIE");
    const auto* value = result->Find("output")->Value.NativeView().TryGet<std::uint64_t>();
    Check(value);
    output = *value;
    Check(session->Close());
}
