#include <ue/instance/RemoteSession.hpp>

#include "M06IntegratedEffect.hpp"

#include <openssl/pem.h>

#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <latch>
#include <memory>
#include <optional>
#include <source_location>
#include <thread>
#include <type_traits>

#if defined(UE_REMOTE_INSTANCE_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue;
    using namespace ue::instance;
    using namespace ue::instance::remote;
    using namespace ue::authority;
    using namespace ue::contract;
    using namespace ue::contributions;
    using namespace ue::information;
    using namespace ue::invocation;
    namespace native = ue::instance::remote::detail;
    namespace wire = ue::process::interaction;
    namespace fs = std::filesystem;

    static_assert(!std::is_copy_constructible_v<RemoteListener>);
    static_assert(!std::is_move_constructible_v<RemoteSession>);

    template <typename T>
    void Check(const T& condition, std::source_location where = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Remote instance check failed at line " << where.line() << '\n';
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

    constexpr wire::SDescriptionView Description{
        wire::EProfile::ProtectedScalar, {1, 0, 0},       {1, 0, 0},
        "demo.instance.scalar",          "demo.function", "demo.instance.contract"};

    execution::Deadline Deadline()
    {
        return execution::MonotonicClock::now() + std::chrono::seconds{12};
    }

    struct SCredential
    {
        native::Key PrivateKey{nullptr, EVP_PKEY_free};
        native::Certificate Cert{nullptr, X509_free};
    };

    SCredential Generate(long serial, const char* commonName)
    {
        SCredential value;
        value.PrivateKey.reset(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"));
        value.Cert.reset(X509_new());
        Check(value.PrivateKey && value.Cert);
        auto* cert = value.Cert.get();
        Check(X509_set_version(cert, 2) == 1);
        Check(ASN1_INTEGER_set(X509_get_serialNumber(cert), serial) == 1);
        Check(X509_gmtime_adj(X509_getm_notBefore(cert), -60) != nullptr);
        Check(X509_gmtime_adj(X509_getm_notAfter(cert), 3600) != nullptr);
        Check(X509_set_pubkey(cert, value.PrivateKey.get()) == 1);
        auto* subject = X509_get_subject_name(cert);
        Check(X509_NAME_add_entry_by_txt(subject, "CN", MBSTRING_ASC,
                                         reinterpret_cast<const unsigned char*>(commonName), -1, -1,
                                         0) == 1);
        Check(X509_set_issuer_name(cert, subject) == 1);
        Check(X509_sign(cert, value.PrivateKey.get(), EVP_sha256()) > 0);
        return value;
    }

    SAddress Loopback(bool ipv6, std::uint16_t port = 0)
    {
        SAddress address{};
        address.Port = port;
        if (ipv6)
        {
            address.Family = EAddressFamily::IPv6;
            address.Bytes.back() = 1;
        }
        else
        {
            address.Bytes[0] = 127;
            address.Bytes[3] = 1;
        }
        return address;
    }

    // A numeric private IPv4 address is an explicit test endpoint, never peer authority.
    std::optional<SAddress> PrivateAddress(std::string_view text)
    {
        SAddress address{};
        for (std::size_t i = 0; i < 4; ++i)
        {
            const auto dot = text.find('.');
            if ((dot == std::string_view::npos) != (i == 3))
                return {};
            const auto part = text.substr(0, dot);
            if (part.empty() || part.size() > 3 || (part.size() > 1 && part.front() == '0'))
                return {};
            const auto end = part.data() + part.size();
            const auto result = std::from_chars(part.data(), end, address.Bytes[i]);
            if (result.ec != std::errc{} || result.ptr != end)
                return {};
            if (i != 3)
                text.remove_prefix(dot + 1);
        }
        const auto first = address.Bytes[0];
        const auto second = address.Bytes[1];
        if (first == 10 || (first == 172 && second >= 16 && second <= 31) ||
            (first == 192 && second == 168))
            return address;
        return {};
    }

    bool LabScenario(std::string_view name)
    {
        return name == "good" || name == "wrong-pin" || name == "wrong-trust" || name == "stale" ||
               name == "version" || name == "no-grant" || name == "revoked" || name == "quota" ||
               name == "invocation-denial" || name == "disconnect" || name == "cancel" ||
               name == "partition" || name == "restart" || name == "idle" ||
               name == "measure-good" || name == "measure-idle";
    }

    // Only the qualification harness establishes trust through an isolated,
    // caller-selected directory. Each private key remains in its own process.
    void Publish(const fs::path& directory, bool server, const SRemoteIdentity& identity,
                 std::uint16_t port, X509* certificate)
    {
        std::array<std::byte, 98> header{};
        native::WriteIdentity(std::span{header}.first(96), identity);
        boundary::detail::WriteUnsigned(std::span{header}.last(2), port);
        native::Bio pem{BIO_new(BIO_s_mem()), BIO_free_all};
        Check(pem && PEM_write_bio_X509(pem.get(), certificate) == 1);
        char* bytes = nullptr;
        const auto size = BIO_get_mem_data(pem.get(), &bytes);
        Check(size > 0 && size <= 16384);
        const auto name = directory / (server ? "server" : "client");
        const auto temporary = directory / (server ? "server.tmp" : "client.tmp");
        {
            std::ofstream output{temporary, std::ios::binary};
            output.write(reinterpret_cast<const char*>(header.data()),
                         static_cast<std::streamsize>(header.size()));
            output.write(bytes, static_cast<std::streamsize>(size));
            output.close();
            Check(output);
        }
        fs::rename(temporary, name);
    }

    struct SPublication
    {
        SRemoteIdentity Identity;
        std::uint16_t Port;
        native::Certificate Cert{nullptr, X509_free};
    };

    SPublication Discover(const fs::path& directory, bool server, execution::Deadline deadline)
    {
        const auto name = directory / (server ? "client" : "server");
        std::ifstream input;
        std::array<std::byte, 98> header{};
        // A newly renamed fixture can briefly be inaccessible on Windows.
        // Retry only acquisition of the publication, not authentication.
        do
        {
            input.clear();
            input.open(name, std::ios::binary);
            if (input)
            {
                input.read(reinterpret_cast<char*>(header.data()),
                           static_cast<std::streamsize>(header.size()));
                if (input)
                    break;
                input.close();
            }
            if (execution::MonotonicClock::now() >= deadline)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
        } while (true);
        Check(input);
        SPublication result{};
        std::copy_n(header.begin(), 32, result.Identity.Logical.begin());
        std::copy_n(header.begin() + 32, 32, result.Identity.Incarnation.begin());
        std::copy_n(header.begin() + 64, 32,
                    std::as_writable_bytes(std::span{result.Identity.Certificate}).begin());
        result.Port =
            static_cast<std::uint16_t>(boundary::detail::ReadUnsigned(std::span{header}.last(2)));
        const auto pem = std::make_unique<std::array<char, 16385>>();
        input.read(pem->data(), static_cast<std::streamsize>(pem->size()));
        const auto size = input.gcount();
        Check(input.eof() && size > 0 && size <= 16384);
        native::Bio source{BIO_new_mem_buf(pem->data(), static_cast<int>(size)), BIO_free_all};
        Check(source);
        result.Cert.reset(PEM_read_bio_X509(source.get(), nullptr, nullptr, nullptr));
        Check(result.Cert && native::Valid(result.Identity));
        Check(Take(native::Pin(result.Cert.get())) == result.Identity.Certificate);
        return result;
    }

    void Controls()
    {
        for (const auto* address : {"10.0.0.1", "172.16.0.1", "172.31.255.254", "192.168.1.1"})
            Check(PrivateAddress(address));
        for (const auto* address : {"", "0.0.0.0", "127.0.0.1", "::1", "192.0.2.1", "172.15.0.1",
                                    "172.32.0.1", "10.0.0.256", "10.0.01.2", "10..1.1", "10.1.2",
                                    "10.1.2.3.", "10.1.2.3:9", "localhost"})
            Check(!PrivateAddress(address));
        Check(LabScenario("good") && !LabScenario("integrated-good") && !LabScenario("unknown"));
        const auto credential = Generate(1, "control");
        Check(!NewIdentity({}, credential.Cert.get()));
        Identity logical{};
        logical.front() = std::byte{1};
        const auto first = Take(NewIdentity(logical, credential.Cert.get()));
        const auto second = Take(NewIdentity(logical, credential.Cert.get()));
        Check(first.Logical == second.Logical && first.Certificate == second.Certificate &&
              first.Incarnation != second.Incarnation);
        auto invalid = Loopback(false);
        invalid.Bytes.back() = 1;
        Check(!RemoteListener::Open(invalid));
        auto listener = Take(RemoteListener::Open(Loopback(false)));
        Check(listener->BoundAddress().Port != 0);
        Check(!RemoteEndpoint::Connect(Loopback(false), {}, Deadline()));
        std::stop_source stop;
        stop.request_stop();
        const auto cancelled = listener->Accept({}, Deadline(), stop.get_token());
        Check(!cancelled && cancelled.error() == std::errc::operation_canceled);
        const auto expired =
            listener->Accept({}, execution::MonotonicClock::now() + std::chrono::milliseconds{20});
        Check(!expired && expired.error() == std::errc::timed_out);
        Check(!listener->Accept({}, execution::Deadline::max()));
        auto duplicate = RemoteListener::Open(listener->BoundAddress());
        Check(!duplicate);
    }

    struct SGate
    {
        SRemoteIdentity Local;
        SRemoteIdentity Peer;
        bool Initial = true;
        bool Final = true;
        bool Invocation = true;
        std::latch* Entered = nullptr;
        std::latch* Proceed = nullptr;
    };

    bool Allow(const SRemoteIdentity& local, const SRemoteIdentity& peer,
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

    // Test-owned markers cross the controller boundary, never the remote data path.
    void PublishMarker(const fs::path& path, std::string_view value)
    {
        auto temporary = path;
        temporary += ".tmp";
        Check(!fs::exists(path) && !fs::exists(temporary));
        std::ofstream output{temporary, std::ios::binary};
        output << value;
        output.close();
        Check(output);
        fs::rename(temporary, path);
    }

    void WaitForRelease(const fs::path& directory, execution::Deadline deadline)
    {
        PublishMarker(directory / "ready", "ready\n");
        const auto release = directory / "release";
        while (!fs::exists(release))
        {
            Check(execution::MonotonicClock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
        }
        std::ifstream input{release, std::ios::binary};
        const std::string value{std::istreambuf_iterator<char>{input},
                                std::istreambuf_iterator<char>{}};
        Check(value == "go\n" && execution::MonotonicClock::now() < deadline);
    }

    struct SRestartEffect
    {
        fs::path Marker;
        execution::Deadline Deadline;
    };

    struct STarget
    {
        std::size_t* Calls;
        std::stop_source* Stop = nullptr;
        const SIntegratedEffect* Integrated = nullptr;
        const SRestartEffect* Restart = nullptr;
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
#if defined(UE_M06_INTEGRATED)
        if (target.Integrated)
            RunM06IntegratedEffect(*target.Integrated, input, output);
        else
#endif
            output = input + 1;
        if (target.Restart)
        {
            Check(*target.Calls == 1 && output == 42);
            PublishMarker(target.Restart->Marker, "effect=1\n");
            // The controller must terminate this test process before a reply.
            std::this_thread::sleep_until(target.Restart->Deadline);
            Check(false);
        }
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

        explicit SFixture(bool disconnect, const SIntegratedEffect* integrated = nullptr,
                          const SRestartEffect* restart = nullptr)
            : Operation(Take(ProtectedOperation::Create<STarget, std::uint64_t, std::uint64_t,
                                                        &CheckTarget, &Execute>(
                  Declarations, Declarations.Properties()[0],
                  Value::Make<STarget>(
                      STarget{&Calls, disconnect ? &Stop : nullptr, integrated, restart})))),
              Requirements{std::cref(Declarations.Properties()[1])},
              Mappings{SEffectBinding{std::ref(Operation), Requirements}},
              Effects(Take(EffectBindings::Create(Contribution, Mappings)))
        {
        }

        SFixture(const SFixture&) = delete;
        SFixture& operator=(const SFixture&) = delete;
    };

    void RawInvoke(native::RemoteFramedEndpoint& channel, execution::Deadline deadline,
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
        return scenario == "wrong-pin" || scenario == "wrong-trust" || scenario == "stale" ||
               scenario == "version" || scenario == "initial-denial" || scenario == "final-denial";
    }

    template <typename Work> void Measure(std::string_view label, Work work)
    {
#if defined(UE_REMOTE_INSTANCE_ALLOCATION_BENCHMARK)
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

    void DirectClient(std::unique_ptr<RemoteEndpoint> endpoint, const SRemoteIdentity& local,
                      const SRemoteIdentity& peer, SRemotePolicy policy, SRemoteLimits limits,
                      const ContributionBinding& binding)
    {
        native::Description canonical{};
        Check(wire::EncodeDescription(Description, canonical));
        Check(native::ValidLimits(limits) && native::Distinct(local, peer));
        Check(endpoint->LocalPin() == local.Certificate && endpoint->PeerPin() == peer.Certificate);
        Check(native::Allowed(policy, local, peer, canonical, EPhase::Initial));
        native::RemoteFramedEndpoint channel{std::move(endpoint), native::BodyLimit};
        Check(native::Negotiate(channel, local, peer, false, canonical, policy, limits, {}));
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

    void Peer(bool server, const fs::path& directory, std::string_view scenario,
              const fs::path& producer, std::optional<SAddress> lab = {})
    {
        auto deadline = Deadline();
        const bool measured = scenario == "measure-good" || scenario == "measure-idle";
        if (measured)
            scenario.remove_prefix(std::string_view{"measure-"}.size());
        const bool integrated = scenario.starts_with("integrated-");
        Check(integrated == !producer.empty());
        if (integrated)
            scenario.remove_prefix(std::string_view{"integrated-"}.size());
        SIntegratedEffect effect{producer, directory / "producer.marker",
                                 directory / "host-resource", deadline};
        if (integrated && server)
        {
            std::ofstream file{effect.Resource, std::ios::binary};
            file << ")x";
            file.close();
            Check(file);
        }
        auto address = lab.value_or(Loopback(scenario == "ipv6"));
        const auto credential = Generate(server ? 1 : 2, server ? "server" : "client");
        Identity logical{};
        logical[0] = server ? std::byte{1} : std::byte{2};
        const auto local = Take(NewIdentity(logical, credential.Cert.get()));
        std::unique_ptr<RemoteListener> listener;
        if (server)
            listener = Take(RemoteListener::Open(address));
        Publish(directory, server, local, server ? listener->BoundAddress().Port : 0,
                credential.Cert.get());
        const auto preparation =
            lab ? execution::MonotonicClock::now() + std::chrono::seconds{45} : deadline;
        const auto publication = Discover(directory, server, preparation);
        if (lab)
        {
            Check(server ? publication.Port == 0 : publication.Port >= 1024);
            deadline = scenario == "partition" || scenario == "restart"
                           ? execution::MonotonicClock::now() + std::chrono::seconds{30}
                           : Deadline();
        }
        address.Port = publication.Port;
        auto peer = publication.Identity;
        Check(peer.Logical[0] == (server ? std::byte{2} : std::byte{1}));
        STlsCredentials credentials{credential.Cert.get(), credential.PrivateKey.get(),
                                    publication.Cert.get(), peer.Certificate};
        if (!server && scenario == "wrong-pin")
            credentials.PeerPin.front() ^= 1;
        if (!server && scenario == "wrong-trust")
            credentials.TrustAnchor = credential.Cert.get();
        if (!server && scenario == "stale")
            peer.Incarnation.back() ^= std::byte{1};
        auto selected = Description;
        if (!server && scenario == "version")
            selected.ContractVersion = {2, 0, 0};
        SGate gate{local, peer};
        if (server && scenario == "initial-denial")
            gate.Initial = false;
        if (server && scenario == "final-denial")
            gate.Final = false;
        const SRemotePolicy policy{&Allow, &gate};
        const bool multiple = scenario == "quota" || scenario == "replay";
        const SRemoteLimits limits{
            multiple ? 2U : 1U,
            scenario == "expiry"
                ? std::min(deadline, execution::MonotonicClock::now() + std::chrono::seconds{2})
                : deadline};
        const SRestartEffect restart{directory / "effect", deadline};
        SFixture fixture{scenario == "disconnect", integrated && server ? &effect : nullptr,
                         server && scenario == "restart" ? &restart : nullptr};

        const auto report = [&](std::string_view outcome)
        {
            if (lab || measured)
                std::cout << (server ? "server " : "client ") << scenario << ' ' << outcome
                          << " effects=" << fixture.Calls << '\n';
        };
        const auto connect = [&]
        { return RemoteEndpoint::Connect(address, credentials, deadline); };
        if (!server && (scenario == "bench-direct" || scenario == "bench-engine"))
        {
            if (scenario == "bench-direct")
                Measure("Direct authenticated TCP/TLS interaction",
                        [&]
                        {
                            DirectClient(Take(connect()), local, peer, policy, limits,
                                         fixture.Binding);
                        });
            else
                Measure("Engine authenticated TCP/TLS interaction",
                        [&]
                        {
                            auto session = Take(RemoteSession::Open(Take(connect()), local, peer,
                                                                    selected, policy, limits));
                            Check(Take(session->Invoke(fixture.Binding, 41, policy)) == 42);
                            Check(session->Close());
                        });
            return;
        }
        // Only the client measures elapsed time. Never subtract clocks on different peers.
        using Clock = execution::MonotonicClock;
        const auto start = measured ? Clock::now() : Clock::time_point{};
        auto connected = server ? listener->Accept(credentials, deadline) : connect();
        if (!connected && (scenario == "wrong-pin" || scenario == "wrong-trust"))
        {
            Check(fixture.Calls == 0);
            if (lab && !server)
                Check(connected.error() == std::errc::permission_denied ||
                      connected.error() == std::errc::protocol_error);
            report("tls-refused");
            return;
        }
        const auto transport = measured ? Clock::now() : Clock::time_point{};
        auto endpoint = Take(std::move(connected));
        if (server)
        {
            const auto busy = listener->Accept(credentials, deadline);
            Check(!busy && busy.error() == std::errc::device_or_resource_busy);
        }

        if (!server && (scenario == "replay" || scenario == "malformed"))
        {
            native::Description canonical{};
            Check(wire::EncodeDescription(selected, canonical));
            native::RemoteFramedEndpoint channel{std::move(endpoint), native::BodyLimit};
            Check(native::Negotiate(channel, local, peer, false, canonical, policy, limits, {}));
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

        auto opened =
            RemoteSession::Open(std::move(endpoint), local, peer, selected, policy, limits);
        if (AuthenticationFailure(scenario))
        {
            Check(!opened && fixture.Calls == 0);
            report("session-refused");
            return;
        }
        auto session = Take(std::move(opened));
        Check(session->IsActive());
        const auto negotiated = measured ? Clock::now() : Clock::time_point{};
        if (scenario == "partition")
        {
            Check(lab);
            WaitForRelease(directory, deadline);
        }
        std::string_view partitionOutcome;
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
            else if (scenario == "cancel" || scenario == "idle" || scenario == "partition")
            {
                Check(!first && first.error().Outcome == EOutcome::NotDispatched &&
                      fixture.Calls == 0);
                if (scenario == "partition")
                {
                    Check(first.error().Error == std::errc::timed_out);
                    partitionOutcome = "not-dispatched";
                }
            }
            else if (scenario == "restart")
                Check(false); // The controller must have terminated the server.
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
            else if (scenario == "idle")
            {
                // Fresh authentication is not an implicit request or a replay.
            }
            else
            {
                std::stop_source cancellation;
                if (scenario == "cancel")
                    cancellation.request_stop();
                const auto result =
                    session->Invoke(fixture.Binding, 41, policy, cancellation.get_token());
                if (scenario == "no-grant" || scenario == "invocation-denial" ||
                    scenario == "expiry")
                    Check(!result && result.error().Outcome == EOutcome::NotDispatched);
                else if (scenario == "revoked" || scenario == "disconnect" || scenario == "restart")
                    Check(!result && result.error().Outcome == EOutcome::Indeterminate);
                else if (scenario == "cancel")
                    Check(!result && result.error().Outcome == EOutcome::NotDispatched &&
                          result.error().Error == std::errc::operation_canceled);
                else if (scenario == "partition")
                {
                    Check(!result && (result.error().Outcome == EOutcome::NotDispatched ||
                                      result.error().Outcome == EOutcome::Indeterminate));
                    partitionOutcome = result.error().Outcome == EOutcome::NotDispatched
                                           ? "not-dispatched"
                                           : "indeterminate";
                }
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
        const auto finished = measured ? Clock::now() : Clock::time_point{};
        Check(session->Close());
        Check(!session->IsActive());
        if (measured && !server)
        {
            const auto closed = Clock::now();
            const auto ns = [](Clock::duration value)
            { return std::chrono::duration_cast<std::chrono::nanoseconds>(value).count(); };
            std::cout << ns(transport - start) << ' ' << ns(negotiated - transport) << ' '
                      << ns(finished - negotiated) << ' ' << ns(closed - finished) << ' ';
        }
        if (scenario == "revoked" || scenario == "disconnect" || scenario == "restart")
            report("indeterminate");
        else if (scenario == "no-grant" || scenario == "invocation-denial" || scenario == "cancel")
            report("not-dispatched");
        else if (scenario == "idle")
            report("idle-no-request");
        else if (scenario == "partition")
        {
            Check(!partitionOutcome.empty());
            report(partitionOutcome);
        }
        else if (scenario == "quota")
            report("confirmed-42-twice-then-refused");
        else if (scenario == "good")
            report("confirmed-42");
        else
            Check(!lab);
        if (integrated && server)
        {
            if (fixture.Calls == 0)
                Check(!fs::exists(effect.Marker));
            else
            {
                std::ifstream marker{effect.Marker, std::ios::binary};
                const std::string events{std::istreambuf_iterator<char>{marker},
                                         std::istreambuf_iterator<char>{}};
                Check(events == "SHIIE" && fixture.Calls == 1);
            }
        }
    }

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "controls")
    {
        Controls();
        return EXIT_SUCCESS;
    }
    if (argc >= 2 && std::string_view{argv[1]} == "--two-host")
    {
        if (argc != 6 || !LabScenario(argv[4]))
            return EXIT_FAILURE;
        const std::string_view role{argv[2]};
        const auto address = PrivateAddress(argv[5]);
        if (!address || (role != "server" && role != "client"))
            return EXIT_FAILURE;
        Peer(role == "server", argv[3], argv[4], {}, address);
        return EXIT_SUCCESS;
    }
    Check(argc == 4 || argc == 5);
    const std::string_view role = argv[1];
    Check(role == "server" || role == "client");
    Peer(role == "server", argv[2], argv[3], argc == 5 ? fs::path{argv[4]} : fs::path{});
    return EXIT_SUCCESS;
}
