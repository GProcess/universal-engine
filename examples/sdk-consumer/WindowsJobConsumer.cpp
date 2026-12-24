#include <ue/isolation/WindowsLpac.hpp>
#include <ue/isolation/detail/WindowsAdmission.hpp>
#include <ue/isolation/detail/WindowsJob.hpp>
#include <ue/isolation/detail/WindowsToken.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <type_traits>

#if defined(_WIN32)
#include <aclapi.h>
#endif
#if defined(UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue::isolation;
    using namespace ue::isolation::detail;

    template <typename Condition>
    void Check(const Condition& condition,
               std::source_location where = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Windows job check failed at line " << where.line() << '\n';
            if constexpr (requires { condition.error().message(); })
                std::cerr << condition.error().message() << '\n';
            if constexpr (requires { condition.error().Phase; })
            {
                std::cerr << "Phase: " << static_cast<int>(condition.error().Phase) << '\n';
                std::cerr << "Native error: " << condition.error().Error.message() << '\n';
                std::cerr << "Cleanup: " << condition.error().CleanupError.message() << '\n';
                if constexpr (requires { condition.error().NativeCheck; })
                {
                    if (condition.error().NativeCheck)
                        std::cerr << "Native check: " << condition.error().NativeCheck << '\n';
                }
            }
            throw std::runtime_error("Windows isolation check failed");
        }
    }

    constexpr SWindowsJobLimits Valid{64 * 1024 * 1024, 5000, 1};
    static_assert(ValidWindowsJobLimits(Valid));
    static_assert(!ValidWindowsJobLimits({}));
    static_assert(!ValidWindowsJobLimits({Valid.CommitBytes, 0, Valid.ActiveProcesses}));
    static_assert(!ValidWindowsJobLimits({Valid.CommitBytes, Valid.UserTimeMilliseconds, 0}));
    static_assert(!ValidWindowsJobLimits({0, Valid.UserTimeMilliseconds, Valid.ActiveProcesses}));
    static_assert(!ValidWindowsJobLimits({Valid.CommitBytes,
                                          std::numeric_limits<std::uint64_t>::max(), 1}));
    bool Authorize(const SIsolationRequest&, EAdmissionPhase phase, void* context) noexcept
    {
        ++*static_cast<unsigned int*>(context);
        return phase == EAdmissionPhase::InitialAuthority;
    }

    [[maybe_unused]] void RefusalTests()
    {
        unsigned int calls = 0;
        SIsolationRequest request{};
        const SIsolationPolicy policy{&Authorize, &calls};
        const auto invalid = CheckWindowsAdmission(request, policy);
        Check(!invalid && invalid.error().Reason == EAdmissionReason::InvalidRequest);
        Check(calls == 0);

        request.Subject.Artifact[0] = std::byte{1};
        request.Subject.LaunchPlan[31] = std::byte{2};
        request.Profile.Limits = {1024, 1000, 2000, 1, 16, 0};
        const auto denied = CheckWindowsAdmission(request, {});
        Check(!denied && denied.error().Reason == EAdmissionReason::AuthorityDenied);
        Check(calls == 0);

        for (const auto trust : {ESubjectTrust::Untrusted, ESubjectTrust::Trusted})
        {
            request.Subject.Trust = trust;
            const auto unsupported = CheckWindowsAdmission(request, policy);
            Check(!unsupported && unsupported.error().Phase == EAdmissionPhase::Capability);
            Check(unsupported.error().Reason == EAdmissionReason::MissingGuarantees);
            Check(unsupported.error().Missing == RequiredV1);
            Check(unsupported.error().Error == std::errc::not_supported);
        }
        Check(calls == 2);
    }

#if defined(_WIN32)
    [[maybe_unused]] void TokenTests()
    {
        Check(!VerifyWindowsLpacToken(nullptr, nullptr));
        // This negative control only queries the ordinary current-process token.
        // Its query-only pseudo-handle is borrowed and must not be closed.
        const HANDLE token = ::GetCurrentProcessToken();
        DWORD appContainer = 0;
        DWORD returned = 0;
        if (!::GetTokenInformation(token, TokenIsAppContainer, &appContainer,
                                   static_cast<DWORD>(sizeof(appContainer)), &returned) ||
            returned != sizeof(appContainer) || appContainer != 0)
        {
            Check(false);
            std::abort();
        }
        alignas(DWORD) std::array<std::byte, SECURITY_MAX_SID_SIZE> sid{};
        DWORD size = static_cast<DWORD>(sid.size());
        Check(::CreateWellKnownSid(WinWorldSid, nullptr, sid.data(), &size));
        const auto refused = VerifyWindowsLpacToken(token, sid.data());
        Check(!refused);
    }

    static_assert(!std::is_copy_constructible_v<WindowsJob>);
    static_assert(std::is_nothrow_move_constructible_v<WindowsJob>);
    static_assert(!std::is_move_assignable_v<WindowsJob>);
