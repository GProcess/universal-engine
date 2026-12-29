#include "../../app/host/BoundedRun.hpp"
#include "../../examples/interop/Applications.hpp"

#include <fstream>
#include <iostream>

#ifdef _WIN32
#include <psapi.h>
#include <windows.h>
#else
#include <sys/resource.h>
#include <sys/wait.h>
#endif

namespace
{
    namespace host = ue::host;
    namespace io = ue::interop;
    namespace proc = ue::process;

    void Check(bool ok)
    {
        if (!ok)
            std::abort();
    }

    std::string Read(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return {std::istreambuf_iterator<char>{file}, {}};
    }

    std::size_t Handles()
    {
#ifdef _WIN32
        DWORD count = 0;
        Check(GetProcessHandleCount(GetCurrentProcess(), &count) != 0);
        return count;
#else
        return static_cast<std::size_t>(
            std::ranges::distance(std::filesystem::directory_iterator{"/proc/self/fd"}));
#endif
    }

    using Metrics = std::array<std::uint64_t, 7>;

#ifdef _WIN32
    void Memory(HANDLE handle, std::uint64_t& peak, std::uint64_t& commit)
    {
        PROCESS_MEMORY_COUNTERS_EX info{};
        info.cb = static_cast<DWORD>(sizeof(info));
        Check(GetProcessMemoryInfo(handle, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),
                                   info.cb) != 0);
        peak = info.PeakWorkingSetSize;
        commit = info.PrivateUsage;
        Check(peak && commit);
    }

    std::uint64_t Cpu(HANDLE handle)
    {
        FILETIME start{}, end{}, kernel{}, user{};
        Check(GetProcessTimes(handle, &start, &end, &kernel, &user) != 0);
        const auto ticks = [](FILETIME t)
        { return (static_cast<std::uint64_t>(t.dwHighDateTime) << 32) + t.dwLowDateTime; };
        return (ticks(kernel) + ticks(user)) * 100;
    }
#else
    std::uint64_t ChildrenCpu()
    {
        rusage info{};
        Check(getrusage(RUSAGE_CHILDREN, &info) == 0);
        const auto micros = [](timeval t)
        {
            return static_cast<std::uint64_t>(t.tv_sec) * 1000000 +
                   static_cast<std::uint64_t>(t.tv_usec);
        };
        return (micros(info.ru_stime) + micros(info.ru_utime)) * 1000;
    }

    std::uint64_t Peak(std::uint64_t id)
    {
        std::ifstream file("/proc/" + std::to_string(id) + "/status");
        std::string line;
        while (std::getline(file, line))
            if (line.starts_with("VmHWM:"))
                return std::stoull(line.substr(6)) * 1024;
        std::abort();
    }
