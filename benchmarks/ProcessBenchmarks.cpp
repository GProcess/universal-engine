#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <Windows.h>
#include <psapi.h>
#else
#include <array>
#include <cerrno>
#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t SampleCount = 15;
    constexpr std::uint64_t FixtureSize = 64ULL * 1024 * 1024;

    struct SProcessSample
    {
        double WallMilliseconds = 0;
        double CpuMilliseconds = 0;

        std::optional<std::uint64_t> PeakResidentBytes;
        std::optional<std::uint64_t> PeakCommitBytes;
    };

    void Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    [[nodiscard]] double ElapsedMilliseconds(Clock::time_point start, Clock::time_point end)
    {
        return std::chrono::duration<double, std::milli>{end - start}.count();
    }

#ifdef _WIN32

    class HandleCloser
    {
    public:
        void operator()(HANDLE handle) const noexcept
        {
            CloseHandle(handle);
        }
    };

    using Handle = std::unique_ptr<void, HandleCloser>;

    void CheckWindows(BOOL success, const char* message)
    {
        if (!success)
        {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                    message);
        }
    }

    [[nodiscard]] double CpuMilliseconds(const FILETIME& time)
    {
        const auto ticks = (static_cast<std::uint64_t>(time.dwHighDateTime) << 32) |
                           static_cast<std::uint64_t>(time.dwLowDateTime);

        return static_cast<double>(ticks) / 10000.0;
    }

    [[nodiscard]] SProcessSample RunProcess(const std::filesystem::path& app,
                                            const std::filesystem::path& fixture, bool readAll)
    {
        Handle job{CreateJobObjectW(nullptr, nullptr)};

        CheckWindows(job != nullptr, "Job creation failed");

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};

        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

        CheckWindows(SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits,
                                             static_cast<DWORD>(sizeof(limits))),
                     "Job configuration failed");

        SECURITY_ATTRIBUTES attributes{};
        attributes.nLength = static_cast<DWORD>(sizeof(attributes));
        attributes.bInheritHandle = TRUE;

        const HANDLE nullHandle =
            CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        &attributes, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

        CheckWindows(nullHandle != INVALID_HANDLE_VALUE, "Null device acquisition failed");

        Handle nullDevice{nullHandle};

        STARTUPINFOW startup{};
        startup.cb = static_cast<DWORD>(sizeof(startup));
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = nullDevice.get();
        startup.hStdOutput = nullDevice.get();
        startup.hStdError = nullDevice.get();

        PROCESS_INFORMATION information{};

        std::wstring command = L"\"" + app.native() + L"\"";

        if (readAll)
        {
            command += L" read \"" + fixture.native() + L"\"";
        }
        else
        {
            command += L" --version";
        }

        const auto start = Clock::now();

        CheckWindows(CreateProcessW(app.c_str(), command.data(), nullptr, nullptr, TRUE,
                                    CREATE_SUSPENDED, nullptr, nullptr, &startup, &information),
                     "Process creation failed");

        Handle process{information.hProcess};
        Handle thread{information.hThread};

        if (!AssignProcessToJobObject(job.get(), process.get()))
        {
            const auto error = GetLastError();

            TerminateProcess(process.get(), 1);
            WaitForSingleObject(process.get(), 30000);

            throw std::system_error(static_cast<int>(error), std::system_category(),
                                    "Process assignment failed");
        }

        CheckWindows(ResumeThread(thread.get()) != static_cast<DWORD>(-1), "Process resume failed");

        Require(WaitForSingleObject(process.get(), 30000) == WAIT_OBJECT_0,
                "Process wait failed or timed out");

        const auto end = Clock::now();

        DWORD exitCode = 0;

        CheckWindows(GetExitCodeProcess(process.get(), &exitCode), "Exit code query failed");

        Require(exitCode == 0, "Child process failed");

        FILETIME creation{};
        FILETIME exit{};
        FILETIME kernel{};
        FILETIME user{};

        CheckWindows(GetProcessTimes(process.get(), &creation, &exit, &kernel, &user),
                     "Process time query failed");

        SProcessSample sample{};

        sample.WallMilliseconds = ElapsedMilliseconds(start, end);
        sample.CpuMilliseconds = CpuMilliseconds(kernel) + CpuMilliseconds(user);

        PROCESS_MEMORY_COUNTERS memory{};
        memory.cb = static_cast<DWORD>(sizeof(memory));

        if (GetProcessMemoryInfo(process.get(), &memory, memory.cb) &&
            memory.PeakWorkingSetSize != 0)
        {
            sample.PeakResidentBytes = static_cast<std::uint64_t>(memory.PeakWorkingSetSize);
        }

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION usage{};

        CheckWindows(QueryInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &usage,
                                               static_cast<DWORD>(sizeof(usage)), nullptr),
                     "Job accounting query failed");

        if (usage.PeakProcessMemoryUsed != 0)
        {
            sample.PeakCommitBytes = static_cast<std::uint64_t>(usage.PeakProcessMemoryUsed);
        }

        return sample;
    }

