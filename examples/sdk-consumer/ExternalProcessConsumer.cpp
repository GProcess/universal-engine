#include <ue/process/ExternalProcess.hpp>

#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <source_location>
#include <type_traits>

#if defined(UE_PROCESS_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

namespace
{
    using namespace ue::process;
    using ue::execution::MonotonicClock;

    static_assert(!std::is_copy_constructible_v<PreparedProcess>);
    static_assert(std::is_nothrow_move_constructible_v<PreparedProcess>);
    static_assert(!std::is_copy_constructible_v<ExternalProcess>);
    static_assert(std::is_nothrow_move_constructible_v<ExternalProcess>);
    static_assert(!std::is_move_assignable_v<ExternalProcess>);

    template <typename T>
    void Check(const T& result, std::source_location where = std::source_location::current())
    {
        if (!result)
        {
            std::cerr << "External process assertion failed at line " << where.line() << '\n';
            if constexpr (requires { result.error().message(); })
                std::cerr << result.error().message() << '\n';
            else if constexpr (requires { result.error().Error.message(); })
                std::cerr << result.error().Error.message() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> result)
    {
        Check(result);
        return std::move(*result);
    }

    std::string Text(const std::filesystem::path& path)
    {
        const auto bytes = path.u8string();
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    bool Allow(const SProcessSpecification&, EProcessAdmissionPhase, void*) noexcept
    {
        return true;
    }

    bool Deny(const SProcessSpecification&, EProcessAdmissionPhase, void*) noexcept
    {
        return false;
    }

    bool NoAbandonment(const SProcessSpecification&, EProcessAdmissionPhase phase, void*) noexcept
    {
        return phase != EProcessAdmissionPhase::Abandonment;
    }

    constexpr SProcessPolicy Policy{&Allow, &Allow, &Allow, nullptr};

    SProcessSpecification Spec(const std::filesystem::path& executable,
                               std::vector<std::string> args)
    {
        SProcessSpecification spec{executable,
                                   std::filesystem::current_path(),
                                   std::move(args),
                                   {{"UE_PROC_VALUE", "explicit \xc3\xa9"}}};
        // Explicit test-only environment allowlist. In particular the Windows
        // ASan runtime may require the toolchain directory on PATH.
#if defined(_WIN32)
        for (const auto* name : {L"SystemRoot", L"PATH", L"ASAN_OPTIONS"})
        {
            const DWORD size = ::GetEnvironmentVariableW(name, nullptr, 0);
            if (!size)
                continue;
            std::wstring value(size, L'\0');
            const DWORD length = ::GetEnvironmentVariableW(name, value.data(), size);
            Check(length > 0 && length < size);
            value.resize(length);
            // Convert an arbitrary native Unicode environment string, not a path.
            const int count =
                ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                      static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
            Check(count > 0);
            std::string utf8(static_cast<std::size_t>(count), '\0');
            Check(::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), utf8.data(), count, nullptr,
                                        nullptr) == count);
            std::string asciiName;
            for (const wchar_t c : std::wstring_view{name})
                asciiName += static_cast<char>(c); // Fixed ASCII allowlist above.
            spec.Environment.push_back({std::move(asciiName), std::move(utf8)});
        }
#else
        for (const auto* name : {"ASAN_OPTIONS", "UBSAN_OPTIONS", "LSAN_OPTIONS"})
            if (const char* value = std::getenv(name))
                spec.Environment.push_back({name, value});
#endif
        return spec;
    }

    ExternalProcess Start(SProcessSpecification spec)
    {
        return Take(ExternalProcess::Launch(Take(PreparedProcess::Prepare(std::move(spec), Policy)),
                                            Policy));
    }

    bool Exited42(ExternalProcess& process)
    {
        const auto result = process.Wait(MonotonicClock::now() + std::chrono::seconds{15});
        if (!result)
            std::cerr << "External process wait failed: " << result.error().message() << '\n';
        else if (!*result)
            std::cerr << "External process did not exit before deadline\n";
        else if (**result != SProcessExit{EProcessExitKind::NativeExitCode, 42})
            std::cerr << "Unexpected child exit: kind=" << static_cast<int>((**result).Kind)
                      << " value=" << (**result).Value << '\n';
        return result && *result && **result == SProcessExit{EProcessExitKind::NativeExitCode, 42};
    }