#endif

    struct Child
    {
        std::uint64_t Id = 0;
#ifdef _WIN32
        HANDLE Handle = nullptr;
#endif
        void Observe(const proc::ExternalProcess& child)
        {
            Check(child.Id() && (!Id || Id == child.Id()));
            if (Id)
                return;
            Id = child.Id();
#ifdef _WIN32
            Handle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE,
                                 static_cast<DWORD>(Id));
            Check(Handle && WaitForSingleObject(Handle, 0) == WAIT_TIMEOUT);
#else
            int status = 0;
            Check(waitpid(static_cast<pid_t>(Id), &status, WNOHANG) == 0);
#endif
        }

        void VerifyExit()
        {
            Check(Id != 0);
#ifdef _WIN32
            Check(WaitForSingleObject(Handle, 0) == WAIT_OBJECT_0);
            Check(CloseHandle(Handle) != 0);
#else
            int status = 0;
            Check(waitpid(static_cast<pid_t>(Id), &status, WNOHANG) == -1 && errno == ECHILD);
#endif
        }
    };

    enum class Trial
    {
        Allow,
        Revoke,
        Interrupt,
        Publication,
        Cleanup,
        Overflow
    };

    struct Review
    {
        const host::SBoundedProfile& Original;
        Trial Mode;
        Child Parser{};
        Child Worker{};
        std::stop_source Stop{};
        Metrics Data{};
        std::span<const std::byte> Expected{};
        bool Dispatch = false;
        bool Released = false;
        unsigned LaterChecks = 0;

        static Review& State(void* context)
        {
            return *static_cast<Review*>(context);
        }

        static auto Acquire(void* context) noexcept
        {
            const auto& source = *State(context).Original.Members[0].Native;
            return source.Acquire(source.Context);
        }

        static ue::TResult<void> Release(void* context) noexcept
        {
            auto& self = State(context);
            const auto& source = *self.Original.Members[0].Native;
            Check(!self.Released && source.Release(source.Context).has_value());
            self.Released = true;
            if (self.Mode == Trial::Cleanup)
                return std::unexpected(std::make_error_code(std::errc::io_error));
            return {};
        }

        static bool External(const proc::ExternalProcess& child,
                             const ue::information::ExtensionId& origin, const io::SExchange* offer,
                             void* context) noexcept
        {
            auto& self = State(context);
            const auto& policy = self.Original.Members[1].External->Policy;
            if (!policy.Authorize(child, origin, offer, policy.Context))
                return false;
            self.Parser.Observe(child);
            if (offer)
                self.Dispatch = true;
            return true;
        }

        static bool Guest(const io::SWasmDeployment& candidate, const io::SExchange& offer,
                          const proc::ExternalProcess* child, void* context) noexcept
        {
            auto& self = State(context);
            const auto& policy = self.Original.Members[2].Wasm->Authority;
            if (!policy.Approve(candidate, offer, child, policy.Context))
                return false;
            if (child)
                self.Worker.Observe(*child);
            if (self.Dispatch)
                ++self.LaterChecks;
            return true;
        }

        static bool Offer(const host::SBoundedMember& member, const io::SExchange& offer,
                          void* context) noexcept
        {
            auto& self = State(context);
            const auto& policy = self.Original.Authority;
            if (!policy.Offer(member, offer, policy.Context))
                return false;
            if (self.Dispatch && member.External && self.Mode == Trial::Interrupt)
                self.Stop.request_stop();
            if (self.Dispatch && member.Wasm && self.Mode == Trial::Revoke)
                return false;
            if (!self.Expected.empty() && member.Wasm && self.LaterChecks && !self.Released)
            {
#ifdef _WIN32
                Memory(GetCurrentProcess(), self.Data[1], self.Data[4]);
                Memory(self.Parser.Handle, self.Data[2], self.Data[5]);
                Memory(self.Worker.Handle, self.Data[3], self.Data[6]);
#else
                self.Data[1] = Peak(static_cast<std::uint64_t>(getpid()));
                self.Data[2] = Peak(self.Parser.Id);
                self.Data[3] = Peak(self.Worker.Id);
#endif
            }
            return !(self.Released && self.Mode == Trial::Publication);
        }

        void Run(const host::SBoundedPlan& plan, host::SBoundedInput input)
        {
            auto profile = Original;
            Check(profile.Members.size() == 3 && !profile.Authority.Context);
            std::array members{profile.Members[0], profile.Members[1], profile.Members[2]};
            auto native = *members[0].Native;
            auto external = *members[1].External;
            auto wasm = *members[2].Wasm;
            native.Acquire = &Acquire;
            native.Release = &Release;
            native.Context = this;
            external.Policy = {&External, this};
            wasm.Authority = {&Guest, this};
            members[0].Native = &native;
            members[1].External = &external;
            members[2].Wasm = &wasm;
            profile.Members = members;
            profile.Authority.Offer = &Offer;
            profile.Authority.Context = this;
            const auto selection = host::SelectBoundedPlan(profile, plan, 64).value();
#ifndef _WIN32
            const auto before = ChildrenCpu();
#endif
            const auto outcome =
                host::RunBounded(profile, selection, &plan, input,
                                 {host::Clock::now() + std::chrono::seconds{15}}, Stop.get_token());
            if (!Expected.empty())
            {
                Check(std::ranges::equal(input.Frame(), Expected));
#ifdef _WIN32
                Data[0] = Cpu(Parser.Handle) + Cpu(Worker.Handle);
#else
                Data[0] = ChildrenCpu() - before;
#endif
            }
            Parser.VerifyExit();
            Worker.VerifyExit();
            Check(Parser.Id != Worker.Id && Released && Dispatch && outcome.NativeCalls == 1);
            const bool early = Mode == Trial::Revoke || Mode == Trial::Interrupt;
            const bool failed = Mode == Trial::Overflow;
            const auto code = Mode == Trial::Allow                 ? host::ECode::Ok
                              : Mode == Trial::Cleanup             ? host::ECode::CleanupFailed
                              : Mode == Trial::Interrupt || failed ? host::ECode::InvocationFailed
                                                                   : host::ECode::Denied;
            Check(outcome.Code == code && outcome.Cancelled == (Mode == Trial::Interrupt));
            Check(outcome.Cleanup == (Mode == Trial::Cleanup ? host::ECleanup::Unconfirmed
                                                             : host::ECleanup::Complete));
            Check(outcome.Completed == (early || failed ? 3U : 4U) && (LaterChecks == 0) == early);
            Check(outcome.External.ConfirmedSuccess == (early || failed ? 1U : 2U) &&
                  outcome.External.ConfirmedFailure == (failed ? 1U : 0U) &&
                  !outcome.External.Indeterminate && !outcome.External.NotDispatched);
            Check(outcome.HasOutput == (Mode == Trial::Allow) &&
                  (input.Size != 0) == outcome.HasOutput);
        }
    };
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    Check(argc == 3);
    const std::filesystem::path root{argv[1]};
    const sample::Deployment deployment;
    const auto profile = deployment.Profile();
    for (const std::string domain : {"measurements", "logs"})
    {
        const auto plan = host::ParseBoundedPlan(Read(root / (domain + "-plan.json"))).value();
        auto input = host::ParseBoundedCompositionRequest(Read(root / (domain + "-request.json")))
                         .value()
                         .Input;
        Review{profile, Trial::Allow}.Run(plan, input);
        const auto baseline = Handles();
        for (auto mode :
             {Trial::Revoke, Trial::Interrupt, Trial::Publication, Trial::Cleanup, Trial::Allow})
        {
            Review{profile, mode}.Run(plan, input);
            Check(Handles() == baseline);
        }
        if (domain == "measurements")
        {
            constexpr std::string_view rows = "A\t18446744073709551615\tms\nA\t1\tms\n";
            const auto type = sample::Bytes(0);
            input.Size =
                io::EncodeValue({type.SemanticId, io::detail::RepresentationId(type.Representation),
                                 type.SemanticVersion, type.RepresentationVersion,
                                 std::as_bytes(std::span{rows})},
                                type, input.Bytes)
                    .value();
            Review{profile, Trial::Overflow}.Run(plan, input);
            Check(Handles() == baseline);
        }
        const std::filesystem::path fixtures{argv[2]};
        input =
            host::ParseBoundedCompositionRequest(Read(fixtures / (domain + ".json"))).value().Input;
        const auto expected = Read(fixtures / (domain + ".bin"));
        Check(!expected.empty());
        std::array<std::array<std::uint64_t, 15>, Metrics{}.size()> samples{};
        for (std::size_t i = 0; i <= 15; ++i)
        {
            Review session{profile, Trial::Allow};
            session.Expected = std::as_bytes(std::span{expected});
            session.Run(plan, input);
            if (i)
                for (std::size_t j = 0; j < samples.size(); ++j)
                    samples[j][i - 1] = session.Data[j];
        }
        Check(Handles() == baseline);
        std::cout
            << domain
            << " 15 sessions, median children CPU ns, peak resident bytes controller/parser/worker";
#ifdef _WIN32
        std::cout << ", private commit bytes controller/parser/worker";
        constexpr std::size_t columns = 7;
#else
        constexpr std::size_t columns = 4;
#endif
        for (std::size_t i = 0; i < columns; ++i)
        {
            std::ranges::sort(samples[i]);
            Check(!i || samples[i].front());
            std::cout << ' ' << samples[i][7];
        }
        std::cout << '\n';
        std::cout << domain << " session controls passed, both children exited, stable handles "
                  << baseline << '\n';
    }
    return EXIT_SUCCESS;
}
