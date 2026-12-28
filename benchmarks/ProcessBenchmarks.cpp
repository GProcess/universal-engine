#include <array>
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
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#include <psapi.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
    using Arguments = std::vector<std::filesystem::path>;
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

    [[nodiscard]] SProcessSample RunProcess(const std::filesystem::path& app, const Arguments& args)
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

        // Only fixed switches and filenames or the existing read fixture.
        for (const auto& argument : args)
            command += L" \"" + argument.native() + L"\"";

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

    [[nodiscard]] SProcessSample RunProcess(const std::filesystem::path& app, const Arguments& args)
    {
        SpawnActions actions;

        actions.Redirect(STDIN_FILENO, O_RDONLY);
        actions.Redirect(STDOUT_FILENO, O_WRONLY);
        actions.Redirect(STDERR_FILENO, O_WRONLY);

        std::string program = app.native();
        std::vector<std::string> storage;
        for (const auto& argument : args)
            storage.push_back(argument.native());
        std::vector<char*> arguments{program.data()};
        for (auto& argument : storage)
            arguments.push_back(argument.data());
        arguments.push_back(nullptr);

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
        const Arguments args = readAll ? Arguments{"read", fixture} : Arguments{"--version"};
        // Warm-up.
        static_cast<void>(RunProcess(app, args));

        for (std::size_t i = 0; i < SampleCount; ++i)
        {
            const auto sample = RunProcess(app, args);

            std::cout << scenario << ',' << i + 1 << ',' << sample.WallMilliseconds << ','
                      << sample.CpuMilliseconds << ',';

            PrintMemory(sample.PeakResidentBytes);

            std::cout << ',';

            PrintMemory(sample.PeakCommitBytes);

            std::cout << '\n';
        }
    }

    int RunInstalled(const std::filesystem::path& legacy, const std::filesystem::path& passive,
                     const std::filesystem::path& capacity)
    {
        // The driver verifies live outputs separately. Sample zero is the first
        // launch in this series, without an assumption about the OS page cache.
        struct Scenario
        {
            std::string_view Name;
            std::filesystem::path Image;
            Arguments Args;
        };
        Arguments invoke{"invoke", "--profile", "ue.capacity"};
        invoke.insert(invoke.end(), {"--request", "block-count.json", "--outcome-schema", "2"});
        Arguments compose{"compose", "--profile", "ue.capacity", "--plan", "capacity-plan.json"};
        compose.insert(compose.end(), {"--request", "capacity-request.json"});
        compose.insert(compose.end(), {"--outcome-schema", "2"});
        const std::array cases{Scenario{"legacy", legacy, {"--version"}},
                               Scenario{"passive", passive, {"--version"}},
                               Scenario{"list", capacity, {"list"}},
                               Scenario{"invoke", capacity, invoke},
                               Scenario{"compose", capacity, compose}};
        std::cout << std::fixed << std::setprecision(6);
        for (std::size_t i = 0; i <= SampleCount; ++i)
        {
            for (std::size_t j = 0; j < cases.size(); ++j)
            {
                const auto& item = cases[i % 2 == 0 ? j : cases.size() - 1 - j];
                const auto sample = RunProcess(item.Image, item.Args);
                std::cout << "installed," << item.Name << ',' << i << ',';
                std::cout << sample.WallMilliseconds << ',' << sample.CpuMilliseconds << ',';
                PrintMemory(sample.PeakResidentBytes);
                std::cout << ',';
                PrintMemory(sample.PeakCommitBytes);
                std::cout << '\n';
            }
        }
        return EXIT_SUCCESS;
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
        if (argc == 4)
            return RunInstalled(argv[1], argv[2], argv[3]);
        Require(argc == 3, "Expected application and fixture paths");

        return Run(argv[1], argv[2]);
    }
    catch (const std::exception& error)
    {
        std::cerr << "Process benchmark failed: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
