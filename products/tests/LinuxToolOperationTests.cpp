#include "../development/src/LinuxToolCgroup.hpp"
#include "NativeSha256.hpp"
#include <ue/development/Tool.hpp>

#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
#include "AllocationTracking.hpp"
#endif

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <linux/landlock.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <thread>

namespace
{
    using namespace ue::development;
    using namespace std::chrono_literals;
    namespace fs = std::filesystem;
    namespace cg = ue::development::detail::linux_cgroup;
    using Clock = ue::execution::MonotonicClock;
    using Identity = std::array<std::uint64_t, 2>;

    struct Fixture
    {
        fs::path Root;
        WorkspaceRoots Roots;
        Fixture()
        {
            auto path = (fs::canonical(fs::temp_directory_path()) / "ue-tool-XXXXXX").string();
            if (!::mkdtemp(path.data()))
                throw std::runtime_error("temporary directory");
            Root = path;
        }
        ~Fixture()
        {
            std::error_code error;
            fs::remove_all(Root, error);
        }
        void Initialize()
        {
            Roots = {Root / "source", Root / "work", Root / "output"};
            for (const auto& path : Roots)
            {
                fs::create_directory(path);
                fs::permissions(path, fs::perms::owner_all);
            }
        }
    };

    bool Attest(void* context, const Identity& expected) noexcept
    {
        // Only the explicit host invocation supplies the prequalified identity.
        const auto& leaf = *static_cast<const SLinuxToolProvision*>(context);
        struct stat info{};
        return expected == leaf.Identity && ::lstat(leaf.Path.c_str(), &info) == 0 &&
               S_ISDIR(info.st_mode) && info.st_dev == expected[0] && info.st_ino == expected[1];
    }

    bool Allow(void*, const SToolRequest& request, EToolAdmissionPhase) noexcept
    {
        return request.Tool.Id == "fixture.linux" && request.Effect == "native-test";
    }

    // Hosted qualification only. The supervisor already owns its CLOEXEC
    // termination descriptor at final admission. Restrict the launching
    // thread before clone so the tool and every descendant inherit denial
    // of new file writes, including cgroup controls reached through aliases.
    struct LaunchPolicy
    {
        const fs::path& Leaf;
        bool Restricted = false;
    };

