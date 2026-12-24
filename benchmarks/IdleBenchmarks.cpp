#include <ue/Version.hpp>
#include <ue/execution/ExecutionWorker.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <optional>
#include <semaphore>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

#ifdef _WIN32
#include <Windows.h>

#include <TlHelp32.h>
#include <psapi.h>
#else
#include <filesystem>
#include <fstream>
#include <time.h>
#include <unistd.h>
#endif

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    void Require(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    double CpuMilliseconds()
    {
#ifdef _WIN32
        FILETIME creation{}, exit{}, kernel{}, user{};
        Require(::GetProcessTimes(::GetCurrentProcess(), &creation, &exit, &kernel, &user) != 0,
                "Process CPU accounting failed");
        const auto ticks = [](FILETIME time)
        {
            return (static_cast<std::uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
        };
        return static_cast<double>(ticks(kernel) + ticks(user)) / 10000.0;
#else
        timespec time{};
        Require(::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &time) == 0,
                "Process CPU accounting failed");
        return static_cast<double>(time.tv_sec) * 1000.0 +
               static_cast<double>(time.tv_nsec) / 1000000.0;
#endif
    }

    std::uint64_t ResidentBytes()
    {
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS counters{};
        counters.cb = static_cast<DWORD>(sizeof(counters));
        Require(::GetProcessMemoryInfo(::GetCurrentProcess(), &counters, counters.cb) != 0,
                "Process memory accounting failed");
        return counters.WorkingSetSize;
#else
        std::ifstream input{"/proc/self/statm"};
        std::uint64_t total = 0, resident = 0;
        const long pageSize = ::sysconf(_SC_PAGESIZE);
        Require(pageSize > 0 && static_cast<bool>(input >> total >> resident),
                "Process memory accounting failed");
        return resident * static_cast<std::uint64_t>(pageSize);
#endif
    }

    unsigned int Threads()
    {
        unsigned int count = 0;
#ifdef _WIN32
        const auto snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        Require(snapshot != INVALID_HANDLE_VALUE, "Thread snapshot failed");
        THREADENTRY32 entry{};
        entry.dwSize = static_cast<DWORD>(sizeof(entry));
        const auto first = ::Thread32First(snapshot, &entry);
        if (first)
        {
            do
            {
                if (entry.th32OwnerProcessID == ::GetCurrentProcessId())
                    ++count;
                entry.dwSize = static_cast<DWORD>(sizeof(entry));
            } while (::Thread32Next(snapshot, &entry));
        }
        const auto last = ::GetLastError();
        ::CloseHandle(snapshot);
        Require(first && last == ERROR_NO_MORE_FILES, "Thread enumeration failed");
#else
        for (const auto& entry : std::filesystem::directory_iterator{"/proc/self/task"})
        {
            (void)entry;
            ++count;
        }
#endif
        Require(count > 0, "Empty process thread snapshot");
        return count;
    }

    int Run(std::string_view scenario)
    {
        const bool standard = scenario == "standard_worker";
        const bool native = scenario == "engine_worker";
        const bool inactive = scenario == "engine_inactive";
        Require(standard || native || inactive || scenario == "reference_idle", "Unknown scenario");
        const auto before = Threads();
        std::mutex mutex;
        std::condition_variable_any condition;
        std::binary_semaphore ready{0};
        const auto work = [&](std::stop_token token) noexcept
        {
            std::unique_lock lock{mutex};
            ready.release();
            (void)condition.wait(lock, token, [] { return false; });
        };
        std::optional<std::jthread> standardOwner;
        std::optional<ue::execution::ExecutionWorker> emptyOwner;
        std::optional<ue::execution::ExecutionWorker> nativeOwner;
        ue::SVersion version{};
        if (native)
            version = ue::GetVersion();
        const auto start = Clock::now();
        if (inactive)
        {
            version = ue::GetVersion();
            emptyOwner.emplace();
        }
        if (standard)
            standardOwner.emplace(work);
        if (native)
        {
            auto worker = ue::execution::ExecutionWorker::Start(work);
            Require(worker.has_value(), "Native worker failed to start");
            nativeOwner.emplace(std::move(*worker));
        }
        if (standard || native)
            Require(ready.try_acquire_for(10s), "Worker readiness timed out");
        const auto setup = std::chrono::duration<double, std::micro>{Clock::now() - start}.count();
        Require(!emptyOwner || !emptyOwner->IsJoinable(), "Inactive owner started a worker");
        std::this_thread::sleep_for(50ms);
        const auto expected = before + static_cast<unsigned int>(standard || native);
        std::cout << std::fixed << std::setprecision(6) << "Idle setup: " << scenario
                  << ", setup_us=" << setup << ", baseline_threads=" << before
                  << ", version=" << version.Major << '.' << version.Minor << '.' << version.Patch
                  << '\n';
        for (int sample = 1; sample <= 5; ++sample)
        {
            const auto threads = Threads();
            Require(threads == expected, "Unexpected idle thread count");
            const auto resident = ResidentBytes();
            Require(resident > 0, "Empty resident measurement");
            const auto cpu = CpuMilliseconds();
            const auto begin = Clock::now();
            std::this_thread::sleep_for(250ms);
            const auto end = Clock::now();
            const auto used = CpuMilliseconds() - cpu;
            Require(used >= 0, "Nonmonotonic CPU accounting");
            std::cout << "Idle sample: " << scenario << ',' << sample << ','
                      << std::chrono::duration<double, std::milli>{end - begin}.count() << ','
                      << used << ',' << resident << ',' << threads << '\n';
        }
        if (standard)
        {
            Require(standardOwner->request_stop(), "Standard stop failed");
            standardOwner->join();
            Require(!standardOwner->joinable(), "Standard join failed");
        }
        if (native)
        {
            const auto stopped = nativeOwner->RequestStop();
            Require(stopped && *stopped && nativeOwner->Join() && !nativeOwner->IsJoinable(),
                    "Native stop or join failed");
        }
        const auto cpu = CpuMilliseconds();
        const auto until = Clock::now() + 100ms;
        std::uint64_t iterations = 0;
        while (Clock::now() < until)
            ++iterations;
        const auto busy = CpuMilliseconds() - cpu;
        Require(iterations > 0 && busy > 0, "CPU observer positive control failed");
        std::cout << "Idle CPU positive control: " << scenario << ',' << busy << ',' << iterations
                  << '\n';
        std::cout << "Idle benchmarks: OK\n";
        return EXIT_SUCCESS;
    }
} // namespace

int main(int argc, char** argv)
{
    try
    {
        Require(argc == 2, "Expected one scenario");
        return Run(argv[1]);
    }
    catch (const std::exception& error)
    {
        std::cerr << "Idle benchmark failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
