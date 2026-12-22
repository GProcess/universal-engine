#include <ue/resource/ReadSession.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <source_location>
#include <type_traits>

namespace
{
    using namespace ue;
    using namespace ue::resource;
    using namespace ue::authority;
    using namespace ue::contract;
    using namespace ue::contributions;
    using namespace ue::information;
    using namespace ue::invocation;

    static_assert(!std::is_copy_constructible_v<ReadSession>);
    static_assert(!std::is_move_constructible_v<ReadSession>);

    template <typename T>
    void Check(const T& condition, std::source_location where = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Resource control check failed at line " << where.line() << '\n';
            if constexpr (requires { condition.error().message(); })
                std::cerr << condition.error().message() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> result)
    {
        Check(result);
        return std::move(*result);
    }

    void Protocol()
    {
        constexpr SReadRequest request{{17, 29, 1}, 4};
        std::array<std::byte, ReadFrameCapacity> bytes{};
        const auto size = Take(EncodeReadRequest(request, bytes));
        const auto encoded = std::span{bytes}.first(size);
        const auto decoded = Take(DecodeReadRequest(encoded));
        Check(decoded.Identity == request.Identity && decoded.Count == request.Count);
        for (std::size_t n = 0; n < size; ++n)
            Check(!DecodeReadRequest(encoded.first(n)));
        for (const auto index : {0U, 5U, 7U, 19U, 31U, 40U})
        {
            auto invalid = bytes;
            invalid[index] ^= std::byte{1};
            Check(!DecodeReadRequest(std::span{invalid}.first(size)));
        }
        Check(!EncodeReadRequest({{0, 29, 1}, 4}, bytes));
        Check(!EncodeReadRequest({{17, 29, 1}, 0}, bytes));
        Check(!EncodeReadRequest({{17, 29, 1}, 4097}, bytes));
        Check(!DecodeReadRequest(std::span{bytes}.first(size + 1)));

        const std::array data{std::byte{0x55}, std::byte{0x45}};
        const auto replySize = Take(EncodeReadReply({request.Identity, data}, bytes));
        const auto reply = Take(DecodeReadReply(std::span{bytes}.first(replySize), request));
        Check(std::equal(reply.Bytes.begin(), reply.Bytes.end(), data.begin(), data.end()));
        Check(!DecodeReadReply(std::span{bytes}.first(replySize), {{17, 29, 2}, 4}));
        Check(!DecodeReadReply(std::span{bytes}.first(replySize), {{18, 29, 1}, 4}));
        Check(!DecodeReadReply(std::span{bytes}.first(replySize), {{17, 30, 1}, 4}));
        Check(!DecodeReadReply(std::span{bytes}.first(replySize), {{17, 29, 1}, 1}));
        Check(!DecodeReadRequest(std::span{bytes}.first(replySize)));
        const auto emptySize = Take(EncodeReadReply({request.Identity, {}}, bytes));
        Check(Take(DecodeReadReply(std::span{bytes}.first(emptySize), request)).Bytes.empty());
        const std::array<std::byte, MaximumReadBytes> maximum{};
        const SReadRequest maxRequest{{17, 29, 2}, MaximumReadBytes};
        const auto maxSize = Take(EncodeReadReply({maxRequest.Identity, maximum}, bytes));
        Check(Take(DecodeReadReply(std::span{bytes}.first(maxSize), maxRequest)).Bytes.size() ==
              MaximumReadBytes);
    }

#if defined(_WIN32) || defined(__linux__)
    struct SCallState
    {
        ReadSession& Session;
        std::optional<std::expected<SReadReceipt, SReadFailure>>& Receipt;
        std::stop_token Stop{};
        AuthorityRevoker* Revoke = nullptr;
    };

    TResult<void> Admit(const ContributionBinding&, const ProtectedInvocationEndpoint&,
                        ArgumentSequenceView, AuthorityScopeView, SArgumentValidationPolicy)
    {
        return {};
    }