    bool Authorize(void* raw, const SToolRequest& request, EToolAdmissionPhase phase) noexcept
    {
        if (!Allow(nullptr, request, phase))
            return false;
        if (!raw || phase == EToolAdmissionPhase::Preparation)
            return true;
        auto& policy = *static_cast<LaunchPolicy*>(raw);
        if (policy.Restricted)
            return true;
        if (::getuid() == 0 || ::geteuid() != ::getuid() ||
            ::prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) != 1)
            return false;
        const cg::Fd dir{
            ::open(policy.Leaf.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
        if (!dir.Valid())
            return false;
        const auto control = [&](const char* name, bool denied)
        {
            const cg::Fd fd{::openat(dir.Get(), name, O_WRONLY | O_CLOEXEC | O_NOFOLLOW)};
            return denied ? !fd.Valid() && errno == EACCES : fd.Valid();
        };
        if (!control("cgroup.kill", false) || !control("cgroup.procs", false))
            return false;
        struct landlock_ruleset_attr rules{};
        rules.handled_access_fs = LANDLOCK_ACCESS_FS_WRITE_FILE;
        const cg::Fd restriction{
            static_cast<int>(::syscall(SYS_landlock_create_ruleset, &rules, sizeof(rules), 0U))};
        if (!restriction.Valid() ||
            ::syscall(SYS_landlock_restrict_self, restriction.Get(), 0U) != 0 ||
            !control("cgroup.kill", true) || !control("cgroup.procs", true))
            return false;
        policy.Restricted = true;
        return true;
    }

    bool Identify(SToolDescriptor& tool)
    {
        struct stat info{};
        if (::lstat(tool.Executable.c_str(), &info) != 0 || !S_ISREG(info.st_mode) ||
            info.st_size <= 0)
            return false;
        tool.Expected.Identity = {info.st_dev, info.st_ino, 0};
        tool.Expected.Size = static_cast<std::uint64_t>(info.st_size);
        auto hash = ue::product_detail::NativeSha256Hasher::Create();
        std::ifstream stream(tool.Executable, std::ios::binary);
        if (!hash || !stream)
            return false;
        std::array<char, 4096> bytes{};
        do
        {
            stream.read(bytes.data(), bytes.size());
            if (!hash->Update(std::as_bytes(
                    std::span(bytes).first(static_cast<std::size_t>(stream.gcount())))))
                return false;
        } while (stream);
        const auto digest = hash->Finish();
        if (!stream.eof() || stream.bad() || !digest)
            return false;
        tool.Expected.Digest = *digest;
        return true;
    }

    struct Host
    {
        Workspace& Owner;
        SLinuxToolProvision& Leaf;
        SToolRequest Request;
        ToolRecovery Recovery;
        bool Hosted;

        // A Landlock domain cannot be relaxed. Use one joined thread per
        // operation. Thread setup stays outside both measurement scopes.
        template <typename Work> bool RunCase(Work work)
        {
            if (!Hosted)
                return work();
            bool passed = false;
            std::thread worker(
                [&]
                {
                    try
                    {
                        passed = work();
                    }
                    catch (const std::exception&)
                    {
                        passed = false;
                    }
                });
            worker.join();
            return passed;
        }

        ue::TResult<ToolOperation> Start(std::string_view mode, Clock::duration budget = 10s)
        {
            Request.Arguments.front() = mode;
            Request.Deadline = Clock::now() + budget;
            LaunchPolicy launch{Leaf.Path};
            const SToolPolicy policy{Hosted ? &launch : nullptr, Allow, Allow, Authorize};
            auto prepared = PreparedTool::Prepare(Request, Owner, policy);
            if (!prepared)
                return std::unexpected(prepared.error());
            auto operation = Recovery.Start(std::move(*prepared), Owner, policy, &Leaf);
            if (Hosted && !operation)
                std::cerr << "Native start refused, error=" << operation.error().value()
                          << " restricted=" << launch.Restricted << '\n';
            return operation;
        }

        bool Empty() const
        {
            if (Recovery.Occupied() || !Attest(&Leaf, Leaf.Identity))
                return false;
            const cg::Fd dir{
                ::open(Leaf.Path.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
            if (!dir.Valid())
                return false;
            // A dying task can remain charged briefly after the populated transition.
            const auto deadline = Clock::now() + 2s;
            do
            {
                const auto tasks = cg::Read(dir.Get(), "pids.current");
                const auto leaders = cg::Read(dir.Get(), "cgroup.procs");
                const auto events = cg::Read(dir.Get(), "cgroup.events");
                if (!tasks || !leaders || !events)
                    return false;
                if (tasks->View() == "0\n" && leaders->View().empty() &&
                    cg::Field(events->View(), "populated") == 0U)
                    return true;
                (void)::poll(nullptr, 0, 1);
            } while (Clock::now() < deadline);
            return false;
        }

        ue::TResult<SToolResult> Finish(ToolOperation& operation)
        {
            const auto waited = operation.WaitUntil(Clock::now() + 12s);
            if (waited != EToolWaitOutcome::Ready)
            {
                (void)operation.RequestStop();
                const auto end = Clock::now() + 5s;
                while (Clock::now() < end)
                {
                    const auto state = operation.Poll();
                    if (state && state->ReadyToCollect)
                    {
                        (void)operation.Collect();
                        break;
                    }
                    (void)::poll(nullptr, 0, 1);
                }
                return std::unexpected(std::make_error_code(std::errc::timed_out));
            }
            const auto state = operation.Snapshot();
            auto result = operation.Collect();
            if (!state || !state->RootExited || !state->TreeEmpty || !state->ReadyToCollect ||
                !result || result->CleanupExpired || result->NativeStatusIncomplete ||
                result->ObservationError || result->StopError || result->Stdout.Incomplete ||
                result->Stderr.Incomplete || !result->MayHaveRun || operation.Collect() || !Empty())
            {
                std::cerr << "Collection failed, error=" << (result ? 0 : result.error().value())
                          << " observation=" << (state ? state->ObservationError.value() : 0)
                          << " stop=" << (state ? state->StopError.value() : 0) << '\n';
                return std::unexpected(std::make_error_code(std::errc::io_error));
            }
            return result;
        }
    };

    bool Sample(Host& host)
    {
        auto operation = host.Start("sample");
        if (!operation)
            return false;
        const auto result = host.Finish(*operation);
        constexpr std::array out{std::byte{'a'}, std::byte{0}, std::byte{'b'}};
        constexpr std::array err{std::byte{'x'}, std::byte{0}, std::byte{'y'}};
        return result && result->ExitCode == 17U && !result->Signal && !result->LaunchError &&
               result->StopCause == EToolStopCause::None && result->Stdout.Observed == 3 &&
               result->Stderr.Observed == 3 && !result->Stdout.Truncated &&
               !result->Stderr.Truncated && std::ranges::equal(result->Stdout.Retained, out) &&
               std::ranges::equal(result->Stderr.Retained, err);
    }

#if !defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
    bool Tree(Host& host, EToolStopCause cause)
    {
        int descriptor = -1;
        bool observed = false;
        const auto settled = [&](ToolOperation& active)
        {
            const auto result = host.Finish(active);
            if (result && !result->LaunchError && result->ExitCode == 23U &&
                result->StopCause == cause)
                return true;
            if (result)
                std::cerr << "Tree receipt exit=" << result->ExitCode.value_or(256U)
                          << " signal=" << result->Signal.value_or(0)
                          << " launch=" << result->LaunchError.value()
                          << " cause=" << static_cast<int>(result->StopCause) << '\n';
            return false;
        };
        bool collected = false;
        {
            auto operation = host.Start("tree", cause == EToolStopCause::Deadline ? 3s : 10s);
            if (!operation)
                return false;
            const auto deadline = Clock::now() + 2s;
            while (Clock::now() < deadline)
            {
                const auto state = operation->Poll();
                if (!state || state->ReadyToCollect || state->LaunchError)
                    break;
                if (state->RootExited)
                {
                    // Reaping the root and reading membership are separate
                    // observations. Require a live, single remaining writer
                    // within the original bound. Never retry a launch.
                    const cg::Fd dir{
                        ::open(host.Leaf.Path.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC)};
                    const auto leaders = cg::Read(dir.Get(), "cgroup.procs");
                    if (!leaders)
                    {
                        std::cerr << "Membership read error=" << leaders.error().value() << '\n';
                        break;
                    }
                    if (leaders->View().empty() && !state->TreeEmpty)
                    {
                        (void)::poll(nullptr, 0, 1);
                        continue;
                    }
                    const auto pid = cg::Number(leaders->View());
                    if (!pid || *pid == 0 || *pid > static_cast<std::uint64_t>(INT_MAX))
                        break;
                    descriptor =
                        static_cast<int>(::syscall(SYS_pidfd_open, static_cast<int>(*pid), 0U));
                    pollfd check{descriptor, POLLIN, 0};
                    observed = descriptor >= 0 && ::poll(&check, 1, 0) == 0 && !state->TreeEmpty &&
                               !state->ReadyToCollect && !operation->Collect() &&
                               operation->WaitUntil(Clock::now()) == EToolWaitOutcome::WaitTimeout;
                    break;
                }
                (void)::poll(nullptr, 0, 1);
            }
            if (!observed)
                std::cerr << "Live descendant not confirmed, pinned=" << (descriptor >= 0) << '\n';
            if (!observed || cause == EToolStopCause::Requested)
            {
                const auto first = operation->RequestStop();
                const auto second = operation->RequestStop();
                observed = observed && first && second;
            }
            if (cause != EToolStopCause::Abandoned)
                collected = settled(*operation);
        }
        const cg::Fd descendant{descriptor};
        if (cause == EToolStopCause::Abandoned)
        {
            observed = observed && host.Recovery.HasPendingRecovery();
            auto recovered = host.Recovery.Recover();
            if (!recovered)
                return false;
            collected = settled(*recovered);
        }
        pollfd check{descendant.Get(), POLLIN, 0};
        return observed && collected && ::poll(&check, 1, 2000) == 1 &&
               (check.revents & POLLIN) != 0;
    }

    bool Overflow(Host& host)
    {
        host.Request.Stdout = {0, 131072};
        host.Request.Stderr = {4, 524288};
        auto operation = host.Start("output");
        if (!operation)
            return false;
        const auto result = host.Finish(*operation);
        return result && result->StopCause == EToolStopCause::OutputLimit && !result->LaunchError &&
               result->Stdout.Observed > host.Request.Stdout.Observe && result->Stdout.Truncated &&
               result->Stdout.Retained.empty() && result->Stderr.Observed >= 131072 &&
               result->Stderr.Truncated && result->Stderr.Retained.size() == 4;
    }

    bool ExecFailure(Host& host)
    {
        // Valid evidence, but no execute bit. execve must report EACCES
        // through the setup pipe after successful native creation.
        auto& tool = host.Request.Tool;
        tool.Executable = host.Request.WorkingDirectory / "non-executable";
        std::ofstream(tool.Executable) << "fixture";
        fs::permissions(tool.Executable, fs::perms::owner_read);
        if (!Identify(tool))
            return false;
        auto operation = host.Start("sample");
        if (!operation)
            return false;
        const auto result = host.Finish(*operation);
        if (!result)
            return false;
        if (result->LaunchError == std::errc::permission_denied &&
            result->StopCause == EToolStopCause::Failure && result->Stdout.Observed == 0 &&
            result->Stderr.Observed == 0)
            return true;
        std::cerr << "Exec refusal error=" << result->LaunchError.value()
                  << " cause=" << static_cast<int>(result->StopCause) << '\n';
        return false;
    }

#endif
    auto DescriptorCount()
    {
        return std::ranges::distance(fs::directory_iterator("/proc/self/fd"));
    }

    bool Measure(Host& host)
    {
        if (!host.RunCase([&] { return Sample(host); }))
            return false;
        const auto before = DescriptorCount();
        constexpr unsigned count = 8;
#if defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        ue::benchmarks::SAllocationStats stats{};
        for (unsigned index = 0; index < count; ++index)
            if (!host.RunCase(
                    [&]
                    {
                        const ue::benchmarks::AllocationScope scope{stats};
                        return Sample(host);
                    }))
                return false;
        if (!stats.Allocations || stats.Allocations != stats.Deallocations)
            return false;
        std::cout << "cpp_allocations=" << stats.Allocations
                  << " requested_bytes=" << stats.RequestedBytes
                  << " deallocations=" << stats.Deallocations;
#else
        std::array<double, count> samples{};
        for (auto& sample : samples)
        {
            if (!host.RunCase(
                    [&]
                    {
                        const auto start = Clock::now();
                        const bool ok = Sample(host);
                        sample =
                            std::chrono::duration<double, std::micro>(Clock::now() - start).count();
                        return ok;
                    }))
                return false;
        }
        std::sort(samples.begin(), samples.end());
        std::cout << "min/median/max_us=" << samples.front() << '/'
                  << (samples[3] + samples[4]) / 2.0 << '/' << samples.back();
#endif
        const auto after = DescriptorCount();
        std::cout << " operations=" << count << " descriptors=" << before << '/' << after << '\n';
        return before > 0 && before == after;
    }

    bool Run(int argc, char** argv)
    {
        const bool controls = argc == 2 && std::string_view(argv[1]) == "--controls";
        const bool hosted = argc == 5 && std::string_view(argv[1]) == "--hosted-leaf";
        if (!controls &&
            (argc != 5 || (!hosted && std::string_view(argv[1]) != "--qualified-leaf") ||
             ::geteuid() == 0))
            return false;

        Fixture fixture;
        fixture.Initialize();
        SLinuxToolProvision leaf;
        leaf.Context = &leaf;
        leaf.Attest = Attest;
        if (controls)
        {
            // A real directory with the correct identity is still not a cgroup.
            leaf.Path = fixture.Root;
            struct stat info{};
            if (::stat(leaf.Path.c_str(), &info) != 0)
                return false;
            leaf.Identity = {info.st_dev, info.st_ino};
        }
        else
        {
            leaf.Path = argv[2];
            const auto device = cg::Number(argv[3]);
            const auto inode = cg::Number(argv[4]);
            if (!device || !inode || !leaf.Path.native().starts_with("/sys/fs/cgroup/") ||
                fs::canonical(leaf.Path) != leaf.Path || leaf.Path.filename().empty())
                return false;
            leaf.Identity = {*device, *inode};
            if (!Attest(&leaf, leaf.Identity))
                return false;
        }
        auto project = ParseProject(
            R"({"schema":1,"id":"fixture.linux","version":"1.0.0","inputs":[],"outputs":[]})");
        if (!project)
            return false;
        const SWorkspacePolicy policy{
            &fixture, [](void* raw, std::uint64_t id, const WorkspaceRoots& roots) noexcept
            { return id != 0 && roots == static_cast<Fixture*>(raw)->Roots; },
            [](void*, const SWorkspaceRequest&) noexcept { return false; }};
        auto workspace = Workspace::Open(std::move(*project), fixture.Roots, policy);
        if (!workspace)
            return false;
        Host host{*workspace, leaf, {}, {}, hosted};
        auto& request = host.Request;
        request.Tool.Id = "fixture.linux";
        request.Tool.Executable =
            fs::canonical("/proc/self/exe").parent_path() / "ue_linux_tool_child";
        request.Tool.Version = "fixture";
        request.Tool.Provenance = "trusted-test-build";
        if (!Identify(request.Tool))
            return false;
        request.WorkingDirectory = fixture.Roots[1];
        request.WorkspaceIncarnation = workspace->Incarnation();
        request.Effect = "native-test";
        request.ProcessLimit = 2;
        request.CleanupWait = 3s;
        request.Stdout = {8, 4096};
        request.Stderr = {8, 4096};
        request.Arguments = {"sample", leaf.Path.string(), "", "a b"};
        request.Environment = {{"UE_FIXTURE", "1"}};

        if (controls)
        {
            if (!Attest(&leaf, leaf.Identity))
                return false;
            const auto refused = host.Start("sample");
            if (refused || refused.error() != std::errc::operation_not_permitted ||
                host.Recovery.Occupied())
                return false;
            leaf.Identity[1] ^= 1U;
            const auto stale = host.Start("sample");
            if (Attest(&leaf, leaf.Identity) || stale ||
                stale.error() != std::errc::operation_not_permitted || host.Recovery.Occupied())
                return false;
            std::cout << "Linux precreation controls passed. No delegated execution tested.\n";
            return true;
        }

        const auto check = [](bool ok, const char* stage)
        {
            if (!ok)
                std::cerr << "Failed Linux qualification stage: " << stage << '\n';
            return ok;
        };
        if (!check(host.Empty(), "initial leaf") || !check(Measure(host), "paired workload"))
            return false;
#if !defined(UE_PRODUCT_ALLOCATION_BENCHMARK)
        if (!check(host.RunCase([&] { return Tree(host, EToolStopCause::Requested); }),
                   "requested stop") ||
            !check(host.RunCase([&] { return Tree(host, EToolStopCause::Deadline); }),
                   "execution deadline") ||
            !check(host.RunCase([&] { return Tree(host, EToolStopCause::Abandoned); }),
                   "host recovery") ||
            !check(host.RunCase([&] { return Overflow(host); }), "output budget") ||
            !check(host.RunCase([&] { return ExecFailure(host); }), "exec refusal"))
            return false;
        std::cout << "Linux tree, denial probes, recovery, output and exec failure passed.\n";
#endif
        return check(host.Empty(), "final leaf");
    }
} // namespace

int main(int argc, char** argv)
{
    try
    {
        if (Run(argc, argv))
            return EXIT_SUCCESS;
    }
    catch (const std::exception&)
    {
    }
    std::cerr
        << "Linux tool qualification failed. Check host prerequisites and fixture evidence.\n";
    return EXIT_FAILURE;
}