    [[maybe_unused]] void Tests(const std::filesystem::path& fixture,
                                const std::filesystem::path& marker)
    {
        std::filesystem::remove(marker);
        const auto touch = Spec(fixture, {"--touch", Text(marker)});
        Check(!PreparedProcess::Prepare(touch, {}));
        auto denied = Policy;
        denied.Trust = &Deny;
        Check(!PreparedProcess::Prepare(touch, denied));
        denied = Policy;
        denied.Environment = &Deny;
        Check(!PreparedProcess::Prepare(touch, denied));
        denied = Policy;
        denied.Authorize = &Deny;
        Check(!PreparedProcess::Prepare(touch, denied));

        auto invalid = touch;
        invalid.Executable = "relative";
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.WorkingDirectory = "relative";
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.Arguments.push_back(std::string{"a\0b", 3});
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.Arguments.push_back("\xc0\x80");
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.Arguments.push_back("\xed\xa0\x80");
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.Arguments.push_back(std::string(16384, 'x'));
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.Arguments.resize(129);
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.Environment.push_back({"ue_proc_value", "duplicate"});
        Check(!PreparedProcess::Prepare(invalid, Policy));
        invalid = touch;
        invalid.Environment.push_back({"bad=name", "invalid"});
        Check(!PreparedProcess::Prepare(invalid, Policy));

        auto prepared = Take(PreparedProcess::Prepare(touch, Policy));
        Check(prepared.HasValue() && !std::filesystem::exists(marker));
        auto moved = std::move(prepared);
        Check(!prepared.HasValue() && moved.HasValue());
        Check(!ExternalProcess::Launch(std::move(prepared), Policy));
        const auto refused = ExternalProcess::Launch(std::move(moved), denied);
        Check(!refused && refused.error().Phase == EProcessLaunchPhase::Admission &&
              !refused.error().NativeCodeMayHaveRun && !moved.HasValue());
        auto noAbandon = Policy;
        noAbandon.Authorize = &NoAbandonment;
        const auto abandonment =
            ExternalProcess::Launch(Take(PreparedProcess::Prepare(touch, Policy)), noAbandon);
        Check(!abandonment && !abandonment.error().NativeCodeMayHaveRun &&
              !std::filesystem::exists(marker));

        {
            auto process = Start(touch);
            Check(process.Id() != 0 && Exited42(process) && std::filesystem::exists(marker));
            auto movedProcess = std::move(process);
            Check(process.Id() == 0 && !process.Observe());
            Check(Exited42(movedProcess));
            Check(!movedProcess.RequestTermination(Policy));
            Check(movedProcess.Cleanup());
            Check(movedProcess.Release() && movedProcess.Id() == 0);
            Check(!movedProcess.Release());
        }
        // A regular file is not proof of an executable image.
        {
            const auto notExecutable = Spec(marker, {"--exit"});
            const auto failure = ExternalProcess::Launch(
                Take(PreparedProcess::Prepare(notExecutable, Policy)), Policy);
            Check(!failure && failure.error().Phase == EProcessLaunchPhase::Creation &&
                  !failure.error().NativeCodeMayHaveRun);
        }
        std::filesystem::remove(marker);

#if defined(_WIN32)
        Check(::SetEnvironmentVariableW(L"UE_PROC_PARENT_ONLY", L"not inherited") != 0);
        SECURITY_ATTRIBUTES security{static_cast<DWORD>(sizeof(SECURITY_ATTRIBUTES)), nullptr,
                                     TRUE};
        const detail::Handle sentinel{::CreateEventW(&security, TRUE, FALSE, nullptr)};
        if (sentinel.Value == nullptr)
        {
            Check(false);
            std::abort();
        }
        const auto inheritedNumber =
            std::to_string(reinterpret_cast<std::uintptr_t>(sentinel.Value));
#else
        Check(::setenv("UE_PROC_PARENT_ONLY", "not inherited", 1) == 0);
        const int base = ::open("/dev/null", O_RDONLY);
        Check(base >= 0);
        const int sentinel = ::fcntl(base, F_DUPFD, 100);
        ::close(base);
        Check(sentinel >= 100);
        const auto inheritedNumber = std::to_string(sentinel);
#endif
        {
            auto process =
                Start(Spec(fixture, {"--probe", "", "space and \"quote\" \\",
                                     "Unicode \xc3\xa9 \xf0\x9f\x8c\x8d", "\\\"\\",
                                     Text(std::filesystem::current_path()), inheritedNumber}));
            Check(Exited42(process));
            Check(process.Release());
        }
#if defined(_WIN32)
        Check(::WaitForSingleObject(sentinel.Value, 0) == WAIT_TIMEOUT);
#else
        Check(::fcntl(sentinel, F_GETFD) >= 0);
        ::close(sentinel);
#endif
        {
            auto process = Start(Spec(fixture, {"--hold"}));
            Check(!process.Release());
            const auto immediate = process.Observe();
            Check(immediate && !*immediate);
            const auto expired =
                process.Wait(MonotonicClock::now() + std::chrono::milliseconds{10});
            Check(expired && !*expired);
            Check(!process.RequestTermination(denied));
            const auto alive = process.Observe();
            Check(alive && !*alive);
            Check(process.RequestTermination(Policy));
            const auto exit = Take(process.Wait(MonotonicClock::now() + std::chrono::seconds{15}));
            Check(exit);
#if defined(_WIN32)
            Check(*exit == SProcessExit{EProcessExitKind::NativeExitCode, 1});
#else
            Check(*exit ==
                  SProcessExit{EProcessExitKind::Signal, static_cast<std::uint32_t>(SIGKILL)});
#endif
            Check(process.Release());
        }
        // Destruction uses only the abandonment permission captured at launch.
        {
#if defined(_WIN32)
            HANDLE observer = nullptr;
#else
            pid_t pid = 0;
#endif
            {
                auto child = Start(Spec(fixture, {"--hold"}));
#if defined(_WIN32)
                observer = ::OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(child.Id()));
                Check(observer != nullptr);
#else
                pid = static_cast<pid_t>(child.Id());
#endif
            }
#if defined(_WIN32)
            const detail::Handle retained{observer};
            Check(::WaitForSingleObject(retained.Value, 0) == WAIT_OBJECT_0);
#else
            int status = 0;
            Check(::waitpid(pid, &status, WNOHANG) == -1 && errno == ECHILD);
#endif
        }
#if defined(__linux__)
        // No global signal changes in the adapter. A test-only incompatible
        // disposition proves refusal before an attempted child launch.
        struct sigaction original{};
        struct sigaction ignored{};
        ignored.sa_handler = SIG_IGN;
        Check(::sigemptyset(&ignored.sa_mask) == 0);
        Check(::sigaction(SIGCHLD, &ignored, &original) == 0);
        const auto unsupported =
            ExternalProcess::Launch(Take(PreparedProcess::Prepare(touch, Policy)), Policy);
        Check(::sigaction(SIGCHLD, &original, nullptr) == 0);
        Check(!unsupported && unsupported.error().Phase == EProcessLaunchPhase::NativePreparation &&
              !unsupported.error().NativeCodeMayHaveRun && !std::filesystem::exists(marker));
#endif
        std::cout << "External process lifecycle: OK\n";
    }

