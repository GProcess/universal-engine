#include "../development/src/WindowsToolOperation.hpp"

#if defined(_WIN32)
#include "NativeSha256.hpp"
#include <ue/development/Tool.hpp>

#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

namespace
{
    namespace fs = std::filesystem;
    using namespace ue::development;
    using namespace ue::development::detail;
    using namespace std::chrono_literals;

    struct SFixture
    {
        fs::path Root;
        WorkspaceRoots Roots;

        SFixture()
        {
            const auto temp = fs::canonical(fs::temp_directory_path());
            std::random_device random;
            for (unsigned attempt = 0; attempt < 32; ++attempt)
            {
                const auto path = temp / ("ue-windows-operation-" + std::to_string(random()) + "-" +
                                          std::to_string(random()));
                if (fs::create_directory(path))
                {
                    Root = path;
                    break;
                }
            }
            if (Root.empty())
                throw std::runtime_error("Cannot create isolated fixture");
            try
            {
                Roots = {Root / "source", Root / "work", Root / "output"};
                for (const auto& path : Roots)
                {
                    fs::create_directory(path);
                    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace);
                }
                fs::create_directory(Root / "outside");
            }
            catch (...)
            {
                std::error_code error;
                fs::remove_all(Root, error);
                throw;
            }
        }