#else

    void CheckPosix(int result, const char* message)
    {
        if (result != 0)
        {
            throw std::system_error(result, std::generic_category(), message);
        }
    }

    class SpawnActions final
    {
    public:
        SpawnActions()
        {
            CheckPosix(posix_spawn_file_actions_init(&Actions_),
                       "Spawn action initialization failed");
        }

        SpawnActions(const SpawnActions&) = delete;
        SpawnActions& operator=(const SpawnActions&) = delete;

        ~SpawnActions()
        {
            posix_spawn_file_actions_destroy(&Actions_);
        }

        void Redirect(int descriptor, int flags)
        {
            CheckPosix(
                posix_spawn_file_actions_addopen(&Actions_, descriptor, "/dev/null", flags, 0),
                "Spawn redirection failed");
        }

        [[nodiscard]] const posix_spawn_file_actions_t* Get() const
        {
            return &Actions_;
        }

    private:
        posix_spawn_file_actions_t Actions_{};
    };

    [[nodiscard]] double CpuMilliseconds(const timeval& time)
    {
        return static_cast<double>(time.tv_sec) * 1000.0 +
               static_cast<double>(time.tv_usec) / 1000.0;
    }

    [[nodiscard]] SProcessSample RunProcess(const std::filesystem::path& app,
                                            const std::filesystem::path& fixture, bool readAll)
    {
        SpawnActions actions;

        actions.Redirect(STDIN_FILENO, O_RDONLY);
        actions.Redirect(STDOUT_FILENO, O_WRONLY);
        actions.Redirect(STDERR_FILENO, O_WRONLY);

        std::string program = app.native();
        std::string input = fixture.native();

        char versionArgument[] = "--version";
        char readArgument[] = "read";

        std::array<char*, 4> arguments{program.data(), readAll ? readArgument : versionArgument,
                                       readAll ? input.data() : nullptr, nullptr};

        pid_t process = 0;

        const auto start = Clock::now();

        CheckPosix(posix_spawn(&process, program.c_str(), actions.Get(), nullptr, arguments.data(),
                               environ),
                   "Process creation failed");

        int status = 0;
        rusage usage{};
        pid_t waited = 0;

        do
        {
            waited = wait4(process, &status, 0, &usage);
        } while (waited == -1 && errno == EINTR);

        const auto end = Clock::now();

        if (waited == -1)
        {
            CheckPosix(errno, "Process wait failed");
        }

        Require(WIFEXITED(status) && WEXITSTATUS(status) == 0, "Child process failed");

        SProcessSample sample{};

        sample.WallMilliseconds = ElapsedMilliseconds(start, end);
        sample.CpuMilliseconds = CpuMilliseconds(usage.ru_utime) + CpuMilliseconds(usage.ru_stime);

        if (usage.ru_maxrss > 0)
        {
            sample.PeakResidentBytes = static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;
        }

        return sample;
    }

#endif

    void PrintMemory(const std::optional<std::uint64_t>& value)
    {
        if (value)
        {
            std::cout << *value;
        }
        else
        {
            std::cout << "NA";
        }
    }

    void Measure(const std::filesystem::path& app, const std::filesystem::path& fixture,
                 std::string_view scenario, bool readAll)
    {
        // Warm-up.
        static_cast<void>(RunProcess(app, fixture, readAll));

        for (std::size_t i = 0; i < SampleCount; ++i)
        {
            const auto sample = RunProcess(app, fixture, readAll);

            std::cout << scenario << ',' << i + 1 << ',' << sample.WallMilliseconds << ','
                      << sample.CpuMilliseconds << ',';

            PrintMemory(sample.PeakResidentBytes);

            std::cout << ',';

            PrintMemory(sample.PeakCommitBytes);

            std::cout << '\n';
        }
    }

    int Run(const std::filesystem::path& appPath, const std::filesystem::path& fixturePath)
    {
        const auto app = std::filesystem::absolute(appPath);
        const auto fixture = std::filesystem::absolute(fixturePath);

        Require(std::filesystem::is_regular_file(app), "Invalid application path");

        Require(std::filesystem::is_regular_file(fixture) &&
                    std::filesystem::file_size(fixture) == FixtureSize,
                "Invalid benchmark fixture");

        std::cout << std::fixed << std::setprecision(6) << "scenario,sample,wall_ms,cpu_ms,"
                  << "peak_resident_bytes,peak_commit_bytes\n";

        Measure(app, fixture, "startup", false);
        Measure(app, fixture, "read_64_mib", true);

        std::cout << "Process benchmarks: OK\n";

        return EXIT_SUCCESS;
    }
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[])
#else
int main(int argc, char* argv[])
#endif
{
    try
    {
        Require(argc == 3, "Expected application and fixture paths");

        return Run(argv[1], argv[2]);
    }
    catch (const std::exception& error)
    {
        std::cerr << "Process benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