#if defined(UE_PROCESS_BENCHMARK) || defined(UE_PROCESS_ALLOCATION_BENCHMARK)
    // Reference uses the same native platform operations and admission checks,
    // but no public prepared/owner facade. Both paths own the same spec,
    // create one child, confirm code 42, close identity and release the spec.
    bool Reference(std::unique_ptr<SProcessSpecification> spec)
    {
        if (!detail::Validate(*spec) ||
            !detail::Admitted(*spec, Policy, EProcessAdmissionPhase::Launch) ||
            !Policy.Authorize(*spec, EProcessAdmissionPhase::Abandonment, Policy.Context))
            return false;
        auto native = detail::NativeChild::Start(*spec);
        if (!native)
            return false;
        const auto exit = native->Wait(std::nullopt);
        return exit && *exit && **exit == SProcessExit{EProcessExitKind::NativeExitCode, 42} &&
               native->Release().has_value();
    }

    bool Engine(PreparedProcess prepared)
    {
        auto child = ExternalProcess::Launch(std::move(prepared), Policy);
        if (!child)
            return false;
        const auto exit = child->Wait();
        return exit && *exit && **exit == SProcessExit{EProcessExitKind::NativeExitCode, 42} &&
               child->Release().has_value();
    }

    struct Measurements
    {
        std::array<double, 7> Time{};
        std::uint64_t Allocations = 0;
        std::uint64_t Bytes = 0;
        std::uint64_t Releases = 0;
    };

    template <typename Operation>
    void Measure(Operation operation, Measurements& result, std::size_t sample)
    {
#if defined(UE_PROCESS_ALLOCATION_BENCHMARK)
        (void)sample;
        ue::benchmarks::SAllocationStats stats{};
        bool success = false;
        {
            const ue::benchmarks::AllocationScope tracking{stats};
            success = operation();
        }
        Check(success);
        result.Allocations += stats.Allocations;
        result.Bytes += stats.RequestedBytes;
        result.Releases += stats.Deallocations;
#else
        const auto start = MonotonicClock::now();
        const bool success = operation();
        const auto end = MonotonicClock::now();
        Check(success);
        result.Time[sample] = std::chrono::duration<double, std::micro>(end - start).count();
#endif
    }

    void Report(std::string_view name, Measurements& result)
    {
#if defined(UE_PROCESS_ALLOCATION_BENCHMARK)
        std::cout << name << ": 7 operations, C++ allocations " << result.Allocations << ", bytes "
                  << result.Bytes << ", releases " << result.Releases << '\n';
#else
        std::ranges::sort(result.Time);
        std::cout << name << " min/median/max (us): " << result.Time.front() << '/'
                  << result.Time[3] << '/' << result.Time.back() << '\n';
#endif
    }

    void Benchmark(const std::filesystem::path& fixture, const std::filesystem::path& marker)
    {
        Measurements reference{}, engine{};
        for (std::size_t i = 0; i < reference.Time.size(); ++i)
        {
            auto spec = Spec(fixture, {"--exit"});
            auto raw = std::make_unique<SProcessSpecification>(spec);
            auto prepared = Take(PreparedProcess::Prepare(std::move(spec), Policy));
            auto ref = [&] { return Reference(std::move(raw)); };
            auto ue = [&] { return Engine(std::move(prepared)); };
            if (i % 2 == 0)
            {
                Measure(ref, reference, i);
                Measure(ue, engine, i);
            }
            else
            {
                Measure(ue, engine, i);
                Measure(ref, reference, i);
            }
        }
        Report("Reference external process", reference);
        Report("Universal Engine external process", engine);
#if defined(UE_PROCESS_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats control{};
        {
            const ue::benchmarks::AllocationScope tracking{control};
            void* allocation = ::operator new(1);
            ::operator delete(allocation);
        }
        Check(control.Allocations == 1 && control.Deallocations == 1);
        std::filesystem::remove(marker);
        auto baseline =
            Take(PreparedProcess::Prepare(Spec(fixture, {"--touch", Text(marker)}), Policy));
        ue::benchmarks::SAllocationStats baselineStats{};
        {
            const ue::benchmarks::AllocationScope tracking{baselineStats};
            Check(Engine(std::move(baseline)));
        }
        Check(baselineStats.Attempts > 0 && std::filesystem::exists(marker));
        for (std::uint64_t attempt = 1; attempt <= baselineStats.Attempts; ++attempt)
        {
            std::filesystem::remove(marker);
            auto prepared =
                Take(PreparedProcess::Prepare(Spec(fixture, {"--touch", Text(marker)}), Policy));
            ue::benchmarks::SAllocationStats stats{};
            stats.FailOnAttempt = attempt;
            {
                const ue::benchmarks::AllocationScope tracking{stats};
                const auto failed = ExternalProcess::Launch(std::move(prepared), Policy);
                Check(!failed && !failed.error().NativeCodeMayHaveRun &&
                      failed.error().Error == std::make_error_code(std::errc::not_enough_memory));
            }
            Check(stats.Attempts == attempt && !std::filesystem::exists(marker));
        }
        std::cout << "Injected external process allocation failures: " << baselineStats.Attempts
                  << '/' << baselineStats.Attempts << '\n';
#else
        (void)marker;
#endif
    }
#endif
} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    if (argc != 3)
        return 1;
    const auto fixture = std::filesystem::absolute(std::filesystem::path{argv[1]});
    const auto marker = std::filesystem::absolute(std::filesystem::path{argv[2]});
#if defined(UE_PROCESS_BENCHMARK) || defined(UE_PROCESS_ALLOCATION_BENCHMARK)
    Benchmark(fixture, marker);
#else
    Tests(fixture, marker);
#endif
    return 0;
}
