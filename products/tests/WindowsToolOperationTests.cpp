#include "../development/src/WindowsToolOperation.hpp"

#if defined(_WIN32)
#include "NativeSha256.hpp"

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
        const auto size = ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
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
                           nullptr) && written == bytes.size();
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
        if (mode == "--ue-descendant")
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
                return 100;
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
} // namespace

int main(int argc, char** argv)
{
    if (argc > 1)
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
        const auto executable = Self();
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
                            !recovery.Occupied(), "live denial leaves no native owner");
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
            ok &= Check(finished && state.Created() && state.MayHaveRun() &&
                            !state.LaunchError() && !state.ObservationError() &&
                            state.ExitCode() == 17 && state.RootExited() && state.TreeEmpty() &&
                            state.Stdout().Eof && state.Stderr().Eof &&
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
            ok &= Check(finished && state.ExitCode() == 0 &&
                            state.StopCause() == EWindowsToolStop::None &&
                            state.Stdout().Capture.Observed() == 65536 &&
                            state.Stderr().Capture.Observed() == 65536 &&
                            state.Stdout().Capture.Truncated() &&
                            state.Stderr().Capture.Truncated() && state.Stdout().Eof &&
                            state.Stderr().Eof, "both streams drained beyond retention");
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
                            Retained(state.Stdout()) == "zzzz", "output limit stops owned tree");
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
                const auto result = std::from_chars(pidText.data(), pidText.data() + pidText.size(), pid);
                parsed = result.ec == std::errc{} && result.ptr == pidText.data() + pidText.size();
            }
            if (parsed && pid != 0)
                descendant.Adopt(::OpenProcess(SYNCHRONIZE, FALSE, pid));
            ok &= Check(state.RootExited() && state.ExitCode() == 17 && !state.TreeEmpty() &&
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
            ok &= Check(finished && state.TreeEmpty() &&
                            state.StopCause() == EWindowsToolStop::Abandoned &&
                            descendant.Valid() &&
                            ::WaitForSingleObject(descendant.Get(), 0) == WAIT_OBJECT_0,
                        "recovery observes independent descendant exit");
            Settle(*lease);
        }
        return ok && !recovery.Occupied() ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Windows operation fixture error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
#endif