#endif
    struct NativeGate
    {
        unsigned int Authorization = 0;
        unsigned int Environment = 0;
        bool DenyFinal = false;
        bool DenyEnvironment = false;
    };

    bool NativeAuthorize(const SWindowsLpacRequest&, EWindowsLpacPhase phase,
                         void* context) noexcept
    {
        auto& gate = *static_cast<NativeGate*>(context);
        ++gate.Authorization;
        return phase != EWindowsLpacPhase::FinalAuthority || !gate.DenyFinal;
    }

    bool NativeEnvironment(const SWindowsLpacRequest&, EWindowsLpacPhase, void* context) noexcept
    {
        auto& gate = *static_cast<NativeGate*>(context);
        ++gate.Environment;
        return !gate.DenyEnvironment;
    }

    SWindowsLpacPolicy NativePolicy(NativeGate& gate) noexcept
    {
        return {&NativeAuthorize, &NativeEnvironment, &gate};
    }

    [[maybe_unused]] void NativeRefusals()
    {
        NativeGate gate;
        SWindowsLpacRequest request{};
        const auto missing = RunWindowsLpac(request, NativePolicy(gate));
        Check(!missing && missing.error().Phase == EWindowsLpacPhase::Request);
        request.Version = WindowsLpacProfileV1;
        const auto invalid = RunWindowsLpac(request, NativePolicy(gate));
        Check(!invalid && invalid.error().Phase == EWindowsLpacPhase::Request);
        request.Executable = L"C:\\ue-fixture.exe";
        request.PackageName = L"ue.fixture";
        request.ArtifactSha256[0] = std::byte{1};
        request.EnvironmentRevision = 1;
        request.JobCommitBytes = Valid.CommitBytes;
        request.JobUserTimeMilliseconds = Valid.UserTimeMilliseconds;
        request.SupervisionMilliseconds = 2000;
        Check(ValidWindowsLpacRequest(request));
        Check(gate.Authorization == 0 && gate.Environment == 0);
        const auto denied = RunWindowsLpac(request, {});
        Check(!denied && denied.error().Phase == EWindowsLpacPhase::InitialAuthority);
        gate.DenyEnvironment = true;
        const auto environment = RunWindowsLpac(request, NativePolicy(gate));
        Check(!environment && environment.error().Phase == EWindowsLpacPhase::InitialAuthority);
        Check(gate.Authorization == 1 && gate.Environment == 1);
        Check(!environment.error().SubjectMayHaveRun);
        gate.DenyEnvironment = false;
#if !defined(_WIN32)
        const auto unsupported = RunWindowsLpac(request, NativePolicy(gate));
        Check(!unsupported && unsupported.error().Error == std::errc::not_supported);
        Check(!unsupported.error().SubjectMayHaveRun);
#endif
        request.Executable = L"relative.exe";
        Check(!ValidWindowsLpacRequest(request));
    }