    TResult<void> Serve(ValueView state, ArgumentSequenceView, ProtectedEffectAccess& access,
                        InvocationOutputWriter&)
    {
        const auto* call = state.TryGet<SCallState>();
        if (!call)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        if (call->Revoke)
        {
            if (const auto revoked = call->Revoke->Revoke(); !revoked)
                return revoked;
        }
        call->Receipt.emplace(call->Session.ServeOne(access, call->Stop));
        if (!*call->Receipt)
            return std::unexpected(call->Receipt->error().Error);
        return {};
    }

    struct SFixture
    {
        ContractSignature Signature = Take(ContractSignature::Create(
            Take(ContractDescriptor::Create(Take(ContractId::Parse("demo.resource.read")),
                                            {1, 0, 0})),
            {}, {}));
        ContractDeclarations Declarations = Take(ContractDeclarations::Create(
            Signature.Descriptor(),
            {Take(ContractProperty::Create(Take(ContractPropertyId::Parse("demo.effect.read")),
                                           EContractPropertyKind::Effect)),
             Take(ContractProperty::Create(Take(ContractPropertyId::Parse("demo.authority.read")),
                                           EContractPropertyKind::AuthorityRequirement))},
            {.Effects = EDeclarationCoverage::Complete, .Authority = EDeclarationCoverage::Complete}));
        ContractView Contract =
            Take(ContractView::Create(Signature, {.Declarations = std::cref(Declarations)}));
        ContributionDescriptor Descriptor = Take(ContributionDescriptor::Create(
            Take(ContributionId::Parse("demo.resource")), {1, 0, 0},
            Take(ContributionKindId::Parse("demo.native"))));
        ContributionView Contribution = Take(ContributionView::Create(Descriptor, Contract));
        ContributionBinding Binding = Take(ContributionBinding::Create(Contract, Contribution));
        ProtectedOperation Operation;
        std::array<std::reference_wrapper<const ContractProperty>, 1> Requirements;
        std::array<SEffectBinding, 1> Mappings;
        EffectBindings Effects;

        explicit SFixture(const std::filesystem::path& path)
            : Operation(Take(ProtectedOperation::Create<FileReadAccess, std::uint32_t,
                                                         SFileReadResult, &CheckFileRead,
                                                         &PerformFileRead>(
                  Declarations, Declarations.Properties()[0],
                  Value::Make<FileReadAccess>(Take(GrantFileRead(path)))))),
              Requirements{std::cref(Declarations.Properties()[1])},
              Mappings{SEffectBinding{std::ref(Operation), Requirements}},
              Effects(Take(EffectBindings::Create(Contribution, Mappings)))
        {
        }

        SFixture(const SFixture&) = delete;
        SFixture& operator=(const SFixture&) = delete;

        InvocationResult Call(SCallState& state, AuthorityScopeView scope)
        {
            const auto endpoint = Take(ProtectedInvocationEndpoint::Create(
                Effects, &Serve, ValueView::Borrow(state)));
            return InvokeProtected(Binding, endpoint, {}, scope, {.Admit = &Admit});
        }
    };

    execution::Deadline Deadline()
    {
        return execution::MonotonicClock::now() + std::chrono::seconds{10};
    }

    void Send(boundary::FramedEndpoint& client, const SReadRequest& request)
    {
        std::array<std::byte, ReadFrameCapacity> frame{};
        const auto size = Take(EncodeReadRequest(request, frame));
        Check(client.Send(std::span{frame}.first(size), {}, Deadline()).Stop ==
              execution::ETransferStop::Completed);
    }

    void Reply(boundary::FramedEndpoint& client, const SReadRequest& request,
               std::string_view expected)
    {
        std::vector<std::byte> received;
        Check(client.Receive(received, {}, Deadline()).Stop ==
              execution::ETransferStop::Completed);
        const auto reply = Take(DecodeReadReply(received, request));
        const auto actual = boundary::detail::Text(reply.Bytes);
        Check(actual == expected);
    }