        ~SFixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
        }
    };

    struct SHost
    {
        bool Stable = true;
        bool Trusted = true;
        bool Permit = true;
    };

    bool WorkspaceEnvironment(void* raw, std::uint64_t id, const WorkspaceRoots&) noexcept
    {
        return id != 0 && static_cast<const SHost*>(raw)->Stable;
    }

    bool WorkspaceAuthorize(void*, const SWorkspaceRequest&) noexcept
    {
        return false;
    }

    bool Trust(void* raw, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<const SHost*>(raw)->Trusted;
    }

    bool Environment(void* raw, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<const SHost*>(raw)->Stable;
    }

    bool Authorize(void* raw, const SToolRequest&, EToolAdmissionPhase) noexcept
    {
        return static_cast<const SHost*>(raw)->Permit;
    }

    bool ReadIdentity(const fs::path& path, std::array<std::uint64_t, 3>& result)
    {
        FILE_ID_INFO id{};
        const HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
                                        nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        const BOOL known = GetFileInformationByHandleEx(file, FileIdInfo, &id, sizeof(id));
        const BOOL closed = CloseHandle(file);
        if (!known || !closed)
            return false;
        result[0] = id.VolumeSerialNumber;
        std::memcpy(result.data() + 1, id.FileId.Identifier, 16);
        return true;
    }

    bool Check(bool value, const char* message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }

    fs::path Self()
    {
        std::wstring path(32768, L'\0');
        const auto size =
            ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (size == 0 || size >= path.size())
            throw std::runtime_error("Cannot identify fixture executable");
        path.resize(size);
        return fs::canonical(path);
    }

    std::string Utf8(const fs::path& path)
    {
        const auto bytes = path.u8string();
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    bool WriteNative(HANDLE handle, std::string_view bytes)
    {
        DWORD written = 0;
        return ::WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written,
                           nullptr) &&
               written == bytes.size();
    }

    int Child(int argc, char** argv)
    {
        const std::string_view mode = argv[1];
        const HANDLE out = ::GetStdHandle(STD_OUTPUT_HANDLE);
        const HANDLE err = ::GetStdHandle(STD_ERROR_HANDLE);
        if (mode == "--ue-normal")
        {
            if (argc != 6 || std::string_view(argv[2]) != "" ||
                std::string_view(argv[3]) != "a b" || std::string_view(argv[4]) != "a\"b" ||
                std::string_view(argv[5]) != "ends\\")
                return 91;
            wchar_t value[32]{};
            if (::GetEnvironmentVariableW(L"UE_TOOL_FIXTURE_VALUE", value, 32) != 8 ||
                std::wstring_view(value) != L"explicit")
                return 92;
            ::SetLastError(ERROR_SUCCESS);
            if (::GetEnvironmentVariableW(L"UE_TOOL_FIXTURE_PARENT_ONLY", value, 32) != 0 ||
                ::GetLastError() != ERROR_ENVVAR_NOT_FOUND)
                return 93;
            char byte = 0;
            DWORD read = 0;
            if (::ReadFile(::GetStdHandle(STD_INPUT_HANDLE), &byte, 1, &read, nullptr))
            {
                if (read != 0)
                    return 94;
            }
            else if (::GetLastError() != ERROR_BROKEN_PIPE)
                return 94;
            return WriteNative(out, {"a\0b", 3}) && WriteNative(err, {"x\0y", 3}) ? 17 : 95;
        }
        if (mode == "--ue-overflow")
            return WriteNative(out, std::string(32, 'z')) ? 0 : 96;
        if (mode == "--ue-backpressure")
        {
            const std::string block(1024, 'q');
            for (unsigned index = 0; index < 64; ++index)
                if (!WriteNative(out, block) || !WriteNative(err, block))
                    return 97;
            return 0;
        }
        if (mode == "--ue-hold")
        {
            if (!WriteNative(err, "ready"))
                return 98;
            ::Sleep(INFINITE);
            return 99;
        }
        if (mode == "--ue-descendant" || mode == "--ue-process-limit")
        {
            const auto self = Self();
            std::wstring command = L"\"" + self.native() + L"\" --ue-hold";
            STARTUPINFOW startup{};
            startup.cb = static_cast<DWORD>(sizeof(startup));
            startup.dwFlags = STARTF_USESTDHANDLES;
            startup.hStdInput = ::GetStdHandle(STD_INPUT_HANDLE);
            startup.hStdOutput = out;
            startup.hStdError = err;
            PROCESS_INFORMATION child{};
            if (!::CreateProcessW(self.c_str(), command.data(), nullptr, nullptr, TRUE,
                                  CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child))
                return mode == "--ue-process-limit" ? 23 : 100;
            if (mode == "--ue-process-limit")
            {
                // Unexpected successful creation must fail the fixture.
                (void)::TerminateProcess(child.hProcess, 1);
                (void)::WaitForSingleObject(child.hProcess, 5000);
                (void)::CloseHandle(child.hThread);
                (void)::CloseHandle(child.hProcess);
                return 103;
            }
            const auto pid = std::to_string(child.dwProcessId);
            const BOOL threadClosed = ::CloseHandle(child.hThread);
            const BOOL processClosed = ::CloseHandle(child.hProcess);
            return threadClosed && processClosed && WriteNative(out, pid) ? 17 : 101;
        }
        return 102;
    }

    std::string_view Retained(const SWindowsToolStream& stream)
    {
        const auto bytes = stream.Capture.Retained();
        if (bytes.empty())
            return {};
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    SToolRequest Request(const Workspace& workspace, const fs::path& executable,
                         const fs::path& directory)
    {
        SToolRequest request;
        request.Tool.Id = "tool.fixture";
        request.Tool.Executable = executable;
        request.Tool.Version = "fixture";
        request.Tool.Provenance = "test-host";
        if (!ReadIdentity(executable, request.Tool.Expected.Identity))
            throw std::runtime_error("Cannot read fixture identity");
        request.Tool.Expected.Size = fs::file_size(executable);
        auto hash = ue::product_detail::NativeSha256Hasher::Create();
        if (!hash)
            throw std::runtime_error("Cannot create approved hasher");
        std::ifstream input(executable, std::ios::binary);
        std::array<char, 4096> bytes{};
        std::uint64_t total = 0;
        while (input)
        {
            input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            const auto count = static_cast<std::size_t>(input.gcount());
            if (!hash->Update(std::as_bytes(std::span{bytes}.first(count))))
                throw std::runtime_error("Cannot hash fixture");
            total += count;
        }
        auto digest = hash->Finish();
        if (!digest || input.bad() || total != request.Tool.Expected.Size)
            throw std::runtime_error("Cannot establish fixture digest");
        request.Tool.Expected.Digest = *digest;
        std::wstring windows(32768, L'\0');
        const auto size = ::GetWindowsDirectoryW(windows.data(), static_cast<UINT>(windows.size()));
        if (size == 0 || size >= windows.size())
            throw std::runtime_error("Cannot locate fixture system directory");
        windows.resize(size);
        request.Environment = {{"UE_TOOL_FIXTURE_VALUE", "explicit"},
                               {"SystemRoot", Utf8(fs::path{windows})}};
        request.WorkingDirectory = directory;
        request.WorkspaceIncarnation = workspace.Incarnation();
        request.Effect = "trusted-test-fixture";
        request.Deadline = ue::execution::MonotonicClock::now() + 10s;
        request.CleanupWait = 3s;
        request.ProcessLimit = 2;
        request.Stdout = {32, 65536};
        request.Stderr = {32, 65536};
        return request;
    }

    // Test failure cleanup is bounded; abort the disposable test host if
    // recovery cannot be proved instead of silently abandoning its owner.
    void Settle(WindowsToolRecovery::Lease& lease)
    {
        auto& state = *lease.Get();
        state.RequestStop();
        const auto deadline = ue::execution::MonotonicClock::now() + 5s;
        while (!state.CanRelease())
        {
            state.Poll();
            if (ue::execution::IsExpired(deadline, ue::execution::MonotonicClock::now()))
                std::abort();
            ::Sleep(1);
        }
        if (!lease.ReleaseCollected())
            std::abort();
    }

    bool Finish(WindowsToolRecovery::Lease& lease)
    {
        const auto waited = lease.Get()->WaitUntil(ue::execution::MonotonicClock::now() + 5s);
        return waited && *waited;
    }

    bool SettlePublic(ToolOperation& operation)
    {
        if (!operation.RequestStop())
            return false;
        const auto deadline = ue::execution::MonotonicClock::now() + 5s;
        for (;;)
        {
            const auto observed = operation.Poll();
            if (!observed)
                std::abort();
            if (observed->ReadyToCollect)
                return operation.Collect().has_value();
            if (ue::execution::IsExpired(deadline, ue::execution::MonotonicClock::now()))
                std::abort();
            ::Sleep(1);
        }
    }

    bool PublicCases(Workspace& workspace, SToolRequest request, SToolPolicy policy)
    {
        ToolRecovery recovery;
        bool ok = true;
        request.Arguments = {"--ue-hold"};
        request.ProcessLimit = 1;
        request.Deadline = ue::execution::MonotonicClock::now() + 10s;
        auto prepared = PreparedTool::Prepare(request, workspace, policy);
        if (!prepared)
            return false;
        {
            auto operation = recovery.Start(std::move(*prepared), workspace, policy);
            if (!operation)
                return false;
            auto live = std::move(*operation);
            const auto timeout = live.WaitUntil(ue::execution::MonotonicClock::now());
            ok &= Check(!operation->HasValue() && live.HasValue() && timeout &&
                            *timeout == EToolWaitOutcome::WaitTimeout && !live.Collect() &&
                            recovery.Occupied() && !recovery.Recover(),
                        "public exclusive lease and premature collection refusal");
            const auto second = live.RequestStop();
            ok &= Check(second.has_value() && live.RequestStop().has_value(),
                        "repeated explicit stop request accepted");
            const auto waited = live.WaitUntil(ue::execution::MonotonicClock::now() + 5s);
            if (!waited || *waited != EToolWaitOutcome::Ready)
            {
                (void)SettlePublic(live);
                return false;
            }
            const auto result = live.Collect();
            ok &= Check(result && result->StopCause == EToolStopCause::Requested &&
                            result->MayHaveRun && !live.HasValue() && !recovery.Occupied() &&
                            !live.Collect(),
                        "public requested stop and single collection");
            if (live.HasValue())
                (void)SettlePublic(live);
        }

        // Expire the original execution deadline, not a short wait deadline.
        // Leave time for the approved executable to be hashed twice.
        request.Deadline = ue::execution::MonotonicClock::now() + 3s;
        prepared = PreparedTool::Prepare(request, workspace, policy);
        if (!prepared)
            return false;
        {
            auto operation = recovery.Start(std::move(*prepared), workspace, policy);
            if (!operation)
                return false;
            const auto waited = operation->WaitUntil(ue::execution::MonotonicClock::now() + 8s);
            if (!waited || *waited != EToolWaitOutcome::Ready)
            {
                (void)SettlePublic(*operation);
                return false;
            }
            const auto result = operation->Collect();
            ok &= Check(result && result->StopCause == EToolStopCause::Deadline &&
                            result->MayHaveRun && !result->LaunchError && !recovery.Occupied(),
                        "execution deadline stops live tool");
            if (operation->HasValue())
                (void)SettlePublic(*operation);
        }

        request.Arguments = {"--ue-process-limit"};
        request.Deadline = ue::execution::MonotonicClock::now() + 10s;
        prepared = PreparedTool::Prepare(request, workspace, policy);
        if (!prepared)
            return false;
        {
            auto operation = recovery.Start(std::move(*prepared), workspace, policy);
            if (!operation)
                return false;
            const auto waited = operation->WaitUntil(ue::execution::MonotonicClock::now() + 5s);
            if (!waited || *waited != EToolWaitOutcome::Ready)
            {
                (void)SettlePublic(*operation);
                return false;
            }
            const auto result = operation->Collect();
            ok &= Check(result && result->ExitCode == 23U &&
                            result->StopCause == EToolStopCause::None && !recovery.Occupied(),
                        "native one-process limit refuses child creation");
            if (operation->HasValue())
                (void)SettlePublic(*operation);
        }

        request.Arguments = {"--ue-hold"};
        request.Deadline = ue::execution::MonotonicClock::now() + 10s;
        prepared = PreparedTool::Prepare(request, workspace, policy);
        if (!prepared)
            return false;
        {
            auto operation = recovery.Start(std::move(*prepared), workspace, policy);
            if (!operation)
                return false;
            // Deliberately abandon a live operation without collecting.
        }
        ok &= Check(recovery.HasPendingRecovery(), "public unfinished recovery available");
        auto recovered = recovery.Recover();
        if (!recovered)
            return false;
        const auto waited = recovered->WaitUntil(ue::execution::MonotonicClock::now() + 5s);
        if (!waited || *waited != EToolWaitOutcome::Ready)
        {
            (void)SettlePublic(*recovered);
            return false;
        }
        const auto result = recovered->Collect();
        ok &=
            Check(result && result->StopCause == EToolStopCause::Abandoned && !recovery.Occupied(),
                  "public recovered operation collected");
        if (recovered->HasValue())
            (void)SettlePublic(*recovered);
        return ok;
    }

    // Same native fixture, request, retention and verification in separately
    // compiled timing and allocation binaries. No raw child output is logged.
    bool MeasurePublic(Workspace& workspace, SToolRequest request, SToolPolicy policy)
    {
        request.Arguments = {"--ue-normal", "", "a b", "a\"b", "ends\\"};
        request.ProcessLimit = 1;
        request.Stdout = {32, 65536};
        request.Stderr = {32, 65536};
        const auto run = [&]()
        {
            ToolRecovery recovery;
            request.Deadline = ue::execution::MonotonicClock::now() + 10s;
            auto prepared = PreparedTool::Prepare(request, workspace, policy);
            if (!prepared)
                return false;
            auto operation = recovery.Start(std::move(*prepared), workspace, policy);
            if (!operation)
                return false;
            const auto waited = operation->WaitUntil(ue::execution::MonotonicClock::now() + 5s);
            if (!waited || *waited != EToolWaitOutcome::Ready)
            {
                (void)SettlePublic(*operation);
                return false;
            }
            const auto result = operation->Collect();
            if (!result)
            {
                (void)SettlePublic(*operation);
                return false;
            }
            const std::array out{std::byte{'a'}, std::byte{0}, std::byte{'b'}};
            const std::array err{std::byte{'x'}, std::byte{0}, std::byte{'y'}};
            return result->ExitCode == 17U && result->StopCause == EToolStopCause::None &&
                   !result->LaunchError && !result->StopError && !result->ObservationError &&
                   !result->Stdout.Truncated && !result->Stderr.Truncated &&
                   !result->Stdout.Incomplete && !result->Stderr.Incomplete &&
                   std::ranges::equal(result->Stdout.Retained, out) &&
                   std::ranges::equal(result->Stderr.Retained, err) && !recovery.Occupied();
        };
        if (!run())
            return false;
        DWORD before = 0;
        DWORD after = 0;
        if (!::GetProcessHandleCount(::GetCurrentProcess(), &before))
            return false;
        constexpr unsigned iterations = 8;
#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        {
            const ue::benchmarks::AllocationScope scope{stats};
            for (unsigned index = 0; index < iterations; ++index)
                if (!run())
                    return false;
        }
        std::cout << "Windows supervised fixture operations=" << iterations
                  << " cpp_allocations=" << stats.Allocations
                  << " cpp_requested_bytes=" << stats.RequestedBytes
                  << " cpp_deallocations=" << stats.Deallocations << '\n';
        if (stats.Allocations == 0 || stats.Allocations != stats.Deallocations)
            return false;
#else
        using Clock = ue::execution::MonotonicClock;
        std::array<double, iterations> samples{};
        for (auto& sample : samples)
        {
            const auto start = Clock::now();
            if (!run())
                return false;
            sample = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        }
        std::sort(samples.begin(), samples.end());
        std::cout << "Windows supervised fixture operations=" << iterations
                  << " min/median/max_us=" << samples.front() << '/'
                  << (samples[3] + samples[4]) / 2.0 << '/' << samples.back() << '\n';
#endif
        if (!::GetProcessHandleCount(::GetCurrentProcess(), &after))
            return false;
        std::cout << "Windows host handle count before=" << before << " after=" << after << '\n';
        return before == after;
    }
} // namespace

