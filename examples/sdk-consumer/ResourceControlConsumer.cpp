#include <ue/resource/LinuxRead.hpp>
#include <ue/resource/WindowsRead.hpp>

#if defined(_WIN32)
#include <aclapi.h>
#include <fstream>
#endif
#include <ue/resource/ReadSession.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <source_location>
#include <type_traits>

#if defined(UE_RESOURCE_CONTROL_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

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

    [[maybe_unused]] void Protocol()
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

    struct SDisconnectTarget
    {
        FileReadAccess File;
        boundary::FramedEndpoint* Peer;
        std::size_t* ReadBytes;
    };

    TResult<void> CheckDisconnect(const SDisconnectTarget& target)
    {
        return CheckFileRead(target.File);
    }

    TResult<void> PerformDisconnect(SDisconnectTarget& target, const std::uint32_t& count,
                                    SFileReadResult& result)
    {
        const auto read = PerformFileRead(target.File, count, result);
        if (read)
        {
            *target.ReadBytes = result.Count;
            target.Peer->Close();
        }
        return read;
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
            {.Effects = EDeclarationCoverage::Complete,
             .Authority = EDeclarationCoverage::Complete}));
        ContractView Contract =
            Take(ContractView::Create(Signature, {.Declarations = std::cref(Declarations)}));
        ContributionDescriptor Descriptor = Take(
            ContributionDescriptor::Create(Take(ContributionId::Parse("demo.resource")), {1, 0, 0},
                                           Take(ContributionKindId::Parse("demo.native"))));
        ContributionView Contribution = Take(ContributionView::Create(Descriptor, Contract));
        ContributionBinding Binding = Take(ContributionBinding::Create(Contract, Contribution));
        ProtectedOperation Operation;
        std::array<std::reference_wrapper<const ContractProperty>, 1> Requirements;
        std::array<SEffectBinding, 1> Mappings;
        EffectBindings Effects;

        ProtectedOperation Open(const std::filesystem::path& path, boundary::FramedEndpoint* peer,
                                std::size_t* readBytes)
        {
            if (peer)
                return Take(
                    ProtectedOperation::Create<SDisconnectTarget, std::uint32_t, SFileReadResult,
                                               &CheckDisconnect, &PerformDisconnect>(
                        Declarations, Declarations.Properties()[0],
                        Value::Make<SDisconnectTarget>(
                            SDisconnectTarget{Take(GrantFileRead(path)), peer, readBytes})));
            return Take(ProtectedOperation::Create<FileReadAccess, std::uint32_t, SFileReadResult,
                                                   &CheckFileRead, &PerformFileRead>(
                Declarations, Declarations.Properties()[0],
                Value::Make<FileReadAccess>(Take(GrantFileRead(path)))));
        }

        explicit SFixture(const std::filesystem::path& path,
                          boundary::FramedEndpoint* peer = nullptr,
                          std::size_t* readBytes = nullptr)
            : Operation(Open(path, peer, readBytes)),
              Requirements{std::cref(Declarations.Properties()[1])},
              Mappings{SEffectBinding{std::ref(Operation), Requirements}},
              Effects(Take(EffectBindings::Create(Contribution, Mappings)))
        {
        }

        SFixture(const SFixture&) = delete;
        SFixture& operator=(const SFixture&) = delete;

        InvocationResult Call(SCallState& state, AuthorityScopeView scope)
        {
            const auto endpoint = Take(
                ProtectedInvocationEndpoint::Create(Effects, &Serve, ValueView::Borrow(state)));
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
        Check(client.Receive(received, {}, Deadline()).Stop == execution::ETransferStop::Completed);
        const auto reply = Take(DecodeReadReply(received, request));
        const auto actual = boundary::detail::Text(reply.Bytes);
        Check(actual == expected);
    }

    [[maybe_unused]] void NativeChannel(const std::filesystem::path& path)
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

    [[maybe_unused]] void BoundaryOutcomes(const std::filesystem::path& path)
    {
        {
            auto pair = Take(boundary::LocalEndpoint::CreatePair());
            boundary::FramedEndpoint client{std::move(pair[1]), ReadBodyLimit};
            std::size_t readBytes = 0;
            SFixture fixture{path, &client, &readBytes};
            auto grant = Take(AuthorityGrant::Issue(fixture.Operation, fixture.Requirements[0]));
            const std::array scope{std::cref(grant)};
            ReadSession server{
                std::move(pair[0]), 17, 29, {4, 2, 8, Deadline()}, fixture.Operation};
            std::optional<std::expected<SReadReceipt, SReadFailure>> receipt;
            SCallState state{server, receipt};
            Send(client, {{17, 29, 1}, 4});
            Check(!fixture.Call(state, scope));
            Check(receipt && !*receipt && receipt->error().Outcome == EReadOutcome::Indeterminate);
            Check(readBytes == 4 && !server.IsActive() && server.Usage().Requests == 1 &&
                  server.Usage().ReservedBytes == 4);
            Check(!fixture.Call(state, scope));
            Check(receipt && !*receipt && receipt->error().Outcome == EReadOutcome::NotExecuted);
            Check(server.Usage().Requests == 1 && readBytes == 4);
        }
        {
            SFixture fixture{path};
            auto grant = Take(AuthorityGrant::Issue(fixture.Operation, fixture.Requirements[0]));
            const std::array scope{std::cref(grant)};
            auto pair = Take(boundary::LocalEndpoint::CreatePair());
            ReadSession server{std::move(pair[0]),
                               17,
                               29,
                               {MaximumReadBytes, 2, 3 * MaximumReadBytes, Deadline()},
                               fixture.Operation};
            boundary::FramedEndpoint client{std::move(pair[1]), ReadBodyLimit};
            std::optional<std::expected<SReadReceipt, SReadFailure>> receipt;
            SCallState state{server, receipt};
            const SReadRequest first{{17, 29, 1}, MaximumReadBytes};
            Send(client, first);
            Check(fixture.Call(state, scope));
            Reply(client, first, "Universal Engine resource control");
            const SReadRequest second{{17, 29, 2}, MaximumReadBytes};
            Send(client, second);
            Check(fixture.Call(state, scope));
            Reply(client, second, "");
            Check(server.Usage().Requests == 2 &&
                  server.Usage().ReservedBytes == 2 * MaximumReadBytes);
            Send(client, {{17, 29, 3}, 1});
            Check(!fixture.Call(state, scope));
            Check(receipt && !*receipt && receipt->error().Error == std::errc::no_buffer_space);
            Check(server.Usage().Requests == 2 && !server.IsActive());
        }
    }

    [[maybe_unused]] void Refusals(const std::filesystem::path& path)
    {
        for (unsigned int scenario = 0; scenario < 7; ++scenario)
        {
            SFixture fixture{path};
            auto authority =
                Take(SControlledAuthority::Issue(fixture.Operation, fixture.Requirements[0]));
            const std::array scope{std::cref(authority.Grant)};
            auto pair = Take(boundary::LocalEndpoint::CreatePair());
            ReadSession server{
                std::move(pair[0]), 17, 29, {4, 1, 10, Deadline()}, fixture.Operation};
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

#if defined(__linux__) && defined(__x86_64__)
    struct SLinuxCallState
    {
        const SLinuxReadRequest& Request;
        const ProtectedOperation& Operation;
        SLinuxReadPolicy Policy;
        std::optional<std::expected<SLinuxReadReceipt, SLinuxReadFailure>>& Receipt;
        bool Direct = false;
    };

    TResult<void> ServeLinux(ValueView state, ArgumentSequenceView, ProtectedEffectAccess& access,
                             InvocationOutputWriter&)
    {
        const auto* call = state.TryGet<SLinuxCallState>();
        if (!call)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        call->Receipt.emplace(
            call->Direct ? ue::resource::detail::RunLinuxReadSnapshot(call->Request, call->Policy,
                                                                      call->Operation, access)
                         : RunLinuxRead(call->Request, call->Policy, call->Operation, access));
        if (!*call->Receipt)
            return std::unexpected(call->Receipt->error().Native.Error);
        return {};
    }

    struct SLinuxGate
    {
        const ProtectedOperation* Operation;
        unsigned int Calls = 0;
        bool Final = true;
    };

    bool AllowLinux(const SLinuxReadRequest& request, const ProtectedOperation& operation,
                    isolation::ELinuxNativePhase phase, void* context) noexcept
    {
        auto& gate = *static_cast<SLinuxGate*>(context);
        ++gate.Calls;
        return gate.Operation == &operation && request.Session == 17 && request.Resource == 29 &&
               (phase == isolation::ELinuxNativePhase::InitialAuthority || gate.Final);
    }

    SLinuxReadRequest LinuxRequest(const char* fixture)
    {
        const isolation::detail::LinuxImageDescriptor file{
            ::open(fixture, O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
        Check(file.Get() >= 0);
        struct stat info{};
        Check(::fstat(file.Get(), &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0 &&
              static_cast<std::uint64_t>(info.st_size) <=
                  isolation::detail::LinuxMaximumImageBytes);
        SLinuxReadRequest request{};
        request.Version = LinuxReadProfileV1;
        request.Native.Version = isolation::LinuxNativeProfileV1;
        request.Native.Executable.resize(static_cast<std::size_t>(info.st_size));
        std::size_t offset = 0;
        while (offset < request.Native.Executable.size())
        {
            const auto count = ::read(file.Get(), request.Native.Executable.data() + offset,
                                      request.Native.Executable.size() - offset);
            if (count < 0 && errno == EINTR)
                continue;
            Check(count > 0);
            offset += static_cast<std::size_t>(count);
        }
        request.Native.ArtifactSha256 = Take(isolation::detail::HashLinuxImage(file.Get()));
        request.Native.EnvironmentRevision = 1;
        request.Native.AddressSpaceBytes = 64U * 1024U * 1024U;
        request.Native.CpuSeconds = 2;
        request.Native.SupervisionMilliseconds = 5000;
        request.Session = 17;
        request.Resource = 29;
        request.Limits = {4, 2, 6, Deadline()};
        request.Exchanges = 2;
        return request;
    }

    [[maybe_unused]] void LinuxProfile(const std::filesystem::path& path, char** fixtures)
    {
        for (unsigned int scenario = 0; scenario < 6; ++scenario)
        {
            SFixture fixture{path};
            auto grant = Take(AuthorityGrant::Issue(fixture.Operation, fixture.Requirements[0]));
            const std::array scope{std::cref(grant)};
            auto request = LinuxRequest(fixtures[scenario == 2 ? 1 : scenario == 3 ? 2 : 0]);
            SLinuxGate gate{&fixture.Operation};
            if (scenario == 1)
                gate.Final = false;
            if (scenario == 3)
                request.Native.SupervisionMilliseconds = 150;
            if (scenario == 4)
                request.Limits.TotalBytes = 5;
            if (scenario == 5)
                request.Resource = 30;
            std::optional<std::expected<SLinuxReadReceipt, SLinuxReadFailure>> receipt;
            SLinuxCallState state{
                request, fixture.Operation, {&AllowLinux, &AllowLinux, &gate}, receipt};
            const auto endpoint = Take(ProtectedInvocationEndpoint::Create(
                fixture.Effects, &ServeLinux, ValueView::Borrow(state)));
            const auto invoked =
                InvokeProtected(fixture.Binding, endpoint, {}, scope, {.Admit = &Admit});
            if (scenario == 0)
            {
                if (receipt && !*receipt)
                    std::cerr << "Linux mediated check: " << receipt->error().Native.NativeCheck
                              << ", " << receipt->error().Native.Error.message() << '\n';
                Check(invoked && receipt && *receipt);
                Check((*receipt)->Native.ExitCode == 42 && (*receipt)->Native.Signal == 0 &&
                      !(*receipt)->Native.SupervisionExpired);
                Check((*receipt)->Usage.Requests == 2 && (*receipt)->Usage.ReservedBytes == 6 &&
                      gate.Calls == 4);
                continue;
            }
            Check(!invoked && receipt && !*receipt);
            const auto& error = receipt->error();
            Check(!error.Native.CleanupError);
            if (scenario == 1 || scenario == 5)
            {
                Check(!error.Native.SubjectMayHaveRun && error.Usage.Requests == 0);
                Check(error.Native.Phase == (scenario == 1
                                                 ? isolation::ELinuxNativePhase::FinalAuthority
                                                 : isolation::ELinuxNativePhase::InitialAuthority));
            }
            else
            {
                Check(error.Native.SubjectMayHaveRun && error.Read &&
                      error.Read->Outcome == EReadOutcome::NotExecuted);
                Check(error.Usage.Requests == (scenario == 3 ? 0U : 1U));
                if (scenario == 3)
                    Check(error.Read->Error == std::errc::timed_out);
            }
        }
        std::cout << "Native Linux mediated execution and failure containment: OK\n";
    }

#endif

#if defined(_WIN32)
    class WindowsReadFixture final
    {
    public:
        WindowsReadFixture()
        {
            Name = L"ue.read." + std::to_wstring(::GetCurrentProcessId()) + L"." +
                   std::to_wstring(::GetTickCount64());
            Directory = std::filesystem::temp_directory_path() / Name;
        }
        WindowsReadFixture(const WindowsReadFixture&) = delete;
        WindowsReadFixture& operator=(const WindowsReadFixture&) = delete;
        ~WindowsReadFixture()
        {
            if (Created)
                (void)::DeleteAppContainerProfile(Name.c_str());
            if (Sid)
                ::FreeSid(Sid);
            if (DirectoryCreated)
            {
                std::error_code error;
                (void)std::filesystem::remove_all(Directory, error);
            }
        }

        void Provision(char** paths)
        {
            Check(std::filesystem::create_directory(Directory));
            DirectoryCreated = true;
            Directory = std::filesystem::canonical(Directory);
            const auto created = ::CreateAppContainerProfile(Name.c_str(), Name.c_str(),
                                                             L"UE read test", nullptr, 0, &Sid);
            Check(created == S_OK && Sid);
            Created = true;
            SetAccess(Directory, GRANT_ACCESS, FILE_GENERIC_READ | FILE_GENERIC_EXECUTE);
            for (std::size_t index = 0; index < Images.size(); ++index)
            {
                Images[index] = Directory / (L"subject-" + std::to_wstring(index) + L".exe");
                Check(
                    std::filesystem::copy_file(std::filesystem::path{paths[index]}, Images[index]));
                SetAccess(Images[index], GRANT_ACCESS, FILE_GENERIC_READ | FILE_GENERIC_EXECUTE);
            }
            Resource = Directory / L"host-only.txt";
            {
                std::ofstream output{Resource, std::ios::binary};
                output << "Universal Engine resource control";
                Check(output);
            }
            SetAccess(Resource, DENY_ACCESS, FILE_GENERIC_READ);
        }

        SWindowsReadRequest Request(std::size_t image) const
        {
            SWindowsReadRequest request{};
            request.Version = WindowsReadProfileV1;
            request.Native.Version = isolation::WindowsLpacProfileV1;
            request.Native.Executable = Images[image].native();
            request.Native.PackageName = Name;
            request.Native.EnvironmentRevision = 1;
            request.Native.JobCommitBytes = 256ULL * 1024 * 1024;
            request.Native.JobUserTimeMilliseconds = 10000;
            request.Native.SupervisionMilliseconds = 10000;
            const isolation::detail::WindowsLpacHandle file{
                ::CreateFileW(request.Native.Executable.c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
            Check(file.Value != INVALID_HANDLE_VALUE);
            request.Native.ArtifactSha256 = Take(isolation::detail::HashWindowsImage(file.Value));
            request.Session = 17;
            request.Resource = 29;
            request.Limits = {4, 2, 6, Deadline()};
            request.Exchanges = 2;
            return request;
        }

        const std::filesystem::path& ResourcePath() const noexcept
        {
            return Resource;
        }

        void Close()
        {
            Check(::DeleteAppContainerProfile(Name.c_str()) == S_OK);
            Created = false;
            std::error_code error;
            (void)std::filesystem::remove_all(Directory, error);
            Check(!error);
            DirectoryCreated = false;
        }

    private:
        void SetAccess(const std::filesystem::path& path, ACCESS_MODE mode, DWORD permissions)
        {
            auto name = path.native();
            PACL old = nullptr;
            PSECURITY_DESCRIPTOR security = nullptr;
            const auto queried =
                ::GetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                        nullptr, nullptr, &old, nullptr, &security);
            struct LocalMemory
            {
                HLOCAL Value;
                ~LocalMemory()
                {
                    if (Value)
                        ::LocalFree(Value);
                }
            } securityOwner{security};
            Check(queried == ERROR_SUCCESS && old);
            EXPLICIT_ACCESSW access{};
            access.grfAccessPermissions = permissions;
            access.grfAccessMode = mode;
            access.grfInheritance = NO_INHERITANCE;
            ::BuildTrusteeWithSidW(&access.Trustee, Sid);
            PACL updated = nullptr;
            const auto merged = ::SetEntriesInAclW(1, &access, old, &updated);
            LocalMemory aclOwner{updated};
            Check(merged == ERROR_SUCCESS);
            Check(::SetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                          nullptr, nullptr, updated, nullptr) == ERROR_SUCCESS);
        }

        std::wstring Name;
        std::filesystem::path Directory;
        std::filesystem::path Resource;
        std::array<std::filesystem::path, 3> Images;
        PSID Sid = nullptr;
        bool Created = false;
        bool DirectoryCreated = false;
    };

    struct SWindowsCallState
    {
        const SWindowsReadRequest& Request;
        const ProtectedOperation& Operation;
        SWindowsReadPolicy Policy;
        std::optional<std::expected<SWindowsReadReceipt, SWindowsReadFailure>>& Receipt;
        bool Direct = false;
    };

    TResult<void> ServeWindows(ValueView state, ArgumentSequenceView, ProtectedEffectAccess& access,
                               InvocationOutputWriter&)
    {
        const auto* call = state.TryGet<SWindowsCallState>();
        if (!call)
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        call->Receipt.emplace(
            call->Direct ? ue::resource::detail::RunWindowsReadSnapshot(call->Request, call->Policy,
                                                                        call->Operation, access)
                         : RunWindowsRead(call->Request, call->Policy, call->Operation, access));
        if (!*call->Receipt)
            return std::unexpected(call->Receipt->error().Native.Error);
        return {};
    }

    struct SWindowsGate
    {
        const ProtectedOperation* Operation;
        unsigned int Calls = 0;
        bool Final = true;
    };

    bool AllowWindows(const SWindowsReadRequest& request, const ProtectedOperation& operation,
                      isolation::EWindowsLpacPhase phase, void* context) noexcept
    {
        auto& gate = *static_cast<SWindowsGate*>(context);
        ++gate.Calls;
        return gate.Operation == &operation && request.Session == 17 && request.Resource == 29 &&
               (phase == isolation::EWindowsLpacPhase::InitialAuthority || gate.Final);
    }

    [[maybe_unused]] void WindowsProfile(char** paths)
    {
        WindowsReadFixture provisioned;
        provisioned.Provision(paths);
        Check(::SetEnvironmentVariableW(L"UE_LPAC_SENTINEL", L"must-not-inherit"));
        for (unsigned int scenario = 0; scenario < 6; ++scenario)
        {
            SFixture fixture{provisioned.ResourcePath()};
            auto grant = Take(AuthorityGrant::Issue(fixture.Operation, fixture.Requirements[0]));
            const std::array scope{std::cref(grant)};
            auto request = provisioned.Request(scenario == 2 ? 1 : scenario == 3 ? 2 : 0);
            SWindowsGate gate{&fixture.Operation};
            if (scenario == 1)
                gate.Final = false;
            if (scenario == 3)
                request.Native.SupervisionMilliseconds = 2000;
            if (scenario == 4)
                request.Limits.TotalBytes = 5;
            if (scenario == 5)
                request.Resource = 30;
            std::optional<std::expected<SWindowsReadReceipt, SWindowsReadFailure>> receipt;
            SWindowsCallState state{
                request, fixture.Operation, {&AllowWindows, &AllowWindows, &gate}, receipt};
            const auto endpoint = Take(ProtectedInvocationEndpoint::Create(
                fixture.Effects, &ServeWindows, ValueView::Borrow(state)));
            const auto invoked =
                InvokeProtected(fixture.Binding, endpoint, {}, scope, {.Admit = &Admit});
            if (receipt && !*receipt)
                std::cout << "Windows mediated scenario " << scenario << ": "
                          << (receipt->error().Native.NativeCheck
                                  ? receipt->error().Native.NativeCheck
                                  : "-")
                          << ", " << receipt->error().Native.Error.message() << '\n';
            if (scenario == 0)
            {
                Check(invoked && receipt && *receipt);
                Check((*receipt)->Native.ExitCode == 42 && !(*receipt)->Native.SupervisionExpired);
                Check((*receipt)->Usage.Requests == 2 && (*receipt)->Usage.ReservedBytes == 6 &&
                      gate.Calls == 4);
                continue;
            }
            Check(!invoked && receipt && !*receipt);
            const auto& error = receipt->error();
            Check(!error.Native.CleanupError);
            if (scenario == 1 || scenario == 5)
            {
                Check(!error.Native.SubjectMayHaveRun && error.Usage.Requests == 0);
                Check(error.Native.Phase == (scenario == 1
                                                 ? isolation::EWindowsLpacPhase::FinalAuthority
                                                 : isolation::EWindowsLpacPhase::InitialAuthority));
            }
            else
            {
                Check(error.Native.SubjectMayHaveRun && error.Read &&
                      error.Read->Outcome == EReadOutcome::NotExecuted);
                Check(error.Usage.Requests == (scenario == 3 ? 0U : 1U));
                if (scenario == 3)
                    Check(error.Read->Error == std::errc::timed_out);
            }
        }
        Check(::SetEnvironmentVariableW(L"UE_LPAC_SENTINEL", nullptr));
        provisioned.Close();
        std::cout << "Native Windows mediated execution and failure containment: OK\n";
    }
#endif
#if defined(UE_RESOURCE_CONTROL_BENCHMARK) || defined(UE_RESOURCE_CONTROL_ALLOCATION_BENCHMARK)
    template <typename Run> void Benchmark(Run run)
    {
        constexpr std::size_t Samples = 7;
        run(true, false);
        run(false, false);
        for (std::size_t i = 0; i < Samples; ++i)
        {
            run(i % 2 == 0, true);
            run(i % 2 != 0, true);
        }
    }

    template <typename Invoke> void Measure(bool direct, bool record, Invoke invoke)
    {
#if defined(UE_RESOURCE_CONTROL_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            ue::benchmarks::AllocationScope tracking{stats};
            invoke();
        }
        Check(stats.Allocations == stats.Deallocations);
        if (record)
            std::cout << (direct ? "Direct snapshot" : "Owned snapshot")
                      << ": allocations=" << stats.Allocations << ", bytes=" << stats.RequestedBytes
                      << ", deallocations=" << stats.Deallocations << '\n';
#else
        const auto start = std::chrono::steady_clock::now();
        invoke();
        const auto end = std::chrono::steady_clock::now();
        if (record)
            std::cout << (direct ? "Direct snapshot" : "Owned snapshot") << ": ns="
                      << std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()
                      << '\n';
#endif
    }

    void NativeBenchmarks(char** argv)
    {
#if defined(UE_RESOURCE_CONTROL_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            ue::benchmarks::AllocationScope tracking{control};
            auto* volatile ptr = new std::byte[257];
            delete[] ptr;
        }
        Check(control.Allocations == 1 && control.Deallocations == 1 &&
              control.RequestedBytes >= 257);
#endif
#if defined(_WIN32)
        WindowsReadFixture provisioned;
        provisioned.Provision(argv + 2);
        Benchmark(
            [&](bool direct, bool record)
            {
                SFixture fixture{provisioned.ResourcePath()};
                auto request = provisioned.Request(0);
                SWindowsGate gate{&fixture.Operation};
                std::optional<std::expected<SWindowsReadReceipt, SWindowsReadFailure>> receipt;
                SWindowsCallState state{request,
                                        fixture.Operation,
                                        {&AllowWindows, &AllowWindows, &gate},
                                        receipt,
                                        direct};
                const auto endpoint = Take(ProtectedInvocationEndpoint::Create(
                    fixture.Effects, &ServeWindows, ValueView::Borrow(state)));
#elif defined(__linux__) && defined(__x86_64__)
        Benchmark([&](bool direct, bool record) {
            SFixture fixture{argv[1]};
            auto request = LinuxRequest(argv[2]);
            SLinuxGate gate{&fixture.Operation};
            std::optional<std::expected<SLinuxReadReceipt, SLinuxReadFailure>> receipt;
            SLinuxCallState state{
                request, fixture.Operation, {&AllowLinux, &AllowLinux, &gate}, receipt, direct};
            const auto endpoint = Take(ProtectedInvocationEndpoint::Create(
                fixture.Effects, &ServeLinux, ValueView::Borrow(state)));
#endif
#if defined(_WIN32) || (defined(__linux__) && defined(__x86_64__))
                auto grant =
                    Take(AuthorityGrant::Issue(fixture.Operation, fixture.Requirements[0]));
                const std::array scope{std::cref(grant)};
                Measure(direct, record,
                        [&]
                        {
                            Check(InvokeProtected(fixture.Binding, endpoint, {}, scope,
                                                  {.Admit = &Admit}));
                            Check(receipt && *receipt && (*receipt)->Native.ExitCode == 42 &&
                                  !(*receipt)->Native.SupervisionExpired);
                            Check((*receipt)->Usage.Requests == 2 &&
                                  (*receipt)->Usage.ReservedBytes == 6 && gate.Calls == 4);
                        });
            });
#if defined(_WIN32)
        provisioned.Close();
#endif
#endif
    }
#endif
#endif
} // namespace

int main(int argc, char** argv)
{
#if defined(UE_RESOURCE_CONTROL_BENCHMARK) || defined(UE_RESOURCE_CONTROL_ALLOCATION_BENCHMARK)
    Check(argc == 5);
    NativeBenchmarks(argv);
#else
    Protocol();
#if defined(_WIN32) || (defined(__linux__) && defined(__x86_64__))
    Check(argc == 5);
#else
    Check(argc == 2);
#endif
#if defined(_WIN32) || defined(__linux__)
    NativeChannel(argv[1]);
    Refusals(argv[1]);
    BoundaryOutcomes(argv[1]);
#if defined(__linux__) && defined(__x86_64__)
    LinuxProfile(argv[1], argv + 2);
#elif defined(_WIN32)
    WindowsProfile(argv + 2);
#endif
#else
    (void)argv;
    Check(!boundary::LocalEndpoint::CreatePair());
#endif
    std::cout << "Bounded resource read mediation: OK\n";
#endif
    return EXIT_SUCCESS;
}