    void NativeChannel(const std::filesystem::path& path)
    {
        SFixture fixture{path};
        auto grant = Take(AuthorityGrant::Issue(fixture.Operation, fixture.Requirements[0]));
        const std::array scope{std::cref(grant)};
        auto pair = Take(boundary::LocalEndpoint::CreatePair());
        ReadSession server{std::move(pair[0]), 17, 29, {4, 3, 6, Deadline()}, fixture.Operation};
        boundary::FramedEndpoint client{std::move(pair[1]), ReadBodyLimit};
        Check(server.IsActive());
        std::optional<std::expected<SReadReceipt, SReadFailure>> receipt;
        SCallState state{server, receipt};
        const SReadRequest first{{17, 29, 1}, 4};
        Send(client, first);
        // Invocation admission refuses before the read/session callback.
        Check(!fixture.Call(state, {}));
        Check(!receipt && server.Usage().Requests == 0);
        Check(fixture.Call(state, scope));
        Check(receipt && *receipt && (*receipt)->Bytes == 4);
        Reply(client, first, "Univ");
        receipt.reset();
        const SReadRequest second{{17, 29, 2}, 2};
        Send(client, second);
        Check(fixture.Call(state, scope));
        Reply(client, second, "er");
        Check(server.Usage().Requests == 2 && server.Usage().ReservedBytes == 6);
        Send(client, {{17, 29, 3}, 1});
        Check(!fixture.Call(state, scope));
        Check(receipt && !*receipt && receipt->error().Outcome == EReadOutcome::NotExecuted &&
              receipt->error().Error == std::errc::no_buffer_space);
        Check(!server.IsActive() && server.Usage().Requests == 2);
    }

    void Refusals(const std::filesystem::path& path)
    {
        for (unsigned int scenario = 0; scenario < 7; ++scenario)
        {
            SFixture fixture{path};
            auto authority = Take(SControlledAuthority::Issue(
                fixture.Operation, fixture.Requirements[0]));
            const std::array scope{std::cref(authority.Grant)};
            auto pair = Take(boundary::LocalEndpoint::CreatePair());
            ReadSession server{std::move(pair[0]), 17, 29, {4, 1, 10, Deadline()},
                               fixture.Operation};
            boundary::FramedEndpoint client{std::move(pair[1]), ReadBodyLimit};
            std::optional<std::expected<SReadReceipt, SReadFailure>> receipt;
            SCallState state{server, receipt};
            std::stop_source stop;
            SReadRequest request{{17, 29, 1}, 1};
            switch (scenario)
            {
            case 0:
                request.Identity.Session = 18;
                break;
            case 1:
                request.Identity.Resource = 30;
                break;
            case 2:
                request.Count = 5;
                break;
            case 3:
                Send(client, request);
                Check(fixture.Call(state, scope));
                Reply(client, request, "U");
                // Replay after a successful operation.
                break;
            case 4:
                state.Revoke = &authority.Revoker;
                break;
            case 5:
                stop.request_stop();
                state.Stop = stop.get_token();
                break;
            case 6:
                client.Close();
                break;
            }
            if (scenario != 6)
                Send(client, request);
            Check(!fixture.Call(state, scope));
            Check(receipt && !*receipt && receipt->error().Outcome == EReadOutcome::NotExecuted);
            Check(!server.IsActive());
            Check(server.Usage().Requests == ((scenario == 3 || scenario == 4) ? 1U : 0U));
        }
    }
#endif
} // namespace

int main(int argc, char** argv)
{
    Check(argc == 2);
    Protocol();
#if defined(_WIN32) || defined(__linux__)
    NativeChannel(argv[1]);
    Refusals(argv[1]);
#else
    (void)argv;
    Check(!boundary::LocalEndpoint::CreatePair());
#endif
    std::cout << "Bounded resource read mediation foundation: OK\n";
    return EXIT_SUCCESS;
}