int main(int argc, char** argv)
{
    const bool measure = argc == 2 && std::string_view(argv[1]) == "--ue-measure";
    if (argc > 1 && !measure)
        return Child(argc, argv);
    try
    {
        SFixture fixture;
        SHost host;
        auto project = ParseProject(
            R"({"schema":1,"id":"fixture.operation","version":"1.0.0","inputs":[],"outputs":[]})");
        if (!project)
            return EXIT_FAILURE;
        auto workspace = Workspace::Open(std::move(*project), fixture.Roots,
                                         {&host, WorkspaceEnvironment, WorkspaceAuthorize});
        if (!workspace)
            return EXIT_FAILURE;
        const auto self = Self();
        // Both measurement parents launch the exact same uninstrumented child,
        // including identical executable bytes, size and digest.
        const auto executable =
            measure ? fs::canonical(self.parent_path() / "ue_windows_tool_operation_tests.exe")
                    : self;
        const SNativeToolPolicy policy{&host, Trust, Environment, Authorize};
        auto request = Request(*workspace, executable, fixture.Roots[1]);
        if (!::SetEnvironmentVariableW(L"UE_TOOL_FIXTURE_PARENT_ONLY", L"not inherited"))
            return EXIT_FAILURE;
        struct SEnvironmentReset
        {
            ~SEnvironmentReset()
            {
                (void)::SetEnvironmentVariableW(L"UE_TOOL_FIXTURE_PARENT_ONLY", nullptr);
            }
        } reset;
        if (measure)
            return MeasurePublic(*workspace, request, policy) ? EXIT_SUCCESS : EXIT_FAILURE;
        WindowsToolRecovery recovery;
        const auto prepare = [&](SToolRequest input)
        {
            input.Deadline = ue::execution::MonotonicClock::now() + 10s;
            return PrepareNativeTool(std::move(input), *workspace, policy);
        };
        request.Arguments = {"--ue-normal", "", "a b", "a\"b", "ends\\"};
        auto prepared = prepare(request);
        if (!prepared)
            return EXIT_FAILURE;
        host.Permit = false;
        bool ok = Check(!StartWindowsTool(std::move(*prepared), *workspace, policy, recovery) &&
                            !recovery.Occupied(),
                        "live denial leaves no native owner");
        host.Permit = true;
        prepared = prepare(request);
        if (!prepared)
            return EXIT_FAILURE;
        {
            auto lease = StartWindowsTool(std::move(*prepared), *workspace, policy, recovery);
            if (!lease)
                return EXIT_FAILURE;
            auto& state = *lease->Get();
            const bool finished = Finish(*lease);
            ok &= Check(finished && state.Created() && state.MayHaveRun() && !state.LaunchError() &&
                            !state.ObservationError() && state.ExitCode() == 17U &&
                            state.RootExited() && state.TreeEmpty() && state.Stdout().Eof &&
                            state.Stderr().Eof &&
                            Retained(state.Stdout()) == std::string_view("a\0b", 3) &&
                            Retained(state.Stderr()) == std::string_view("x\0y", 3),
                        "exact argument/environment delivery, EOF stdin and binary output");
            Settle(*lease);
        }
        request.Arguments = {"--ue-backpressure"};
        prepared = prepare(request);
        if (!prepared)
            return EXIT_FAILURE;
        {
            auto lease = StartWindowsTool(std::move(*prepared), *workspace, policy, recovery);
            if (!lease)
                return EXIT_FAILURE;
            auto& state = *lease->Get();
            const bool finished = Finish(*lease);
            ok &= Check(
                finished && state.ExitCode() == 0U && state.StopCause() == EWindowsToolStop::None &&
                    state.Stdout().Capture.Observed() == 65536 &&
                    state.Stderr().Capture.Observed() == 65536 &&
                    state.Stdout().Capture.Truncated() && state.Stderr().Capture.Truncated() &&
                    state.Stdout().Eof && state.Stderr().Eof,
                "both streams drained beyond retention");
            Settle(*lease);
        }
        request.Arguments = {"--ue-overflow"};
        request.Stdout = {4, 8};
        prepared = prepare(request);
        if (!prepared)
            return EXIT_FAILURE;
        {
            auto lease = StartWindowsTool(std::move(*prepared), *workspace, policy, recovery);
            if (!lease)
                return EXIT_FAILURE;
            auto& state = *lease->Get();
            const bool finished = Finish(*lease);
            ok &= Check(finished && state.StopCause() == EWindowsToolStop::OutputLimit &&
                            state.Stdout().Capture.Observed() > 8 &&
                            Retained(state.Stdout()) == "zzzz",
                        "output limit stops owned tree");
            Settle(*lease);
        }
        request.Arguments = {"--ue-descendant"};
        request.Stdout = {32, 65536};
        prepared = prepare(request);
        if (!prepared)
            return EXIT_FAILURE;
        WindowsToolHandle descendant;
        {
            auto lease = StartWindowsTool(std::move(*prepared), *workspace, policy, recovery);
            if (!lease)
                return EXIT_FAILURE;
            auto& state = *lease->Get();
            const auto deadline = ue::execution::MonotonicClock::now() + 5s;
            while (!(state.RootExited() && Retained(state.Stderr()) == "ready"))
            {
                state.Poll();
                if (ue::execution::IsExpired(deadline, ue::execution::MonotonicClock::now()))
                    break;
                ::Sleep(1);
            }
            const auto pidText = Retained(state.Stdout());
            DWORD pid = 0;
            bool parsed = false;
            if (!pidText.empty())
            {
                const auto result =
                    std::from_chars(pidText.data(), pidText.data() + pidText.size(), pid);
                parsed = result.ec == std::errc{} && result.ptr == pidText.data() + pidText.size();
            }
            if (parsed && pid != 0)
                descendant.Adopt(::OpenProcess(SYNCHRONIZE, FALSE, pid));
            ok &= Check(state.RootExited() && state.ExitCode() == 17U && !state.TreeEmpty() &&
                            !state.CanRelease() && descendant.Valid() &&
                            ::WaitForSingleObject(descendant.Get(), 0) == WAIT_TIMEOUT,
                        "root exit does not collect living descendant");
            const auto waited = state.WaitUntil(ue::execution::MonotonicClock::now());
            ok &= Check(waited && !*waited && state.StopCause() == EWindowsToolStop::None,
                        "wait timeout does not cancel running tree");
            // Abandon the live lease. The host retains the job and streams.
        }
        ok &= Check(recovery.HasPendingRecovery(), "abandoned live tree retained by host");
        if (recovery.HasPendingRecovery())
        {
            auto lease = recovery.Recover();
            if (!lease)
                std::abort();
            auto& state = *lease->Get();
            const bool finished = Finish(*lease);
            // Job accounting and the independent process object's signaled
            // state need not become observable in the same scheduler turn.
            // Require both within finite waits; neither substitutes for the other.
            const auto descendantWait = finished && descendant.Valid()
                                            ? ::WaitForSingleObject(descendant.Get(), 5000)
                                            : WAIT_FAILED;
            ok &= Check(finished && state.TreeEmpty() &&
                            state.StopCause() == EWindowsToolStop::Abandoned &&
                            descendantWait == WAIT_OBJECT_0,
                        "recovery observes independent descendant exit");
            if (!finished || descendantWait != WAIT_OBJECT_0)
                std::cerr << "Recovery readiness=" << finished
                          << " tree_empty=" << state.TreeEmpty()
                          << " stop_cause=" << static_cast<int>(state.StopCause())
                          << " independent_wait=" << descendantWait << '\n';
            Settle(*lease);
        }
        ok &= PublicCases(*workspace, request, policy);
        return ok && !recovery.Occupied() ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Windows operation fixture error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
#endif