#if defined(_WIN32)
    class Fixture final
    {
    public:
        Fixture()
        {
            Name = L"ue.lpac." + std::to_wstring(::GetCurrentProcessId()) + L"." +
                   std::to_wstring(::GetTickCount64());
            Directory = std::filesystem::temp_directory_path() / Name;
            // Provisioning runs after full construction, so cleanup also
            // covers exceptions during directory canonicalization.
        }

        Fixture(const Fixture&) = delete;
        Fixture& operator=(const Fixture&) = delete;

        ~Fixture()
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

        void Provision(const std::filesystem::path& normal, const std::filesystem::path& waiting)
        {
            Check(std::filesystem::create_directory(Directory));
            DirectoryCreated = true;
            Directory = std::filesystem::canonical(Directory);
            const auto created = ::CreateAppContainerProfile(Name.c_str(), Name.c_str(), L"UE test",
                                                             nullptr, 0, &Sid);
            Check(created == S_OK && Sid);
            Created = true;

            Image = Directory / L"fixture.exe";
            Waiting = Directory / L"waiting.exe";
            const auto privateFile = Directory / L"host-only.txt";
            Check(std::filesystem::copy_file(normal, Image));
            Check(std::filesystem::copy_file(waiting, Waiting));
            {
                std::ofstream output{privateFile, std::ios::binary};
                output << "controlled host-only fixture";
                Check(output);
            }
            SetAccess(Directory, GRANT_ACCESS, FILE_GENERIC_READ | FILE_GENERIC_EXECUTE);
            SetAccess(Image, GRANT_ACCESS, FILE_GENERIC_READ | FILE_GENERIC_EXECUTE);
            SetAccess(Waiting, GRANT_ACCESS, FILE_GENERIC_READ | FILE_GENERIC_EXECUTE);
            SetAccess(privateFile, DENY_ACCESS, FILE_GENERIC_READ);

            // Independent known SHA-256 vector, not a self-referential image check.
            const auto vector = Directory / L"hash.txt";
            {
                std::ofstream output{vector, std::ios::binary};
                output << "abc";
                Check(output);
            }
            const WindowsLpacHandle file{::CreateFileW(
                vector.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr)};
            Check(file.Value != INVALID_HANDLE_VALUE);
#if defined(UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK) && defined(UE_ALLOCATION_FAILURE_INJECTION)
            ue::benchmarks::SAllocationStats failure{};
            failure.FailOnBytes = 16384;
            const auto refused = [&]
            {
                const ue::benchmarks::AllocationScope tracking{failure};
                return HashWindowsImage(file.Value);
            }();
            Check(failure.InjectedFailures == 1 && !refused &&
                  refused.error() == std::errc::not_enough_memory);
            std::cout << "Windows LPAC hash allocation refusal: OK\n";
#endif
            const auto digest = HashWindowsImage(file.Value);
            Check(digest);
            constexpr char expected[] =
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
            constexpr char digits[] = "0123456789abcdef";
            std::string hex;
            for (const auto byte : *digest)
            {
                const auto value = std::to_integer<unsigned int>(byte);
                hex.push_back(digits[value >> 4]);
                hex.push_back(digits[value & 15U]);
            }
            Check(hex == expected);
        }

        void OrdinaryRefusal() const
        {
            SIZE_T size = 0;
            (void)::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
            Check(size != 0);
            std::vector<std::max_align_t> storage((size + sizeof(std::max_align_t) - 1) /
                                                  sizeof(std::max_align_t));
            auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
            if (list == nullptr || !::InitializeProcThreadAttributeList(list, 1, 0, &size))
            {
                Check(false);
                std::abort();
            }
            struct Attributes
            {
                LPPROC_THREAD_ATTRIBUTE_LIST Value;
                ~Attributes()
                {
                    ::DeleteProcThreadAttributeList(Value);
                }
            } owner{list};
            SECURITY_CAPABILITIES capabilities{};
            capabilities.AppContainerSid = Sid;
            Check(::UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,
                                              &capabilities, sizeof(capabilities), nullptr,
                                              nullptr));
            STARTUPINFOEXW startup{};
            startup.StartupInfo.cb = static_cast<DWORD>(sizeof(startup));
            startup.lpAttributeList = list;
            PROCESS_INFORMATION information{};
            constexpr DWORD flags =
                CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT;
            WindowsLpacHandle source;
            const char* sourceCheck = nullptr;
            const auto prepared = PrepareWindowsLpacSource(source.Value, &sourceCheck);
            if (sourceCheck)
                std::cout << "Source token check: " << sourceCheck << '\n';
            Check(prepared);
            Check(::CreateProcessAsUserW(source.Value, Image.c_str(), nullptr, nullptr, nullptr,
                                         FALSE, flags, nullptr, Directory.c_str(),
                                         &startup.StartupInfo, &information));
            const WindowsLpacHandle process{information.hProcess};
            const WindowsLpacHandle thread{information.hThread};
            WindowsLpacHandle token;
            const char* operation = nullptr;
            const auto opened =
                ::OpenProcessToken(process.Value, TOKEN_QUERY | TOKEN_DUPLICATE, &token.Value);
            const auto refused = opened ? VerifyWindowsLpacToken(token.Value, Sid, &operation)
                                        : ue::TResult<void>{std::unexpected(WindowsTokenError())};
            // Never resume the ordinary control. Confirm termination before
            // any assertion that could throw.
            const auto stopped = ::TerminateProcess(process.Value, 1);
            const auto waited = ::WaitForSingleObject(process.Value, 5000);
            Check(stopped && waited == WAIT_OBJECT_0);
            Check(opened);
            if (operation)
                std::cout << "Ordinary AppContainer refusal at " << operation << '\n';
            Check(!refused && refused.error() == std::errc::permission_denied);
            Check(operation && std::string_view{operation} == "token.probe.aap");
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

        SWindowsLpacRequest Request(bool waiting = false) const
        {
            SWindowsLpacRequest request{};
            request.Version = WindowsLpacProfileV1;
            request.Executable = (waiting ? Waiting : Image).native();
            request.PackageName = Name;
            request.EnvironmentRevision = 1;
            request.JobCommitBytes = 256ULL * 1024 * 1024;
            request.JobUserTimeMilliseconds = 10000;
            request.SupervisionMilliseconds = waiting ? 1000 : 10000;
            const WindowsLpacHandle file{::CreateFileW(request.Executable.c_str(), GENERIC_READ,
                                                       FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                                       FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
            Check(file.Value != INVALID_HANDLE_VALUE);
            const auto hash = HashWindowsImage(file.Value);
            Check(hash);
            request.ArtifactSha256 = *hash;
            return request;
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
        std::filesystem::path Image;
        std::filesystem::path Waiting;
        PSID Sid = nullptr;
        bool Created = false;
        bool DirectoryCreated = false;
    };

    [[maybe_unused]] void NativeExecutionTests(Fixture& fixture)
    {
        auto request = fixture.Request();
        NativeGate gate;
        auto wrongHash = request;
        wrongHash.ArtifactSha256[0] ^= std::byte{1};
        const auto wrong = RunWindowsLpac(wrongHash, NativePolicy(gate));
        Check(!wrong && wrong.error().Phase == EWindowsLpacPhase::Preparation);
        Check(!wrong.error().SubjectMayHaveRun && !wrong.error().CleanupError);

        gate = {};
        gate.DenyFinal = true;
        const auto denied = RunWindowsLpac(request, NativePolicy(gate));
        if (!denied && denied.error().Phase != EWindowsLpacPhase::FinalAuthority)
            Check(denied);
        Check(!denied && denied.error().Phase == EWindowsLpacPhase::FinalAuthority);
        Check(!denied.error().SubjectMayHaveRun && !denied.error().CleanupError);
        Check(gate.Authorization == 2 && gate.Environment == 1);

        Check(::SetEnvironmentVariableW(L"UE_LPAC_SENTINEL", L"must-not-inherit"));
        gate = {};
        const auto result = RunWindowsLpac(request, NativePolicy(gate));
        Check(::SetEnvironmentVariableW(L"UE_LPAC_SENTINEL", nullptr));
        if (result)
        {
            std::cout << "LPAC normal exit: 0x" << std::hex << result->ExitCode << std::dec;
            std::cout << ", supervision expired: " << result->SupervisionExpired << '\n';
        }
        Check(result);
        Check(gate.Authorization == 2 && gate.Environment == 2);

        // Prove the waiting image can reach its own entry and return normally
        // before treating expiry of that same image as a supervision test.
        auto waitControl = fixture.Request(true);
        waitControl.SupervisionMilliseconds = 10000;
        gate = {};
        const auto completed = RunWindowsLpac(waitControl, NativePolicy(gate));
        if (completed)
        {
            std::cout << "LPAC wait control exit: 0x" << std::hex << completed->ExitCode;
            std::cout << std::dec << ", expired: " << completed->SupervisionExpired << '\n';
        }
        Check(completed);
        Check(gate.Authorization == 2 && gate.Environment == 2);

        gate = {};
        const auto waited = RunWindowsLpac(fixture.Request(true), NativePolicy(gate));
        if (waited)
        {
            std::cout << "LPAC wait exit: 0x" << std::hex << waited->ExitCode << std::dec;
            std::cout << ", supervision expired: " << waited->SupervisionExpired << '\n';
        }
        Check(waited);
        Check(gate.Authorization == 2 && gate.Environment == 2);
        Check(result->ExitCode == 42 && !result->SupervisionExpired);
        Check(completed->ExitCode == 99 && !completed->SupervisionExpired);
        Check(waited->SupervisionExpired);
        std::cout << "Native Windows LPAC controlled execution: OK\n";
    }

#if defined(UE_WINDOWS_LPAC_BENCHMARK) || defined(UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK)
    void Benchmarks(Fixture& fixture)
    {
        constexpr std::size_t Samples = 7;
        const auto request = fixture.Request();
        // Direct specialized composition on the same immutable request,
        // compared with the public owned snapshot and exception boundary.
        // Both invoke the identical native checks and execute the same fixture.
        auto run = [&](bool engine)
        {
            NativeGate gate;
            const auto policy = NativePolicy(gate);
            auto invoke = [&]()
            {
                if (engine)
                    return RunWindowsLpac(request, policy);
                Check(ValidWindowsLpacRequest(request));
                Check(WindowsLpacAuthorized(request, policy, EWindowsLpacPhase::InitialAuthority));
                return WindowsLpacRunner::Run(request, policy);
            };
            const auto receipt = invoke();
            Check(receipt);
            if (receipt->ExitCode != 42 || receipt->SupervisionExpired)
                std::cout << "LPAC benchmark exit: 0x" << std::hex << receipt->ExitCode << std::dec
                          << ", expired: " << receipt->SupervisionExpired << '\n';
            Check(receipt->ExitCode == 42 && !receipt->SupervisionExpired);
            Check(gate.Authorization == 2 && gate.Environment == 2);
        };
        run(false);
        run(true);
        std::array<double, Samples> direct{}, engine{};
#if defined(UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);
        std::array<ue::benchmarks::SAllocationStats, 2> stats{};
#endif
        for (std::size_t index = 0; index < Samples; ++index)
        {
            for (std::size_t order = 0; order < 2; ++order)
            {
                const bool generic = (index + order) % 2 != 0;
#if defined(UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK)
                const ue::benchmarks::AllocationScope tracking{stats[generic ? 1 : 0]};
                run(generic);
#else
                const auto start = std::chrono::steady_clock::now();
                run(generic);
                auto& values = generic ? engine : direct;
                values[index] = std::chrono::duration<double, std::micro>(
                                    std::chrono::steady_clock::now() - start)
                                    .count();
#endif
            }
        }
#if defined(UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK)
        (void)direct;
        (void)engine;
        for (std::size_t index = 0; index < stats.size(); ++index)
        {
            const auto& item = stats[index];
            std::cout << (index ? "Engine" : "Direct") << " LPAC: " << Samples
                      << " executions, C++ allocations " << item.Allocations << ", bytes "
                      << item.RequestedBytes << ", releases " << item.Deallocations << '\n';
        }
#else
        std::ranges::sort(direct);
        std::ranges::sort(engine);
        std::cout << "Direct LPAC median (us): " << direct[Samples / 2] << '\n';
        std::cout << "Engine LPAC median (us): " << engine[Samples / 2] << '\n';
#endif
    }
#endif
#endif
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    try
    {
#if defined(_WIN32)
        Check(argc == 3);
        Fixture fixture;
        fixture.Provision(argv[1], argv[2]);
#if defined(UE_WINDOWS_LPAC_BENCHMARK) || defined(UE_WINDOWS_LPAC_ALLOCATION_BENCHMARK)
        Benchmarks(fixture);
#else
        Check(ValidWindowsJobLimits(Valid));
        RefusalTests();
        NativeRefusals();
        TokenTests();
        auto invalid = WindowsJob::Create({});
        Check(!invalid && invalid.error() == std::errc::invalid_argument);
        for (unsigned int attempt = 0; attempt < 16; ++attempt)
        {
            auto prepared = WindowsJob::Create(Valid);
            Check(prepared);
            Check(prepared->Verify());
            auto owned = std::move(*prepared);
            Check(!prepared->Verify());
            Check(owned.Verify());
        }
        fixture.OrdinaryRefusal();
        NativeExecutionTests(fixture);
#endif
        fixture.Close();
#else
        (void)argv;
        Check(argc == 1);
        Check(ValidWindowsJobLimits(Valid));
        RefusalTests();
        NativeRefusals();
        std::cout << "Windows LPAC request and strict refusal: OK (native Windows only)\n";
#endif
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
